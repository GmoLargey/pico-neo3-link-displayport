// n3ldp - SteamVR driver for the PICO Neo 3 Link over DisplayPort.
//
// The panel is driven by SteamVR's compositor in its own direct mode (this driver only describes the
// display), so no frame ever passes through this code. All it does per packet is decode 64 bytes and
// hand SteamVR a pose, with the time the pose was really sampled.
#include "link.h"
#include "wifi.h"
#include "core.h"
#include "rate.h"
#include "openvr_min.h"
#include "thumb_poses.h"
#include "hands.h"
#include "page.h"
#ifdef _WIN32
#include "picture.h"
#endif
#include "sound.h"
#include <atomic>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

using namespace n3l;
namespace {
vr::IVRDriverContext *g_ctx; vr::IVRServerDriverHost *g_host; vr::IVRProperties *g_props; vr::IVRDriverInput *g_input; vr::IVRDriverInput4 *g_input4; vr::IVRDriverLog *g_log; vr::IVRSettings *g_settings;
void logf(const char *f, ...) {
  char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b - 1, f, a); va_end(a); // SteamVR puts the driver name in front
  size_t n = strlen(b); b[n] = '\n'; b[n + 1] = 0; if (g_log) g_log->Log(b);
}
std::filesystem::path home() { static const char here = 0; return moduleDir(&here) / ".." / ".."; } // the folder with n3ldp.ini
// What a gesture of the bare hands does, by its name in n3ldp.ini.
int gesture(const Config &c, const char *key, const char *def, std::initializer_list<const char *> names) { const std::string v = c.str(key, def); int n = 0; for (const char *k : names) { if (v == k) return n; n++; } return 0; }

// Body parts shown to SteamVR as trackers. The setting switches each on or off; role is what SteamVR calls it.
struct Part { const char *name, *role, *type, *setting; int joint; bool on; };
const Part kParts[] = {{"HIPS", "Waist", "waist", "bodyHips", N3W_J_HIPS, true}, {"FOOT-L", "LeftFoot", "left_foot", "bodyFeet", N3W_J_ANKLE_L, true}, {"FOOT-R", "RightFoot", "right_foot", "bodyFeet", N3W_J_ANKLE_R, true},
                       {"KNEE-L", "LeftKnee", "left_knee", "bodyKnees", N3W_J_KNEE_L, true}, {"KNEE-R", "RightKnee", "right_knee", "bodyKnees", N3W_J_KNEE_R, true}, {"CHEST", "Chest", "chest", "bodyChest", N3W_J_CHEST, false},
                       {"ELBOW-L", "LeftElbow", "left_elbow", "bodyElbows", N3W_J_ELBOW_L, false}, {"ELBOW-R", "RightElbow", "right_elbow", "bodyElbows", N3W_J_ELBOW_R, false}};
constexpr int kPartCount = sizeof kParts / sizeof kParts[0];
std::atomic<double> g_hz{0}; // what the headset's display announces, 0 unknown

struct Settings {
  bool wifi, part[kPartCount]; char address[48];
  bool tune, predictor, gentle, ctrlPredictor, calmRecordings; double fov, ctrlExtra, ctrlCalm, ctrlSense, minStrength, predictAhead, vsyncToPhotons, poseLatency, headPrediction, ctrlPrediction, stickDeadzone, ipd, renderScale, frequency, minHaptic, maxHaptic, hapticGap, hapticGain, mask, eyeDepth /* how far the eyes are behind the point the head's position is for */;
  V3 sensor, ctrlRot[2], ctrlOff[2]; bool gameGrip, buzzFix, sound, pads, picture, hands, handPads, desktop; int palm[2][2] /* hand, finger: HandReader::act */, point[3] /* index, middle, fist: 1 click, 2 right click */; std::string soundUsb; double stuckRest; int udpPort, testW, testH, winW, winH; bool window, boundary;
  static Settings from(const Config &c) {
    Settings s;
    s.predictor = c.num("headPredictor", 1) != 0; s.gentle = c.num("headGentle", 1) != 0; s.ctrlPredictor = c.num("controllerPredictor", 1) != 0; s.ctrlExtra = std::clamp(c.num("controllerExtraMs", 0), 0.0, 40.0) / 1000; s.ctrlSense = std::clamp(c.num("controllerSensitivity", 1), 0.25, 4.0); s.picture = c.num("pictureControls", 1) != 0; s.hands = c.num("handTracking", 0) != 0; s.handPads = c.num("handsAsControllers", 0) != 0; s.desktop = c.num("desktopAtStart", 0) != 0;
    for (int h = 0; h < 2; h++) for (int f = 0; f < 2; f++) s.palm[h][f] = gesture(c, f ? h ? "gestureRightPalmMiddle" : "gestureLeftPalmMiddle" : h ? "gestureRightPalm" : "gestureLeftPalm", h && !f ? "menu" : "none", {"none", "menu", "recenter", "screenshot", "mute"});
    const char *point[] = {"gesturePinch", "gesturePinchMiddle", "gestureFist"}; for (int f = 0; f < 3; f++) s.point[f] = gesture(c, point[f], f ? "none" : "click", {"none", "click", "rightclick"});
    s.ctrlCalm = std::clamp(c.num("controllerSmoothMs", 60), 0.0, 300.0) / 1000; s.predictAhead = c.num("predictAheadMs", 0) / 1000; s.calmRecordings = c.num("calmRecordings", 0) != 0;
    s.tune = c.num("tuneWithControllers", 0) != 0; { const double ms = c.num("vsyncToPhotonsMs", 0); s.vsyncToPhotons = (ms > 0 ? ms : timingFor(g_hz ? (double)g_hz : c.num("displayFrequency", 90))) / 1000; } s.poseLatency = c.num("poseLatencyMs", 0.5) / 1000;
    s.headPrediction = c.num("headPrediction", 1); s.ctrlPrediction = c.num("controllerPrediction", 1); s.stickDeadzone = c.num("stickDeadzone", 0.04);
    s.ipd = c.num("ipdMm", 0) / 1000; s.eyeDepth = std::clamp(c.num("eyeDepthMm", 38), -30.0, 100.0) / 1000; s.renderScale = std::clamp(c.num("renderScale", 1.5), 0.5, 4.0); s.frequency = c.num("displayFrequency", 90);
    s.fov = std::clamp(c.num("fovDegrees", 94), 60.0, 120.0); s.minHaptic = c.num("minHapticMs", 100) / 1000; s.maxHaptic = c.num("hapticMaxMs", 40) / 1000; s.maxHaptic = s.maxHaptic > 0 ? std::max(s.maxHaptic, 0.01) : 0; s.hapticGap = std::clamp(c.num("hapticGapMs", 30), 0.0, 100.0) / 1000; s.minStrength = c.num("minHapticStrength", 0.3); s.hapticGain = c.num("hapticStrength", 1);
    // Left hand; mirrored for the right. PICO's driver has one grip for the empty void and another while a game runs.
    s.ctrlRot[0] = {c.num("controllerPitch", 23), c.num("controllerYaw", 6), c.num("controllerRoll", -5)}; s.ctrlRot[1] = {c.num("gamePitch", 24), c.num("gameYaw", 1), c.num("gameRoll", 4)};
    s.sensor = {c.num("sensorX", -0.057), c.num("sensorY", -0.014), c.num("sensorZ", -0.057)}; s.winW = (int)c.num("testWindowWidth", 0); s.winH = (int)c.num("testWindowHeight", 0);
    s.ctrlOff[0] = {c.num("controllerX", -0.0035), c.num("controllerY", -0.0135), c.num("controllerZ", -0.055)}; s.ctrlOff[1] = {c.num("gameX", 0.002), c.num("gameY", -0.02), c.num("gameZ", -0.085)}; s.stuckRest = c.num("stuckThumbrestMs", 500) / 1000; s.gameGrip = c.num("gameGrip", 0) != 0; s.buzzFix = c.num("vibrationRepair", 1) != 0;
    s.udpPort = (int)c.num("testUdpPort", 0); s.window = c.num("testWindow", 0) != 0; s.testW = (int)c.num("testRenderWidth", 0); s.testH = (int)c.num("testRenderHeight", 0); s.boundary = c.num("useHeadsetBoundary", 1) != 0;
    s.wifi = c.num("headsetApp", 1) != 0; snprintf(s.address, sizeof s.address, "%s", c.str("headsetAddress", "").c_str()); for (int i = 0; i < kPartCount; i++) s.part[i] = c.num(kParts[i].setting, kParts[i].on) != 0;
    s.pads = c.num("picoControllers", 1) != 0; s.sound = c.num("headsetSound", 1) != 0; s.soundUsb = c.str("testSoundUsb", "VID_2D40&PID_0016");
    s.mask = c.num("hiddenAreaSize", 115) / 100; s.mask = s.mask <= 0 || s.mask >= kMaskOff ? 0 : std::max(s.mask, kMaskMin);
    return s;
  }
};
double g_startLatency = 0.011; // panel latency SteamVR was told at start. It reads it once, so later changes are made by shifting the time of the poses
std::atomic<double> g_ring{0}, g_ringEnd{-9}; // size the slider in SteamVR's settings stands at, and until when the green ring shows it in the headset
std::atomic<double> g_maskTool{-9}; std::atomic<bool> g_maskChanged{false}; // when the "adjust hidden area" window last asked; its value is not in the settings file yet
std::mutex g_cfgLock; Settings g_cfg; // copied out under the lock by every user
Settings cfg() { std::lock_guard l(g_cfgLock); return g_cfg; }

template <class T> int32_t setProp(uint64_t c, vr::Prop p, T v, uint32_t tag) {
  vr::PropertyWrite_t w{}; w.prop = p; w.pvBuffer = &v; w.unBufferSize = sizeof v; w.unTag = tag; return g_props->WritePropertyBatch(c, &w, 1);
}
void setF(uint64_t c, vr::Prop p, float v) { setProp(c, p, v, 1); }
void setI(uint64_t c, vr::Prop p, int32_t v) { setProp(c, p, v, 2); }
void setU(uint64_t c, vr::Prop p, uint64_t v) { setProp(c, p, v, 3); }
void setB(uint64_t c, vr::Prop p, bool v) { setProp(c, p, v, 4); }
void setS(uint64_t c, vr::Prop p, const std::string &v) {
  vr::PropertyWrite_t w{}; w.prop = p; w.pvBuffer = (void *)v.c_str(); w.unBufferSize = (uint32_t)v.size() + 1; w.unTag = 5; g_props->WritePropertyBatch(c, &w, 1);
}
void setMask(double v) { std::lock_guard l(g_cfgLock); v = v <= 0 || v >= kMaskOff ? 0 : std::max(v, kMaskMin); if (v != g_cfg.mask) g_cfg.mask = v, g_maskChanged = true; } // at either end the stick no longer changes anything: nothing to save

// PICO's zero point is on the floor, other headsets have theirs at the head, and SteamVR's own room programs start 1.6 m below it. So it is moved up.
// The user's floor height is added here, for every device alike: it moves at once and SteamVR's room file is not touched.
std::atomic<double> g_floor{0};
constexpr double kZero = 1.6; constexpr uint64_t kUniverse = 0x4E334C; // "N3L"

vr::DriverPose_t blankPose(bool connected) {
  vr::DriverPose_t p{}; p.qWorldFromDriverRotation.w = p.qDriverFromHeadRotation.w = p.qRotation.w = 1; p.vecWorldFromDriverTranslation[1] = -kZero - g_floor.load(std::memory_order_relaxed);
  p.result = connected ? vr::TrackingResult_Running_OutOfRange : vr::TrackingResult_Running_OK; p.deviceIsConnected = connected; return p;
}
// scale: how much of the reported velocity SteamVR may use to predict ahead
vr::DriverPose_t makePose(const Pose &s, double offset, double scale, double maxV, double maxW) {
  vr::DriverPose_t p = blankPose(true); p.result = vr::TrackingResult_Running_OK; p.poseIsValid = true;
  p.poseTimeOffset = std::clamp(offset, -0.1, 0.0) - (cfg().vsyncToPhotons - g_startLatency);
  p.qRotation = {s.q.w, s.q.x, s.q.y, s.q.z};
  p.vecPosition[0] = s.p.x; p.vecPosition[1] = s.p.y; p.vecPosition[2] = s.p.z;
  V3 v = len(s.v) < maxV ? s.v * scale : V3{}, w = len(s.w) < maxW ? s.w * scale : V3{};
  p.vecVelocity[0] = v.x; p.vecVelocity[1] = v.y; p.vecVelocity[2] = v.z;
  p.vecAngularVelocity[0] = w.x; p.vecAngularVelocity[1] = w.y; p.vecAngularVelocity[2] = w.z;
  return p;
}

// ---------------------------------------------------------------- headset
struct Hmd : vr::ITrackedDeviceServerDriver, vr::IVRDisplayComponent {
  std::atomic<uint32_t> id{~0u}; uint64_t c = 0; Settings s = cfg(); std::mutex lock; Optics optics; float groups[12] = {}; bool haveGroups = false;
  vr::DriverPose_t last = blankPose(true); std::string boundaryFile;

  std::string sound[2]; bool soundOn = false; double soundAt = 0;
  void applySound(double now) { // SteamVR switches to these while it runs, unless other devices are chosen in its own audio settings
#ifdef _WIN32
    Settings x = cfg(); if (x.sound == soundOn && (!x.sound || now < soundAt || (!sound[0].empty() && !sound[1].empty()))) return;
    bool turned = x.sound != soundOn; soundOn = x.sound; soundAt = now + 3; // Windows can take a while to set the device up
    for (int m = 0; m < 2; m++) {
      std::string d = x.sound ? soundDevice(m, std::wstring(x.soundUsb.begin(), x.soundUsb.end())) : ""; if (d == sound[m]) continue;
      sound[m] = d; setS(c, m ? vr::Prop_AudioRecording : vr::Prop_AudioPlayback, d); if (!d.empty()) logf("the headset's own %s found, offered to SteamVR", m ? "microphone" : "speakers");
    }
    if (turned && !x.sound) logf("sound stays on the PC's own devices");
#endif
  }
  void selectAxis() { // PICO calibrates the lens axis for three IPD ranges
    if (haveGroups) memcpy(optics.axis, groups + (optics.ipd <= 0.060f ? 0 : optics.ipd <= 0.065f ? 4 : 8), 16);
  }
  int32_t Activate(uint32_t i) override {
    c = g_props->TrackedDeviceToPropertyContainer(i);
    setS(c, vr::Prop_TrackingSystemName, "pico"); setS(c, vr::Prop_ManufacturerName, "Pico"); setS(c, vr::Prop_ModelNumber, "Pico Neo 3 Link");
    setS(c, vr::Prop_SerialNumber, "PICO-N3L-DP"); setS(c, vr::Prop_HardwareRevision, "V1.0"); setS(c, vr::Prop_DriverVersion, "n3ldp 1.0"); setS(c, vr::Prop_ControllerType, "pico_hmd"); setS(c, vr::Prop_InputProfilePath, "{n3ldp}/input/n3ldp_hmd_profile.json");
    setB(c, vr::Prop_WillDriftInYaw, false); setB(c, vr::Prop_ContainsProximitySensor, true); setB(c, vr::Prop_HasCamera, false); setB(c, vr::Prop_IsOnDesktop, s.window);
    setF(c, vr::Prop_UserHeadToEyeDepthMeters, 0); { double real = s.window ? 0 : displayRate(); setF(c, vr::Prop_DisplayFrequency, (float)(real ? real : s.frequency)); logf(real ? "the headset's display runs at %.2f Hz" : "refresh rate of the headset's display unknown, using %.0f Hz from the settings", real ? real : s.frequency); }
    setF(c, vr::Prop_SecondsFromVsyncToPhotons, (float)s.vsyncToPhotons);
    setB(c, vr::Prop_DisplayAllowNightMode, true); setB(c, vr::Prop_SupportsPrismCorrection, true); readPrism(); // SteamVR's own menus only show these two if the driver says so; it dims by itself, the prisms are ours
    if (!boundaryFile.empty()) setS(c, vr::Prop_DriverProvidedChaperonePath, boundaryFile); // SteamVR reads it when the universe is set
    // Not told: Prop_SupportsInHMDRoomSetup. Its Playspace Setup is drawn blind, and its floor setting cannot be had without it. See floorHeightCm and newBoundary
    setU(c, vr::Prop_CurrentUniverseId, kUniverse); // not the 12 of PICO's driver: its rooms have the zero point on the floor
    if (s.window) setB(c, vr::Prop_DisplayDebugMode, true); // tests: without it the compositor paints a desktop window red
    else setI(c, vr::Prop_EdidVendorID, 0x3241); // how the compositor finds the panel for direct mode
#ifndef _WIN32
    if (!s.window) setI(c, vr::Prop_EdidProductID, 8);
#endif
    const char *st[] = {"off", "searching", "searching_alert", "ready", "ready_alert", "error", "standby", "ready_low"};
    for (int k = 0; k < 8; k++) setS(c, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + k), std::string("{n3ldp}/icons/hmd_") + st[k] + ".png");
    // Without this SteamVR switches the picture off as soon as the head is held still for a few seconds.
    g_input->CreateBooleanComponent(c, "/proximity", &worn_); g_input->UpdateBooleanComponent(worn_, wornNow_, 0);
    g_input->CreateBooleanComponent(c, "/input/system/click", &key_[0]); g_input->CreateBooleanComponent(c, "/input/select/click", &key_[1]);
    g_input->CreateBooleanComponent(c, "/input/recenter/click", &key_[2]); g_input->CreateBooleanComponent(c, "/input/screenshot/click", &key_[3]); g_input->CreateBooleanComponent(c, "/input/mute/click", &key_[4]); g_input->CreateBooleanComponent(c, "/input/menu/click", &key_[5]); // for gestures of the hands, however those are shown to SteamVR
    applySound(nowSeconds()); id = i; applyIpd(); applyMask(cfg().mask); return 0;
  }
  uint64_t worn_ = 0; std::atomic<bool> wornNow_{true}; // worn until the headset says otherwise
  void worn(bool on) { if (wornNow_.exchange(on) != on) { logf(on ? "headset put on" : "headset taken off"); if (id != ~0u) g_input->UpdateBooleanComponent(worn_, on, 0); } }
  uint64_t key_[6]{}; int keysNow_ = 0; // the PICO and select buttons on the headset's right side, and what gestures ask for
  void buttons(int now) { // bit 0 PICO, 1 select, 2 recentre, 3 screenshot, 4 microphone, 5 SteamVR's menu, from the link thread only
    static const char *const name[] = {"button: PICO", "button: select", "recentre by gesture", "screenshot by gesture", "microphone by gesture", "menu by gesture"}; if (now == keysNow_ || id == ~0u) return; for (int k = 0; k < 6; k++) if ((now ^ keysNow_) >> k & 1) { g_input->UpdateBooleanComponent(key_[k], now >> k & 1, 0); if (now >> k & 1) logf("headset %s", name[k]); }
    keysNow_ = now;
  }
  void applyIpd() {
    float ipd; { std::lock_guard l(lock); ipd = optics.ipd; }
    setF(c, vr::Prop_UserIpdMeters, ipd);
    depthShown = cfg().eyeDepth; setF(c, vr::Prop_UserHeadToEyeDepthMeters, (float)depthShown);
    vr::HmdMatrix34_t l{{{1, 0, 0, -ipd / 2}, {0, 1, 0, 0}, {0, 0, 1, (float)depthShown}}}, r = l; r.m[0][3] = ipd / 2; // the third axis points backwards
    g_host->SetDisplayEyeToHead(id, l, r);
  }
  double maskShown = 0, depthShown = 0;
  Prism prisms[2]; // left, right eye, fixed before SteamVR asks for the lens mesh; its menu says that a change needs a restart
  void readPrism() {
    if (!g_settings) return; int32_t e = 0; const bool on = g_settings->GetBool("steamvr", "prismCorrectionEnable", &e); if (e || !on) return;
    auto get = [](const char *k) { int32_t e = 0; double v = g_settings->GetFloat("steamvr", k, &e); if (e) { e = 0; v = g_settings->GetInt32("steamvr", k, &e); } return e ? 0 : prismLimit(v); }; // whole numbers can be saved as such
    prisms[0] = {get("prismCorrectionHL"), get("prismCorrectionVL")}; prisms[1] = {get("prismCorrectionHR"), get("prismCorrectionVR")};
    if (prisms[0].on() || prisms[1].on()) logf("prism correction on");  // no values: they are from somebody's prescription, and logs get shared
  }
  void applyMask(double size) { // games read it when they start, some while they run
    // Only the hidden part (type 0). If the visible part or its outline is there when SteamVR starts, its compositor cuts the panel's picture to that, as if the
    // eyes were side by side: ours are above each other, so half of the right eye and all of the left eye stay black. Test: steamvr_test.py . cut mask=110
    if (size == maskShown) return; maskShown = size;
    for (int t = 0; t < 3; t++) for (int e = 0; e < 2; e++) {
      auto m = t ? std::vector<V2>{} : hiddenArea(0, size); vr::PropertyWrite_t w{}; w.prop = (vr::Prop)(vr::Prop_DisplayHiddenArea_Start + 2 * t + e); w.unTag = 30;
      if (m.empty()) w.writeType = 1; else w.pvBuffer = m.data(), w.unBufferSize = (uint32_t)(m.size() * sizeof m[0]); // 1: take it away again
      if (int32_t r = g_props->WritePropertyBatch(c, &w, 1)) logf("SteamVR refused the hidden area mesh (%d)", r);
    }
    logf("hidden area %.0f, %.1f%% of the picture need not be drawn", size * 100, 100 * area(hiddenArea(0, size)));
  }
  void Deactivate() override { id = ~0u; }
  void EnterStandby() override {}
  void *GetComponent(const char *n) override { return !strcmp(n, vr::IVRDisplayComponent::Version) ? static_cast<vr::IVRDisplayComponent *>(this) : nullptr; }
  void DebugRequest(const char *q, char *b, uint32_t n) override { // the "adjust hidden area" window: "hidden_area" asks for the size, "hidden_area 112.5" sets it
    if (n) b[0] = 0;
    if (q && !strcmp(q, "hidden_ring")) { const double now = nowSeconds(); if (now < g_ringEnd && now - g_maskTool > 1) snprintf(b, n, "%.2f", g_ring * 100); return; } // the ring alone, ends with an empty answer or when the window opens
    if (q && !strncmp(q, "hidden_area", 11)) { g_maskTool = nowSeconds(); if (q[11] == ' ') setMask(atof(q + 12) / 100); snprintf(b, n, "%.2f", cfg().mask * 100); }
  }
  vr::DriverPose_t GetPose() override { std::lock_guard l(lock); return last; }
  void submit(const vr::DriverPose_t &p) {
    { std::lock_guard l(lock); last = p; }
    uint32_t i = id; if (i != ~0u) g_host->TrackedDevicePoseUpdated(i, p, sizeof p);
  }
  void GetWindowBounds(int32_t *x, int32_t *y, uint32_t *w, uint32_t *h) override { *x = *y = 0; panel(w, h); if (s.winW && s.winH) *w = s.winW, *h = s.winH; }
  void panel(uint32_t *w, uint32_t *h) const { *w = s.window ? 480 : 1920; *h = s.window ? 916 : 3664; }
  bool IsDisplayOnDesktop() override { return s.window; }
  bool IsDisplayRealDisplay() override { return !s.window; }
  // The panel's size per eye times 1.5, as PICO's driver: 2748x2880. Not square although the field of view is; the lens profile allows for it.
  void GetRecommendedRenderTargetSize(uint32_t *w, uint32_t *h) override { *w = eyePixels(1832, s.renderScale); *h = eyePixels(1920, s.renderScale); if (s.testW && s.testH) *w = s.testW, *h = s.testH; }
  void GetEyeOutputViewport(int32_t eye, uint32_t *x, uint32_t *y, uint32_t *w, uint32_t *h) override {
    uint32_t W, H; panel(&W, &H); *x = 0; *w = W; *h = H / 2; *y = eye == 0 ? H / 2 : 0;
  }
  void GetProjectionRaw(int32_t, float *l, float *r, float *t, float *b) override { float k = (float)std::tan(s.fov * 3.14159265358979 / 360); *l = *t = -k; *r = *b = k; }
  vr::DistortionCoordinates_t ComputeDistortion(int32_t eye, float u, float v) override {
    vr::DistortionCoordinates_t d; Optics o; { std::lock_guard l(lock); o = optics; }
    distort(o, eye & 1, u, v, (float(*)[2]) & d); prism(prisms[eye & 1], eye & 1, (float(*)[2]) & d);
    return d;
  }
};

// ---------------------------------------------------------------- controllers
struct Controller : vr::ITrackedDeviceServerDriver {
  int hand; std::atomic<uint32_t> id{~0u}; std::atomic<uint64_t> c{0}, haptic{0}; std::mutex lock; vr::DriverPose_t last = blankPose(false);
  enum { SYS, MENU, AX, BY, STICK, TRIG, GRIP, tAX, tBY, tSTICK, tTRIG, tGRIP, tREST, NB }; enum { JX, JY, TV, GV, NS };
  uint64_t b[NB]{}, sc[NS]{}, skel = 0; int prevB[NB]; float prevS[NS]; float curl[5]{}; double lastSkel = 0;
  explicit Controller(int h) : hand(h) { std::fill(prevB, prevB + NB, -1); std::fill(prevS, prevS + NS, -9.f); }
  const char *serial() const { return hand ? "PICO-N3L-DP-R" : "PICO-N3L-DP-L"; }
  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i); const std::string side = hand ? "right" : "left";
    setS(k, vr::Prop_TrackingSystemName, "pico"); setS(k, vr::Prop_ManufacturerName, "Pico"); setS(k, vr::Prop_ModelNumber, "Pico Neo 3 Controller"); setS(k, vr::Prop_SerialNumber, serial());
    setS(k, vr::Prop_ControllerType, "pico_controller"); setS(k, vr::Prop_InputProfilePath, "{n3ldp}/input/n3ldp_controller_profile.json");
    setS(k, vr::Prop_RenderModelName, std::string("{n3ldp}/rendermodels/neo3_") + side[0]); setI(k, vr::Prop_ControllerRoleHint, hand ? 2 : 1);
    setB(k, vr::Prop_WillDriftInYaw, false); setB(k, vr::Prop_DeviceIsWireless, true); setB(k, vr::Prop_DeviceProvidesBatteryStatus, true);
    const char *st[] = {"off", "searching", "searching_alert", "ready", "ready_alert", "error", "standby", "ready_low"};
    for (int n = 0; n < 8; n++) setS(k, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + n), "{n3ldp}/icons/pad_" + side + "_" + st[n] + ".png"); // SteamVR keeps recoloured copies of an icon and never renews them: a changed icon needs a new name
    const char *btn[NB] = {"/input/system/click", "/input/application_menu/click", hand ? "/input/a/click" : "/input/x/click", hand ? "/input/b/click" : "/input/y/click",
                           "/input/joystick/click", "/input/trigger/click", "/input/grip/click", hand ? "/input/a/touch" : "/input/x/touch", hand ? "/input/b/touch" : "/input/y/touch",
                           "/input/joystick/touch", "/input/trigger/touch", "/input/grip/touch", "/input/thumbrest/touch"};
    for (int n = 0; n < NB; n++) g_input->CreateBooleanComponent(k, btn[n], &b[n]);
    const char *scl[NS] = {"/input/joystick/x", "/input/joystick/y", "/input/trigger/value", "/input/grip/value"};
    for (int n = 0; n < NS; n++) g_input->CreateScalarComponent(k, scl[n], &sc[n], 0, n < TV ? 1 : 0);
    int32_t e = g_input->CreateSkeletonComponent(k, hand ? "/input/skeleton/right" : "/input/skeleton/left", hand ? "/skeleton/hand/right" : "/skeleton/hand/left", "/pose/raw", 0, nullptr, 0, &skel);
    if (e) { logf("skeleton component refused (%d)", e); skel = 0; }
    uint64_t hp = 0; g_input->CreateHapticComponent(k, "/output/haptic", &hp); haptic = hp; c = k; id = i;
    return 0;
  }
  void Deactivate() override { id = ~0u; c = 0; }
  void EnterStandby() override {}
  void *GetComponent(const char *) override { return nullptr; }
  void DebugRequest(const char *, char *p, uint32_t n) override { if (n) p[0] = 0; }
  vr::DriverPose_t GetPose() override { std::lock_guard l(lock); return last; }
  void submit(const vr::DriverPose_t &p) {
    { std::lock_guard l(lock); last = p; }
    uint32_t i = id; if (i != ~0u) g_host->TrackedDevicePoseUpdated(i, p, sizeof p);
  }
  StuckRest rest;
  void keys(Keys k, double off, double now, const float *fingers = nullptr) { // called for every packet, from the link thread only
    if (id == ~0u) return;
    bool was = rest.stuck; k.touch = rest.filter(k.touch, now, cfg().stuckRest);
    if (rest.stuck != was) logf("%s thumb rest %s", hand ? "right" : "left", rest.stuck ? "sensor is stuck on (touched together with the stick), ignored until it lets go" : "sensor works again");
    auto bit = [](int v, int m) { return (v & m) != 0; };
    bool v[NB] = {bit(k.buttons, N3L_BTN_HOME), bit(k.buttons, N3L_BTN_APP), bit(k.buttons, N3L_BTN_AX), bit(k.buttons, N3L_BTN_BY), bit(k.buttons, N3L_BTN_STICK),
                  k.trigger > 0.9f, k.grip > 0.9f || (bit(k.buttons, N3L_BTN_GRIP) && k.grip <= 0),
                  bit(k.touch, N3L_TCH_AX) || bit(k.buttons, N3L_BTN_AX), bit(k.touch, N3L_TCH_BY) || bit(k.buttons, N3L_BTN_BY), bit(k.touch, N3L_TCH_STICK) || bit(k.buttons, N3L_BTN_STICK),
                  bit(k.touch, N3L_TCH_TRIGGER) || k.trigger > 0.02f, k.grip > 0.02f || bit(k.buttons, N3L_BTN_GRIP), bit(k.touch, N3L_TCH_THUMBREST)};
    for (int n = 0; n < NB; n++) if (prevB[n] != (int)v[n]) { g_input->UpdateBooleanComponent(b[n], v[n], off); prevB[n] = v[n]; }
    float f[NS] = {k.x, k.y, k.trigger, k.grip > 0 ? k.grip : bit(k.buttons, N3L_BTN_GRIP) ? 1.f : 0.f};
    for (int n = 0; n < NS; n++) if (prevS[n] != f[n]) { g_input->UpdateScalarComponent(sc[n], f[n], off); prevS[n] = f[n]; }
    if (skel && now - lastSkel > 0.010) { // finger poses follow the touch sensors
      float a = lastSkel ? 1.f - std::exp(-(float)std::min(now - lastSkel, 0.2) / 0.035f) : 1.f; lastSkel = now;
      const bool on[4] = {v[tSTICK], v[tAX], v[tBY], v[tREST]}, down[4] = {v[STICK], v[AX], v[BY], false}; float spot[4]; thumbPlace(on, down, spot);
      float want[5] = {0.f, v[tTRIG] ? 0.35f + 0.65f * k.trigger : 0.f, 0.15f + 0.85f * f[GV], 0.15f + 0.85f * f[GV], 0.15f + 0.85f * f[GV]};
      if (fingers) for (int n = 0; n < 5; n++) want[n] = fingers[n];
      bool moved = false; for (int n = 0; n < 5; n++) { float d = (want[n] - curl[n]) * a; if (std::fabs(d) > 1e-4f) moved = true; curl[n] += d; }
      for (int n = 0; n < 4; n++) { float d = ((fingers ? 0.f : spot[n]) - thumbAt[n]) * a; if (std::fabs(d) > 1e-4f) moved = true; thumbAt[n] += d; }
      if (moved || prevB[SYS] < 0 || !skelSent) {
        vr::VRBoneTransform_t t[31]; handPose(hand, curl, 0.8f, t); if (!fingers) thumbPose(hand, thumbAt, t); g_input->UpdateSkeletonComponent(skel, 0, t, 31); handPose(hand, curl, 1.f, t); if (!fingers) thumbPose(hand, thumbAt, t); g_input->UpdateSkeletonComponent(skel, 1, t, 31); skelSent = true;
      }
    }
  }
  bool skelSent = false; float thumbAt[4]{}; // stick, A or X, B or Y, rest
};

// ---------------------------------------------------------------- bare hands as devices of their own, as VRChat asks for: all finger joints, tracking level "full", nothing that pretends to be a controller and nothing that vibrates
struct HandDevice : vr::ITrackedDeviceServerDriver {
  int hand; std::atomic<uint32_t> id{~0u}; std::mutex lock; vr::DriverPose_t last = blankPose(false); uint64_t pinch[4]{}, fist = 0, system = 0, skel = 0, tip = 0, click[2]{};
  explicit HandDevice(int h) : hand(h) {}
  const char *serial() const { return hand ? "PICO-N3L-HAND-R" : "PICO-N3L-HAND-L"; }
  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i); const std::string side = hand ? "right" : "left";
    setS(k, vr::Prop_TrackingSystemName, "pico"); setS(k, vr::Prop_ManufacturerName, "Pico"); setS(k, vr::Prop_ModelNumber, "Neo 3 Link bare hand"); setS(k, vr::Prop_SerialNumber, serial()); setS(k, vr::Prop_RegisteredDeviceType, std::string("n3ldp/") + serial());
    setS(k, vr::Prop_ControllerType, "n3ldp_hand"); setS(k, vr::Prop_InputProfilePath, "{n3ldp}/input/n3ldp_hand_profile.json"); setS(k, vr::Prop_RenderModelName, std::string("{n3ldp}/rendermodels/hand_") + side[0]); setI(k, vr::Prop_ControllerRoleHint, hand ? 2 : 1);
    setB(k, vr::Prop_WillDriftInYaw, false); setB(k, vr::Prop_DeviceIsWireless, true); setB(k, vr::Prop_DeviceProvidesBatteryStatus, false);
    const char *st[] = {"off.png", "searching.gif", "searching.gif", "ready.png", "ready.png", "off.png", "off.png", "ready.png"}; for (int n = 0; n < 8; n++) setS(k, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + n), "{vrlink}/icons/" + side + "_handtracking_" + st[n]);
    const char *f[] = {"/input/index_pinch/value", "/input/middle_pinch/value", "/input/ring_pinch/value", "/input/pinky_pinch/value"}; for (int n = 0; n < 4; n++) g_input->CreateScalarComponent(k, f[n], &pinch[n], 0, 0);
    g_input->CreateScalarComponent(k, "/input/grip/value", &fist, 0, 0); g_input->CreateBooleanComponent(k, "/input/system/click", &system);
    g_input->CreateScalarComponent(k, "/input/menu_click/value", &click[0], 0, 0); g_input->CreateScalarComponent(k, "/input/menu_rightclick/value", &click[1], 0, 0); // only SteamVR's own windows listen to these, so games keep every finger whatever is chosen
    vr::VRBoneTransform_t t[31]; const float open[5] = {}; handPose(hand, open, 1, t); int32_t e = g_input->CreateSkeletonComponent(k, ("/input/skeleton/" + side).c_str(), ("/skeleton/hand/" + side).c_str(), "/pose/raw", 2, t, 31, &skel);
    if (e) { logf("hand skeleton refused (%d)", e); skel = 0; }
    if (!g_input4 || g_input4->CreatePoseComponent(k, "/pose/tip", &tip)) { logf("this SteamVR takes no pointer from the hand, the laser follows the back of the hand"); tip = 0; }
    id = i; return 0;
  }
  void Deactivate() override { id = ~0u; }
  void EnterStandby() override {}
  void *GetComponent(const char *) override { return nullptr; }
  void DebugRequest(const char *, char *p, uint32_t n) override { if (n) p[0] = 0; }
  vr::DriverPose_t GetPose() override { std::lock_guard l(lock); return last; }
  void submit(const vr::DriverPose_t &p) { { std::lock_guard l(lock); last = p; } uint32_t i = id; if (i != ~0u) g_host->TrackedDevicePoseUpdated(i, p, sizeof p); }
  void show(const HandReader::Out *o) { // null: nothing may stay pressed
    if (id == ~0u) return; for (int n = 0; n < 4; n++) g_input->UpdateScalarComponent(pinch[n], o && !o->system ? o->pinch[n] : 0.f, 0); g_input->UpdateScalarComponent(fist, o ? o->fist : 0.f, 0);
    g_input->UpdateBooleanComponent(system, o && o->act == HandReader::Menu, 0);
    const Settings s = cfg(); for (int c = 0; c < 2; c++) { float v = 0; if (o && !o->system) for (int f = 0; f < 3; f++) if (s.point[f] == c + 1) v = std::max(v, f == 2 ? o->fist : o->pinch[f]); g_input->UpdateScalarComponent(click[c], v, 0); }
    if (o && tip) { vr::HmdMatrix34_t m; const V3 c[4] = {rotate(o->tip.q, {1, 0, 0}), rotate(o->tip.q, {0, 1, 0}), rotate(o->tip.q, {0, 0, 1}), o->tip.p}; for (int i = 0; i < 4; i++) m.m[0][i] = (float)c[i].x, m.m[1][i] = (float)c[i].y, m.m[2][i] = (float)c[i].z; g_input4->UpdatePoseComponent(tip, &m, 0); }
    if (o && skel) g_input->UpdateSkeletonComponent(skel, 0, o->bone, 31), g_input->UpdateSkeletonComponent(skel, 1, o->bone, 31);
  }
};

// ---------------------------------------------------------------- trackers: body parts and objects
struct Tracker : vr::ITrackedDeviceServerDriver {
  const std::string name, type, model, profile; std::atomic<uint32_t> id{~0u}; std::atomic<uint64_t> props{0}; std::mutex lock; vr::DriverPose_t last = blankPose(false); BodyPoint point; bool shown = false, held = false;
  explicit Tracker(const Part &p) : name(std::string("BODY-") + p.name), type(std::string("vive_tracker_") + p.type), model(std::string("PICO body tracking, ") + p.role), profile("tracker/" + type) {} // the types games already know how to use
  explicit Tracker(uint32_t object) : name("OBJECT-" + hex(object)), type("vive_tracker"), model("PICO Motion Tracker"), profile(type) {}
  static std::string hex(uint32_t v) { char s[8]; snprintf(s, sizeof s, "%04X", (v ^ v >> 16) & 0xFFFF); return s; }
  std::string serial() const { return "PICO-N3L-" + name; }
  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i); const bool object = type == "vive_tracker";
    setS(k, vr::Prop_TrackingSystemName, "pico"); setS(k, vr::Prop_ManufacturerName, "Pico"); setS(k, vr::Prop_ModelNumber, model); setS(k, vr::Prop_SerialNumber, serial());
    setS(k, vr::Prop_RegisteredDeviceType, "n3ldp/" + serial()); setS(k, vr::Prop_ControllerType, type); setS(k, vr::Prop_InputProfilePath, "{htc}/input/" + profile + "_profile.json");
    setS(k, vr::Prop_RenderModelName, "{htc}vr_tracker_vive_1_0"); setI(k, vr::Prop_ControllerRoleHint, vr::TrackedControllerRole_OptOut);
    setB(k, vr::Prop_WillDriftInYaw, false); setB(k, vr::Prop_DeviceIsWireless, true); setB(k, vr::Prop_DeviceProvidesBatteryStatus, object);
    const char *st[] = {"off", "searching", "searching_alert", "ready", "ready_alert", "error", "standby", "ready_low"};
    for (int m = 0; m < 8; m++) setS(k, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + m), std::string("{htc}/icons/tracker_status_") + st[m] + ".png");
    props = k; id = i; return 0;
  }
  void Deactivate() override { id = ~0u; props = 0; }
  void EnterStandby() override {}
  void *GetComponent(const char *) override { return nullptr; }
  void DebugRequest(const char *, char *p, uint32_t m) override { if (m) p[0] = 0; }
  vr::DriverPose_t GetPose() override { std::lock_guard l(lock); return last; }
  void submit(const vr::DriverPose_t &p) {
    { std::lock_guard l(lock); last = p; }
    uint32_t i = id; if (i != ~0u) g_host->TrackedDevicePoseUpdated(i, p, sizeof p);
  }
};

// ---------------------------------------------------------------- link thread
class Session {
public:
  Hmd hmd; Controller ctrl[2]{Controller(0), Controller(1)}; HandDevice bare[2]{HandDevice(0), HandDevice(1)}; std::atomic<bool> bareSeen[2]{}; std::unique_ptr<Tracker> body[kPartCount];
  struct Object { uint32_t id = 0; std::unique_ptr<Tracker> t; double at = -9; std::atomic<int> battery{-1}; } object[6]; std::atomic<int> objects{0}; // Motion Trackers on objects, each with its own number for as long as SteamVR runs
  std::atomic<bool> bodySeen{false};
  std::atomic<bool> game{false}, seen[2]{}, opticsDirty{false}, fringeDirty{false}, boundaryDirty{false}, gotAxis{false}, gotIpd{false}, saveLatency{false}; std::atomic<int> battery[2]{-1, -1};
  std::vector<std::pair<float, float>> boundary; std::mutex boundaryLock;
  bool start() {
    Settings s = cfg(); if (s.udpPort) tx_.reset(new UdpTransport(s.udpPort)); else tx_.reset(new HidTransport);
    if (s.ipd > 0) hmd.optics.ipd = (float)s.ipd;
    for (int i = 0; i < kPartCount; i++) body[i].reset(new Tracker(kParts[i]));
    wifi_.wantHands = s.hands && s.pads; wifi_.hands = [this](const n3w_hands &d, double now) { fromHands(d, now); }; wifi_.objects = [this](const n3w_objects &d, double now) { fromObjects(d, now); };
    if (s.wifi && !wifi_.start(s.address, [this](const n3w_data &d, bool any, double now) { fromApp(d, any, now); }, [](int found, const char *a) { logf(found ? "headset app found at %s" : "headset app at %s stopped answering", a); })) logf("no network for the headset app");
    run_ = true; reader_ = std::thread([this] { urgentThread(); readLoop(); }); writer_ = std::thread([this] { writeLoop(); }); return true;
  }
  void stop() {
    wifi_.stop(); if (!run_) return;
    run_ = false; { std::lock_guard l(hl_); } cv_.notify_all(); reader_.join(); writer_.join(); tx_->close();
  }
  void vibrate(int hand, const vr::VREvent_HapticVibration_t &e) {
    if (hands_) return; // the controllers lie somewhere
    Settings s = cfg(); std::lock_guard l(hl_);
    haptic_[hand].ask(nowSeconds(), std::max(e.fDurationSeconds, 0.f), hapticAmp(e.fAmplitude, s.hapticGain, hapticWeakest(s.minStrength, s.minHaptic, s.maxHaptic)), s.minHaptic, s.hapticGap, s.maxHaptic);
    asked_[hand] = e; asks_++; cv_.notify_all();
  }
  ~Session() { stop(); }
private:
  std::unique_ptr<Transport> tx_; std::thread reader_, writer_; std::atomic<bool> run_{false}; std::mutex wl_, hl_; std::condition_variable cv_; HapticHand haptic_[2]; int asks_ = 0;
  HeadPredictor predictor_; CalmSpeed calm_; FineTurn fine_; ControllerPredictor ctrlPredictor_[2]; FrozenSpeed frozen_[2]; std::atomic<double> buzzUntil_[2]{-9, -9}; LinkClock clock_; double xHead_ = -1, xCtrl_ = -1, headAt_ = 0, ctrlAt_[2] = {0, 0}; double openedAt_ = 0;
  std::vector<std::pair<float, float>> pts_; std::vector<bool> have_; size_t left_ = 0; bool emptyKnown_ = false;

  bool send(const uint8_t *p, size_t n) { std::lock_guard l(wl_); return tx_->write(p, n); }
  // See n3l_buzz for why requests go out twice and pulses until they are confirmed.
  void request(uint8_t what) { uint8_t b[2] = {N3L_CMD_REQUEST, what}; bool a = send(b, 2); Sleep(2); if (!send(b, 2) && !a) logf("request %d not delivered", what); }
  std::atomic<int> buzzMode_{0}, buzzAck_{0}, buzzTries_{0};
  void buzz(int hand, const HapticHand::Out &h) {
    if (!++buzzNo_) buzzNo_ = 1; if (h.strength > 0) buzzUntil_[hand] = nowSeconds() + h.seconds + 0.1;
    n3l_buzz z{buzzNo_, (uint8_t)hand, h.seconds, 160.f, h.strength}; uint8_t b[20]; n3l_pack_buzz(b, &z); buzzSent_++;
    if (buzzMode_ < 2) { send(b, sizeof b); Sleep(2); send(b, sizeof b); return; } // PICO's service plays it, or an older helper
    for (int i = 0; i < 40 && run_; i++) { // 0.16 s at most. A confirmation takes about 5 ms, so there is usually one repeat too many, which is ignored
      if (!send(b, sizeof b)) return;
      buzzTries_++; for (int k = 0; k < 4; k++) { Sleep(1); if (buzzAck_ == z.no) return; }
    }
  }
  vr::VREvent_HapticVibration_t asked_[2]{}; // what SteamVR asked for last, for the log
  uint8_t buzzNo_ = 0; std::atomic<int> buzzSent_{0}; int buzzLogged_ = 0, buzzPlayed_ = -1, buzzTotal_ = 0; double buzzAt_ = 0; bool buzzKnown_ = false;
  void buzzReport(const n3l_xinfo &x, double now) { // how many pulses the controllers really got
    buzzMode_ = x.buzz;
    if (!buzzKnown_) { buzzKnown_ = true; logf(x.buzz ? "headset helper plays vibration" : "this headset helper is too old to play vibration"); }
    if (buzzPlayed_ >= 0) buzzTotal_ += (uint16_t)(x.buzzed - (uint16_t)buzzPlayed_); buzzPlayed_ = x.buzzed;
    int n = buzzSent_; if (n != buzzLogged_ && now - buzzAt_ > 5) { buzzLogged_ = n; buzzAt_ = now; std::lock_guard l(hl_); logf("vibration pulses: %d sent, %d played, %d packets, %d requests", n, buzzTotal_, buzzTries_.load(), asks_);
      for (int h = 0; h < 2; h++) if (asked_[h].fAmplitude > 0) { logf("  last asked for, %s: %.1f ms, %.0f Hz, strength %.3f", h ? "right" : "left", asked_[h].fDurationSeconds * 1000, asked_[h].fFrequency, asked_[h].fAmplitude); asked_[h] = {}; } }
  }
  void writeLoop() {
    while (run_) {
      HapticHand::Out h[2]; bool set[2];
      {
        std::unique_lock l(hl_);
        for (double d; run_ && (d = std::min(haptic_[0].due(), haptic_[1].due()) - nowSeconds()) > 0;) if (d > 1) cv_.wait(l); else cv_.wait_for(l, std::chrono::duration<double>(d));
        if (!run_) return;
        for (int i = 0; i < 2; i++) set[i] = haptic_[i].next(nowSeconds(), h[i]);
      }
      for (int i = 0; i < 2; i++) if (set[i]) buzz(i, h[i]);
    }
  }
  // ---- the headset app: touch when there is no helper, and body tracking
  WifiLink wifi_; LinkClock appClock_; RoomMatch room_; std::atomic<int> appTouch_[2]{0, 0}; std::atomic<double> appAt_{-9}, bodyAt_{-9}; int appPackets_ = 0, appLost_ = 0, appCal_ = -1; uint16_t appSeq_ = 0; double appLog_ = 0, appGap_ = 0, appLast_ = 0;
  struct HeadAt { double t = -9; Pose s; } heads_[64]; int headNo_ = 0; std::mutex headLock_; // the last heads from the cable
  std::atomic<int> appKeys_{0}; int helperKeys_ = 0; // the headset's own buttons
  uint8_t touchFromApp(int h, double now) const { return now - appAt_ < 0.3 ? (uint8_t)appTouch_[h].load() : 0; }
  // Wi-Fi pauses for 0.1 s now and then: stay there, SteamVR would let a moving foot fly on
  static void hold(Tracker &b) { b.held = true; Pose h = b.point.s; h.p = h.p + h.v * 0.05; h.v = h.w = {}; b.submit(makePose(h, 0, 1, 10, 30)); }
  uint16_t objectSeq_ = 0; double objectsAt_ = -9;
  void fromObjects(const n3w_objects &d, double now) { // Motion Trackers on objects, also from the network thread
    if (now - objectsAt_ < 0.5 && (int16_t)(d.seq - objectSeq_) <= 0) return; // overtaken on the way
    objectSeq_ = d.seq; objectsAt_ = now; if (!room_.ready) return;
    const double t = appClock_.add(2, d.t_us * 1e-6, now);
    for (const n3w_object &x : d.o) {
      if (!x.id || !x.seen) continue;
      int n = objects, k = 0; while (k < n && object[k].id != x.id) k++;
      if (k == n) { if (n == (int)std::size(object)) continue; object[k].id = x.id; object[k].t.reset(new Tracker(x.id)); objects = n + 1; logf("object tracker %s arrives", object[k].t->name.c_str()); }
      Object &o = object[k]; Tracker &b = *o.t; o.at = now; o.battery = x.battery;
      Pose p; p.p = {x.pose.p[0], x.pose.p[1], x.pose.p[2]}; p.q = normalized({x.pose.q[0], x.pose.q[1], x.pose.q[2], x.pose.q[3]}); p = room_.apply(p);
      vr::DriverPose_t v = makePose(b.point.push(t, p.p, p.q /* PICO's axes are those of SteamVR's tracker model: face -z, lower edge +y */), t - now, 1, 10, 30); if (x.seen == 2) v.result = vr::TrackingResult_Running_OutOfRange; // the cameras do not see it: SteamVR shows it greyed at its last place
      b.submit(v); b.shown = true; b.held = false;
    }
  }
  void restObjects(double now) {
    for (int k = 0, n = objects; k < n; k++) { Object &o = object[k]; Tracker &b = *o.t; if (!b.shown) continue; if (now - o.at > 0.5) { b.shown = false; b.submit(blankPose(false)); logf("object tracker %s is gone", b.name.c_str()); } else if (now - o.at > 0.045 && !b.held) hold(b); }
  }
  void fromApp(const n3w_data &d, bool any, double now) { // from the network thread
    restObjects(now);
    if (any) {
      double t = appClock_.add(0, d.t_us * 1e-6, now); for (int h = 0; h < 2; h++) appTouch_[h] = d.flags & (h ? N3W_F_RIGHT : N3W_F_LEFT) ? d.keys[h].touch & 31 : 0;
      appKeys_ = (d.flags & N3W_F_SYSTEM ? 1 : 0) | (d.flags & N3W_F_SELECT ? 2 : 0);
      if (appAt_ < 0) logf("touch sensors come from the headset app");
      if (now - appAt_ < 1) appGap_ = std::max(appGap_, now - appAt_), appLost_ += std::clamp((int)(uint16_t)(d.seq - appSeq_) - 1, 0, 200); appSeq_ = d.seq; appPackets_++; appAt_ = now;
      int cal = d.trackers * 2 + !!(d.flags & N3W_F_CALIBRATED) + (d.h.zero << 8); if (cal != appCal_) { appCal_ = cal; logf("motion trackers: %d connected%s (PICO's state: calibration %d, reason %d, body %d, reason %d)", d.trackers, !d.trackers ? "" : cal & 1 ? ", calibrated" : ", not calibrated", d.h.zero & 15, d.h.zero >> 4 & 15, d.h.zero >> 8 & 15, d.h.zero >> 12); }
      auto pose = [](const n3w_pose &p) { Pose o; o.p = {p.p[0], p.p[1], p.p[2]}; o.q = normalized({p.q[0], p.q[1], p.q[2], p.q[3]}); return o; };
      if (d.flags & N3W_F_HEAD) {
        HeadAt best; { std::lock_guard l(headLock_); for (auto &x : heads_) if (std::fabs(x.t - t) < std::fabs(best.t - t)) best = x; }
        if (std::fabs(best.t - t) < 0.03 && (!room_.ready || (len(best.s.v) < 0.25 && len(best.s.w) < 0.5)) && room_.add(pose(d.head), best.s, now)) logf("app and cable rooms matched: shift %.3f %.3f %.3f m, turn %.1f degrees", room_.shift.x, room_.shift.y, room_.shift.z, room_.yaw * 57.29578);
      }
      if ((d.flags & N3W_F_BODY) && room_.ready) {
        if (!bodySeen.exchange(true)) logf("body tracking arrives");
        bodyAt_ = now; Settings s = cfg();
        for (int i = 0; i < kPartCount; i++) {
          Tracker &b = *body[i]; if (!s.part[i]) { if (b.shown) b.shown = false, b.submit(blankPose(false)); continue; }
          Pose q = room_.apply(pose(d.joint[kParts[i].joint])); b.submit(makePose(b.point.push(t, q.p, q.q), t - now, 1, 10, 30)); b.shown = true; b.held = false;
        }
      }
      if (now - appLog_ > 60) { if (appLog_) logf("headset app: %d packets in a minute, %d lost, longest wait %.0f ms", appPackets_, appLost_, appGap_ * 1000); appLog_ = now; appPackets_ = appLost_ = 0; appGap_ = 0; }
    }
    if (!any && bodyAt_ > 0 && now - bodyAt_ > 0.045) for (auto &b : body) if (b->shown && !b->held) hold(*b);
    if (bodyAt_ > 0 && now - bodyAt_ > 0.5) { bodyAt_ = -9; logf("no body tracking for half a second"); for (auto &b : body) if (b->shown) b->shown = false, b->submit(blankPose(false)); }
  }
  // ---- bare hands, from the app. Read in the network thread, handed to SteamVR by the link thread like the controllers.
  HandReader hand_[2]{HandReader(0), HandReader(1)}; struct HandNow { bool fresh = false; double at = -9, t = 0; HandReader::Out o; } handNow_[2]; std::mutex handLock_; std::atomic<double> handsAt_{-9}; bool handOn_[2]{}, handPads_ = false; std::atomic<bool> hands_{false}; uint16_t handSeq_ = 0;
  void fromHands(const n3w_hands &d, double now) {
    if (now - handsAt_ < 0.5 && (int16_t)(d.seq - handSeq_) <= 0) return; handSeq_ = d.seq; if (!room_.ready || !cfg().hands || !cfg().pads) return;
    double t = appClock_.add(1, d.t_us * 1e-6, now) + d.ahead_us * 1e-6; const Settings s = cfg(); std::lock_guard l(handLock_); handsAt_ = now; for (int h = 0; h < 2; h++) for (int f = 0; f < 2; f++) hand_[h].act[f] = s.palm[h][f];
    for (int h = 0; h < 2; h++) {
      const n3w_hand &k = d.hand[h]; if (!k.seen) { if (now - handNow_[h].at > 0.25) hand_[h].forget(); continue; }
      V3 j[26]; Q w[26]; for (int i = 0; i < 26; i++) { Pose p; p.p = {k.wrist[0] + k.joint[i][0] * 1e-4, k.wrist[1] + k.joint[i][1] * 1e-4, k.wrist[2] + k.joint[i][2] * 1e-4}; p.q = normalized({k.turn[i][3] / 32767., k.turn[i][0] / 32767., k.turn[i][1] / 32767., k.turn[i][2] / 32767.}); p = room_.apply(p); j[i] = p.p; w[i] = p.q; }
      Pose a; const bool aim = k.aim_turn[0] || k.aim_turn[1] || k.aim_turn[2] || k.aim_turn[3]; if (aim) { a.p = {k.wrist[0] + k.aim[0] * 1e-4, k.wrist[1] + k.aim[1] * 1e-4, k.wrist[2] + k.aim[2] * 1e-4}; a.q = normalized({k.aim_turn[3] / 32767., k.aim_turn[0] / 32767., k.aim_turn[1] / 32767., k.aim_turn[2] / 32767.}); a = room_.apply(a); }
      Pose e; e.p = {d.head.p[0], d.head.p[1], d.head.p[2]}; HandNow n; if (hand_[h].read(j, w, room_.apply(e).p, t, n.o, aim ? &a : nullptr)) { n.fresh = true; n.at = now; n.t = t; handNow_[h] = n; }
    }
  }
  bool handsLive(double now) const { return now - handsAt_ < 0.4; } // PICO tracks hands, so the controllers lie somewhere
  int handKeys_[2]{}; // bits for hmd.buttons()
  void letGo(int h, bool live) { handOn_[h] = false; handKeys_[h] = 0; if (handPads_) ctrl[h].submit(blankPose(false)), ctrl[h].keys({}, 0, nowSeconds()); else bare[h].submit(blankPose(live)), bare[h].show(nullptr); }
  void hands(double now) { // from idle(), at least 50 times a second
    const Settings s = cfg(); wifi_.wantHands = s.hands && s.pads; const bool live = handsLive(now) && s.hands && s.pads;
    if (live && s.handPads != handPads_) for (int h = 0; h < 2; h++) letGo(h, false); // the other way chosen while hands are up
    handPads_ = s.handPads; if (live != hands_) { hands_ = live; logf(live ? handPads_ ? "bare hands take over from the controllers" : "bare hands, the controllers rest" : "no hand tracking any more, back to the controllers"); if (live) for (int h = 0; h < 2; h++) if (ctrlAt_[h]) ctrlAt_[h] = 1e-9; } // idle() tells SteamVR they are gone
    for (int h = 0; h < 2; h++) {
      HandNow n; { std::lock_guard l(handLock_); n = handNow_[h]; handNow_[h].fresh = false; }
      if (live && n.fresh) {
        handOn_[h] = true; handKeys_[h] = n.o.act > HandReader::Menu ? 1 << n.o.act : n.o.act && handPads_ ? 1 << 5 : 0; /* not as a button of the controllers: in PICO's layout only the left one opens the menu */ const vr::DriverPose_t p = makePose(n.o.pose, n.t - now, 1, 10, 30);
        if (handPads_) { ctrlAt_[h] = 0; ctrl[h].submit(p); ctrl[h].keys(n.o.keys, 0, now, n.o.curl); seen[h] = true; } else { bareSeen[h] = true; bare[h].submit(p); bare[h].show(&n.o); }
      } else if (handOn_[h] && (!live || now - n.at > 0.4)) letGo(h, live); // out of sight: nothing may stay pressed
      else if (!live && !handPads_ && bare[h].last.deviceIsConnected) letGo(h, false);
    }
  }
  bool helperFresh(double now) const { return xHead_ > 0 && now - xHead_ < 0.5; }
  void readLoop() {
    const double born = nowSeconds(); bool open = false, told = false; int stage = 0, asked = 0; double at = 0, lastData = 0; bool haveHead = false; uint8_t p[N3L_PAYLOAD];
    while (run_) {
      if (!open) {
        { std::lock_guard l(wl_); open = tx_->open(); }
        if (!open && !told) if (auto *h = dynamic_cast<HidTransport *>(tx_.get()); h && h->denied) told = true, logf("the headset is there but may not be opened: the rule for /dev/hidraw is missing, run the installer again");
        if (!open) { idle(nowSeconds()); Sleep(250); continue; }
        logf("headset link opened"); openedAt_ = nowSeconds(); stage = asked = 0; buzzKnown_ = false; buzzPlayed_ = -1; emptyKnown_ = false; pts_.clear(); have_.clear(); left_ = 0; haveHead = false; at = lastData = nowSeconds();
        request(0); // ask for lens calibration and boundary, as PICO's driver does
      }
      int r = tx_->read(p, 20); double now = nowSeconds();
      if (r < 0) { logf("headset link lost"); hmd.worn(true); std::lock_guard l(wl_); tx_->close(); open = false; continue; }
      if (r > 0) { int type = p[1] >> 5; if (packet(p, type, now)) haveHead = true, lastData = now; if (type == N3L_T_BOUNDARY && stage == 0 && left_ == 0 && !have_.empty()) at = -1e9; }
      if (stage == 0 && now - at > 2.0 && !helperFresh(now)) { request(1); stage = 1; at = lastData = now; } // start PICO's own stream: right after the boundary, or after 2 s without one. Not while the helper delivers: both together fill the USB link and controller poses arrive up to 0.2 s late
      // The helper may have caught the request for the boundary, or PICO's service was not ready: ask again a few times.
      if (stage == 0 && helperFresh(now) && !have_.empty() && left_ == 0) asked = 99;
      if (stage == 0 && helperFresh(now) && asked < 35 && now - at > (asked < 5 ? 2.0 : 10.0)) { asked++; at = now; request(0); }
      if (stage == 1 && now - lastData > 3.0) { if (haveHead) logf("no tracking data, asking again"); haveHead = false; request(0); stage = 0; at = now; pts_.clear(); have_.clear(); left_ = 0; }
      idle(now);
    }
    logf("link thread used %.2f s of CPU in %.0f s", threadCpuSeconds(), nowSeconds() - born);
  }
  // tuneWithControllers = 1: hold both grips and push the right stick up or down to change the panel latency by 1 ms.
  // A pulse on the right hand means raised, on the left lowered. Letting go of the grips saves it.
  bool tuning_ = false, pushed_ = false, changed_ = false;
  // While the "adjust hidden area" window is open the same grip and stick change the hidden area instead, smoothly.
  double maskAt_ = 0, gripAt_[2]{-9, -9}; // gripAt_: when each grip was last held, for a headset without root
  void tune(bool both, const Keys &right) {
    double now = nowSeconds();
    if (now - g_maskTool < 1) {
      double dt = std::min(now - maskAt_, 0.05), m = cfg().mask; maskAt_ = now; tuning_ = changed_ = pushed_ = false;
      if (both && std::fabs(right.y) > 0.25) setMask((m > 0 ? m : kMaskOff) + right.y * 0.12 * dt);
      return;
    }
    both = both && cfg().tune;
    if (!both) { if (tuning_ && changed_) saveLatency = true; tuning_ = changed_ = pushed_ = false; return; }
    tuning_ = true; double y = right.y;
    if (std::fabs(y) < 0.3) pushed_ = false;
    if (std::fabs(y) < 0.7 || pushed_) return;
    pushed_ = changed_ = true; double v; { std::lock_guard l(g_cfgLock); g_cfg.vsyncToPhotons = std::clamp(g_cfg.vsyncToPhotons + (y > 0 ? 0.001 : -0.001), 0.001, 0.08); v = g_cfg.vsyncToPhotons; }
    { std::lock_guard l(hl_); haptic_[y > 0 ? 1 : 0].ask(nowSeconds(), 0.12, 1.f, 0.12, 0.03); } cv_.notify_all(); logf("panel latency %.0f ms", v * 1000);
  }
  void idle(double now) { // tell SteamVR when tracking data stops
    hands(now);
    if (headAt_ && now - headAt_ > 0.3) { headAt_ = 0; hmd.submit(blankPose(true)); }
    for (int h = 0; h < 2; h++) if (ctrlAt_[h] && now - ctrlAt_[h] > 0.5) { ctrlAt_[h] = 0; ctrl[h].submit(blankPose(false)); ctrl[h].keys({}, 0, now); }
    hmd.buttons((helperFresh(now) ? helperKeys_ : 0) | (now - appAt_ < 0.3 ? appKeys_.load() : 0) | handKeys_[0] | handKeys_[1]);
  }
  void head(Pose q, double t, double now) {
    Settings s = cfg(); q.v = velocityAtHead(q, s.sensor); { std::lock_guard l(headLock_); heads_[headNo_++ & 63] = {t, q}; }
    predictor_.push(t, q.w, q.v); double ahead = 0;
    if (s.predictor && s.headPrediction > 0 && len(q.v) < 10 && len(q.w) < 35) { // up to about the middle between what the compositor (20 ms) and a game (30 ms) ask for
      ahead = HeadPredictor::reach(s.predictAhead > 0 ? s.predictAhead : s.vsyncToPhotons + 0.015); q = s.gentle ? predictor_.gentle(q, ahead) : predictor_.ahead(q, ahead); if (s.calmRecordings) calm_.push(t, q);
    }
    vr::DriverPose_t p = makePose(q, t - s.poseLatency - now, s.headPrediction, 10, 35); p.poseTimeOffset += ahead; hmd.submit(p); headAt_ = now;
  }
  void controller(int h, Pose q, double t, double now) {
    Settings s = cfg(); if (!s.pads) { if (ctrlAt_[h]) ctrlAt_[h] = 1e-9; return; }
    if (hands_) return; // switched off: idle() tells SteamVR they are gone
    double m = h ? -1 : 1; if (s.buzzFix) frozen_[h].fix(h, t, now < buzzUntil_[h], q); ctrlPredictor_[h].push(t, q.p, q.v, q.w); ctrlPredictor_[h].calm(q, t, s.ctrlCalm, s.ctrlSense); q.w = worldToBody(q.q, q.w);
    double ahead = 0, extra = s.ctrlExtra * ctrlPredictor_[h].quick(); // looking further ahead shows more of the tracking's noise, which the eye sees in slow movement
    if (s.ctrlPredictor && s.ctrlPrediction > 0 && len(q.v) < 25 && len(q.w) < 60) {
      ahead = ControllerPredictor::reach((s.predictAhead > 0 ? s.predictAhead : s.vsyncToPhotons + 0.015) + extra); q = ctrlPredictor_[h].ahead(q, ahead);
    }
    constexpr double d = 3.14159265358979 / 360; V3 r = s.ctrlRot[s.gameGrip && game], o = s.ctrlOff[s.gameGrip && game], e{r.x * d, r.y * m * d, r.z * m * d};
    Q rot = Q{std::cos(e.z), 0, 0, std::sin(e.z)} * Q{std::cos(e.y), 0, std::sin(e.y), 0} * Q{std::cos(e.x), std::sin(e.x), 0, 0};
    V3 off{o.x * m, o.y, o.z}; if (!(s.gameGrip && game)) holdLikeTouch(rot, off, m); // PICO's own placement is for its own zero point
    vr::DriverPose_t p = makePose(attach(q, rot, off), t - s.poseLatency - now, s.ctrlPrediction, 25, 60);
    p.poseTimeOffset += ahead - extra; // PICO's headset service sends the pose of 20 ms later and its driver calls that the present one
    ctrl[h].submit(p); ctrlAt_[h] = now; seen[h] = true;
  }
  // Every lens update stops the picture for half a second, so once running only a real change counts
  // (over 0.4 mm), and only when the slider has rested for a second.
  float ipdSeen_ = 0; double ipdAt_ = 0;
  void setIpd(float ipd, bool fromHelper = false) {
    if (cfg().ipd > 0) { gotIpd = true; return; }
    if (!(ipd > 0.05f && ipd < 0.08f)) return;
    std::lock_guard l(hmd.lock); double now = nowSeconds();
    if (!gotIpd) { if (!fromHelper && nowSeconds() - openedAt_ < 1.5) return; logf("lens spacing %.2f mm (%s)", ipd * 1000, fromHelper ? "helper" : "PICO packet"); hmd.optics.ipd = ipd; hmd.selectAxis(); opticsDirty = true; gotIpd = true; return; }
    if (std::fabs(ipd - ipdSeen_) > 0.0003f) ipdSeen_ = ipd, ipdAt_ = now;
    if (std::fabs(ipd - hmd.optics.ipd) < 0.0004f || now - ipdAt_ < 1) return;
    logf("lens spacing changed from %.2f to %.2f mm", hmd.optics.ipd * 1000, ipd * 1000); hmd.optics.ipd = ipd; hmd.selectAxis(); opticsDirty = true;
  }
  bool packet(const uint8_t *p, int type, double now) { // true if it carried tracking data
    bool helper = xHead_ > 0 && now - xHead_ < 0.25;
    if (type >= N3L_T_X_HEAD && p[0] != N3L_MAGIC) return false;
    switch (type) {
    case N3L_T_X_HEAD: {
      n3l_xhead x; n3l_unpack_xhead(p, &x); double t = clock_.add(type, x.t_us * 1e-6, now);
      if (xHead_ < 0) logf("headset helper active: touch sensors and timestamped poses available");
      xHead_ = now; if (x.flags & N3L_F_HEAD_VALID) head(fromWire(x.head), t, now);
      helperKeys_ = (x.flags & N3L_F_SYSTEM ? 1 : 0) | (x.flags & N3L_F_SELECT ? 2 : 0); buzzAck_ = x.buzz_no; double dz = cfg().stickDeadzone; tune(x.keys[0].grip > 200 && x.keys[1].grip > 200, decodeKeys(x.keys[1], (float)dz));
      for (int h = 0; h < 2; h++) if (x.flags & (h ? N3L_F_RIGHT : N3L_F_LEFT)) { if (cfg().pads && !hands_) ctrl[h].keys(decodeKeys(x.keys[h], (float)dz), t - now, now); if (x.battery[h]) battery[h] = x.battery[h] * 20; }
      return true;
    }
    case N3L_T_X_CTRL: {
      n3l_xctrl x; n3l_unpack_xctrl(p, &x); double t = clock_.add(type, x.t_us * 1e-6, now); xCtrl_ = now;
      for (int h = 0; h < 2; h++) if (x.flags & (h ? N3L_F_RIGHT : N3L_F_LEFT)) controller(h, fromWire(x.c[h]), t, now);
      return true;
    }
    case N3L_T_X_INFO: {
      n3l_xinfo x; n3l_unpack_xinfo(p, &x);
      { std::lock_guard l(hmd.lock); if (!hmd.haveGroups && memcmp(hmd.optics.axis, x.axis_mm, 16)) { memcpy(hmd.optics.axis, x.axis_mm, 16); opticsDirty = true; } }
      setIpd(x.ipd_m, true); buzzReport(x, now); hmd.worn(x.worn != 1); return false;
    }
    case N3L_T_HEAD: case N3L_T_LEFT: case N3L_T_RIGHT: {
      if (helper) return true;
      Stock s = decodeStock(p); double t = clock_.add(type, s.t, now);
      if (type == N3L_T_HEAD) { setIpd((p[62] + 578) / 10000.f); s.pose.w = fine_.push(s.t, s.pose.q, s.pose.w); head(s.pose, t, now); return true; }
      if (s.state != 2) return true;
      int h = type - 1; controller(h, s.pose, t, now); s.keys.touch |= touchFromApp(h, now);
      gripAt_[h] = s.keys.grip > 200 ? now : -9; if (h) tune(now - gripAt_[0] < 0.25 && now - gripAt_[1] < 0.25, decodeKeys(s.keys, (float)cfg().stickDeadzone)); // one packet per hand here, so the left grip is remembered
      if (cfg().pads && !hands_) ctrl[h].keys(decodeKeys(s.keys, (float)cfg().stickDeadzone), t - now, now);
      if (s.battery) battery[h] = s.battery <= 5 ? s.battery * 20 : std::min<int>(s.battery, 100);
      return true;
    }
    case N3L_T_AXIS: {
      float g[12]; memcpy(g, p + 4, 48); bool rest = false; for (int i = 4; i < 12; i++) if (std::fabs(g[i]) > 1e-6f) rest = true;
      for (int i = 0; i < 12; i++) if (!(std::fabs(g[i]) < 5)) return false; // millimetres; anything larger is not a calibration
      if (!rest) memcpy(g + 4, g, 16), memcpy(g + 8, g, 16);
      std::lock_guard l(hmd.lock); if (!hmd.haveGroups || memcmp(g, hmd.groups, 48)) { float was[4]; memcpy(was, hmd.optics.axis, 16); memcpy(hmd.groups, g, 48); hmd.haveGroups = true; hmd.selectAxis();
        // The helper has usually sent nearly the same values already. A lens update stops the picture for half a second, so not for less than 0.1 mm.
        bool moved = false; for (int i = 0; i < 4; i++) if (std::fabs(was[i] - hmd.optics.axis[i]) > 0.1f) moved = true;
        if (moved) opticsDirty = true; logf("lens calibration from the headset: left %.3f %.3f right %.3f %.3f mm", hmd.optics.axis[0], hmd.optics.axis[1], hmd.optics.axis[2], hmd.optics.axis[3]); }
      gotAxis = true; return false;
    }
    case N3L_T_BOUNDARY: {
      size_t n = p[2] << 8 | p[3], at = p[4] << 8 | p[5]; if (n == 0 && !emptyKnown_) emptyKnown_ = true, logf("PICO's service has no boundary to send"); if (n == 0 || n > 4096) return false;
      if (have_.size() != n || (left_ == 0 && at == 0)) { have_.assign(n, false); pts_.assign(n, {}); left_ = n; }
      for (size_t i = 0; i < 7 && at + i < n; i++) if (!have_[at + i]) { memcpy(&pts_[at + i].first, p + 6 + 8 * i, 4); memcpy(&pts_[at + i].second, p + 10 + 8 * i, 4); have_[at + i] = true; left_--; }
      if (!left_) { std::lock_guard l(boundaryLock); if (boundary != pts_) { boundary = pts_; boundaryDirty = true; } }
      return false;
    }
    }
    return false;
  }
};

// ---------------------------------------------------------------- picture adjustments, see picture.h
#ifdef _WIN32
struct PictureDevice : vr::ITrackedDeviceServerDriver { // has nothing but a name; with it SteamVR's compositor loads our plug-in
  int32_t Activate(uint32_t i) override { uint64_t k = g_props->TrackedDeviceToPropertyContainer(i); setS(k, vr::Prop_TrackingSystemName, "n3ldp"); setS(k, vr::Prop_ModelNumber, "Neo 3 Link picture adjustments"); setS(k, vr::Prop_SerialNumber, "PICO-N3L-PICTURE"); return 0; }
  void Deactivate() override {}
  void EnterStandby() override {}
  void *GetComponent(const char *) override { return nullptr; }
  void DebugRequest(const char *, char *p, uint32_t n) override { if (n) p[0] = 0; }
  vr::DriverPose_t GetPose() override { return blankPose(false); }
} g_pictureDevice;
struct PicturePlugin : vr::IVRCompositorPluginProvider { // runs inside vrcompositor.exe
  int32_t Init(vr::IVRDriverContext *ctx) override {
    g_log = (vr::IVRDriverLog *)ctx->GetGenericInterface(vr::IVRDriverLog::Version); Picture &p = Picture::get(); p.say = logf; if (p.start(home() / "n3ldp.ini")) logf("picture adjustments loaded"); return 0;
  }
  void Cleanup() override { Picture::get().set({}, false); Picture::get().say = [](const char *, ...) {}; }
  const char *const *GetInterfaceVersions() override { static const char *const v[] = {vr::IVRDriverLog::Version, nullptr}; return v; }
  void *GetComponent(const char *) override { return nullptr; }
} g_picturePlugin;
#endif

// ---------------------------------------------------------------- provider
class Provider : public vr::IServerTrackedDeviceProvider {
  std::unique_ptr<Session> s_; std::filesystem::path ini_; std::filesystem::file_time_type iniTime_{}; bool iniRead_ = false; double nextCheck_ = 0; bool added_[2]{}, addedBare_[2]{}, addedObject_[6]{}, addedBody_[kPartCount]{}; int battery_[2]{-1, -1}; double mask_ = 0, maskAt_ = 0;
  int objectBattery_[6]{-1, -1, -1, -1, -1, -1};

  bool loadIni() { // true if it changed
    std::error_code e; auto at = std::filesystem::last_write_time(ini_, e); if (iniRead_ && at == iniTime_) return false;
    iniRead_ = true; iniTime_ = at; std::ifstream f(ini_, std::ios::binary); std::stringstream t; t << f.rdbuf();
    raw_.parse(t.str()); std::lock_guard l(g_cfgLock); g_cfg = Settings::from(raw_); g_floor = std::clamp(raw_.num("floorHeightCm", 0), -50.0, 50.0) / 100; return true;
  }
  bool deskAsked_ = false; // once per start of SteamVR
#ifdef _WIN32
  HANDLE deskTool_ = nullptr;
#endif
  void showDesktop() { // n3ldp_hidden.exe asks for it as any program may (ShowDashboard) and ends. SteamVR's hidden setting for this loses to Steam's own page when that loads later
    if (deskAsked_) return; deskAsked_ = true; if (!cfg().desktop) return;
#ifdef _WIN32
    if ((deskTool_ = runTool(L"--desktop"))) logf("SteamVR's menu opens with the desktop");
#endif
  }
#ifdef _WIN32
  HANDLE runTool(const wchar_t *what) {
    std::wstring exe = (home() / "bin" / "win64" / "n3ldp_hidden.exe").wstring(), line = L"\"" + exe + L"\" " + what; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { logf("n3ldp_hidden.exe did not start (%lu)", GetLastError()); return nullptr; }
    CloseHandle(pi.hThread); return pi.hProcess;
  }
#endif
  Config raw_; double page_[kPageRows], moving_[kPageRows], startScale_ = 0, nextPage_ = 0; bool pageThere_ = false; std::string size_; vr::IVRPaths *paths_ = nullptr; int pathTries_ = 0; // what SteamVR's settings page shows
  bool put(const std::string &path, const void *v, uint32_t n, uint32_t tag) {
    vr::PathWrite_t w{}; w.pvBuffer = (void *)v; w.unBufferSize = n; w.unTag = tag; w.pszPath = path.c_str(); w.bPostEvents = true;
    return paths_->StringToHandle(&w.ulPath, path.c_str()) == 0 && paths_->WritePathBatch(vr::IVRPaths::Root, &w, 1) == 0 && w.eError == 0;
  }
  void pagePaths() { // limits and snap points of the sliders, and the text about Auto. Not in Init: SteamVR refuses them that early
    if (pathTries_ < 0 || pathTries_ > 40) return; if (!paths_) paths_ = (vr::IVRPaths *)g_ctx->GetGenericInterface(vr::IVRPaths::Version); bool ok = paths_ != nullptr;
    if (ok) for (auto &r : kPage) if (!r.sw) {
      const std::string p = std::string("/driver_n3ldp/") + r.key; const int32_t lo = r.lo, hi = r.hi; const float snap = (float)pageShown(r, usual(r));
      ok &= put(p + "/min", &lo, 4, 2) && put(p + "/max", &hi, 4, 2) && put(p + "/snap", &snap, 4, 1);
    }
    static const char tip[] = "Under General, set Custom and 100 %, not Auto"; ok = ok && put("/driver_n3ldp/resolutionTip", tip, sizeof tip, 5);
    if (ok) { pathTries_ = -1; size_.clear(); } else if (++pathTries_ == 40) logf("SteamVR did not take the limits of the sliders on the settings page");
  }
  void showSize(double scale) { // the resolution the slider stands for, also while it is being moved
    if (pathTries_ >= 0) return; scale = std::clamp(scale, 0.5, 4.0); char b[96]; snprintf(b, sizeof b, "%u \xC3\x97 %u%s", eyePixels(1832, scale), eyePixels(1920, scale), pageSame(scale, startScale_) ? "" : " after restart");
    if (size_ != b) { size_ = b; put("/driver_n3ldp/resolution", b, (uint32_t)size_.size() + 1, 5); }
  }
  static bool timing(const PageRow &r) { return !strcmp(r.ini, "vsyncToPhotonsMs"); }
  double usual(const PageRow &r) { return timing(r) ? timingFor(g_hz ? (double)g_hz : raw_.num("displayFrequency", 90)) : r.def; }
  double value(const PageRow &r) { const double d = usual(r), v = raw_.num(r.ini, d); return timing(r) && v <= 0 ? d : v; }
  bool pageRead(const PageRow &r, double &v) {
    int32_t e = 0; if (r.sw) v = g_settings->GetBool("driver_n3ldp", r.key, &e); else v = g_settings->GetFloat("driver_n3ldp", r.key, &e);
    if (e && !r.sw) { e = 0; v = g_settings->GetInt32("driver_n3ldp", r.key, &e); } return !e;
  }
  void pageWrite(const PageRow &r, double v) { int32_t e = 0; if (r.sw) g_settings->SetBool("driver_n3ldp", r.key, v != 0, &e); else g_settings->SetFloat("driver_n3ldp", r.key, (float)v, &e); }
  void syncPage() { // a choice made on the page goes into n3ldp.ini once the slider rests, everything else goes from there to the page
    if (!g_settings || raw_.kv.empty() || g_maskChanged) return; // the size of the hidden area is just being changed in VR
    bool changed = false;
    for (int i = 0; i < kPageRows; i++) {
      const PageRow &r = kPage[i]; double ini = pageShown(r, value(r)), now = 0; const bool ok = pageRead(r, now), scale = !strcmp(r.ini, "renderScale");
      if (pageThere_ && ok && !pageSame(now, page_[i])) {
        if (scale) showSize(pageIni(r, now));
        if (!pageSame(now, moving_[i])) { moving_[i] = now; continue; } // still being moved
        if (const bool fits = timing(r) && (pageSame(now, kTimingReset) || pageSame(now, usual(r))); !pageSame(now, ini)) { save(r.ini, fits ? 0 : pageIni(r, now), "%.6g"); changed = true; ini = pageShown(r, value(r)); }
      }
      if (!ok || !pageSame(ini, now)) pageWrite(r, ini);
      page_[i] = moving_[i] = ini; if (scale) showSize(ini);
    }
    pageThere_ = true; if (changed) { iniRead_ = false; loadIni(); }
  }
  void applyFringes() { // red and blue of the lens correction, also while a slider on SteamVR's page is still moving
    float want[2] = {0, 0}; for (const PageRow &r : kPage) if (const int c = !strcmp(r.ini, "fringeRed") ? 0 : !strcmp(r.ini, "fringeBlue") ? 1 : -1; c >= 0) {
      double v = raw_.num(r.ini, r.def), p; if (g_settings && pageThere_ && pageRead(r, p) && !pageSame(p, page_[&r - kPage])) v = pageIni(r, p); want[c] = (float)std::clamp(v, (double)r.lo, (double)r.hi); }
    auto &o = s_->hmd.optics; std::lock_guard l(s_->hmd.lock); if (o.fringe[0] == want[0] && o.fringe[1] == want[1]) return; o.fringe[0] = want[0]; o.fringe[1] = want[1]; s_->fringeDirty = true;
  }
  void save(const std::string &key, double value, const char *format = "%.1f") { // rewrites the one line, keeps the rest of the file
    std::string t; { std::ifstream f(ini_, std::ios::binary); std::stringstream b; b << f.rdbuf(); t = b.str(); } if (t.empty()) return;
    char n[32]; snprintf(n, sizeof n, format, value); raw_.kv[key] = n; const std::string v = key + " = " + n; size_t a = t.rfind("\n" + key + " "), e;
    if (a == std::string::npos) t += std::string("\n") + v + "\n"; else { a++; e = t.find_first_of("\r\n", a); t.replace(a, (e == std::string::npos ? t.size() : e) - a, v); }
    { std::ofstream f(ini_, std::ios::binary | std::ios::trunc); f << t; }
    std::error_code x; iniTime_ = std::filesystem::last_write_time(ini_, x); // not an edit: reloading it would undo pushes made since
    logf("saved %s", v.c_str());
  }
#ifdef _WIN32
  double ringSeen_ = -1, nextRing_ = 0; HANDLE ring_ = nullptr;
  void sliderRing(double now) { // games read the size only when they start and the void never does, so while the slider in SteamVR's settings moves a green ring shows it. n3ldp_hidden.exe draws it and ends 3 s later
    static const PageRow &r = *std::find_if(kPage, kPage + kPageRows, [](const PageRow &x) { return !strcmp(x.key, "hiddenArea"); }); double v; if (!g_settings || !pageThere_ || !pageRead(r, v)) return;
    const bool first = ringSeen_ < 0; if (pageSame(v, ringSeen_)) return; ringSeen_ = v; if (first || now - g_maskTool < 1) return; // the window has its own ring
    g_ring = pageIni(r, v) / 100; g_ringEnd = now + 3; if (ring_ && WaitForSingleObject(ring_, 0) == WAIT_TIMEOUT) return; if (ring_) CloseHandle(ring_), ring_ = nullptr; if (g_ring <= 0) return;
    ring_ = runTool(L"--ring");
  }
  PictureShare share_; PictureValues shared_; bool sharedOnce_ = false; double nextPicture_ = 0;
  void sharePicture() { // also while a slider is still moving
    if (!share_.open(true)) return; Config c; for (const char *k : {"pictureControls", "sharpness", "brightness", "contrast", "saturation", "vibrance"}) if (auto i = raw_.kv.find(k); i != raw_.kv.end()) c.kv[k] = i->second;
    if (g_settings && pageThere_) for (int i = 0; i < kPageRows; i++) if (const PageRow &r = kPage[i]; c.kv.count(r.ini)) { double v; if (pageRead(r, v) && !pageSame(v, page_[i])) c.kv[r.ini] = std::to_string(pageIni(r, v)); }
    const PictureValues p = PictureValues::from(c); if (sharedOnce_ && !memcmp(&p, &shared_, sizeof p)) return; sharedOnce_ = true; share_.write(shared_ = p);
  }
#endif
  // SteamVR's "Field of View" slider for a game does nothing until its "Default / Letterbox / Advanced" choice was made once: SteamVR 2.19 ignores the size
  // while "fovScaleFormat" is missing and its own page never writes the default. So write the default the page shows. Needs a look at the file: drivers cannot ask which games there are.
  std::filesystem::path games_; std::filesystem::file_time_type gamesTime_{}; bool gamesTried_ = false;
  void repairGames() {
    if (!g_settings) return; std::error_code e;
    if (!gamesTried_) { gamesTried_ = true; if (auto d = configDir(); !d.empty()) games_ = d / "steamvr.vrsettings"; else logf("its field of view slider may need Letterbox chosen once"); }
    if (games_.empty()) return; const auto at = std::filesystem::last_write_time(games_, e); if (e || at == gamesTime_) return;
    std::ifstream f(games_, std::ios::binary); std::stringstream b; b << f.rdbuf(); const std::string t = b.str(); if (t.empty()) return; gamesTime_ = at; // empty: just being written
    for (const std::string &app : fovWithoutFormat(t)) { int32_t x = 0; g_settings->SetInt32(app.c_str(), "fovScaleFormat", 0, &x); logf("field of view slider of %s switched on (%d)", app.c_str(), x); }
#ifdef _WIN32
    // "Use Legacy Reprojection Mode" stops SteamVR 2.19.7: a game hangs, and every later one, until SteamVR is started again. Not ours: a headset that does nothing
    // but send where it is hangs the same way (steamvr_test.py . extras legacy night noguard). Off again at once: on the real headset it hangs all the same (0.3 s is enough), but the switch is not left on for the next start. On Linux it is an advised setting, so it stays there.
    if (!raw_.num("allowLegacyReprojection", 0)) for (const std::string &app : legacyReprojection(t)) { int32_t x = 0; g_settings->SetBool(app.c_str(), "disableAsync", false, &x); logf("legacy reprojection of %s switched off, SteamVR hangs with it (%d)", app.c_str(), x); }
#endif
  }
  int pads_ = 1;
  void applyPads() { // PICO's controllers off: SteamVR should take other ones, which it only does next to our headset if several drivers may run
    if (const int on = cfg().pads; on != pads_) {
      pads_ = on; logf(on ? "the PICO controllers are used" : "the PICO controllers are switched off in the settings"); int32_t e = 0;
      if (!on && g_settings && !g_settings->GetBool("steamvr", "activateMultipleDrivers", &e)) { g_settings->SetBool("steamvr", "activateMultipleDrivers", true, &e); logf("told SteamVR to load the drivers of other controllers too, from its next start"); }
    }
  }
  int boundaryNo_ = 0;
  static std::filesystem::path configDir() { // where steamvr.vrsettings is; SteamVR names a folder of the driver's own in there
    char p[1024] = ""; vr::PropertyRead_t q{vr::Prop_UserConfigPath, p, sizeof p - 1, 0, 0, 0}; g_props->ReadPropertyBatch(g_ctx->GetDriverHandle(), &q, 1); std::error_code e;
    for (auto d = std::filesystem::path(std::u8string((const char8_t *)p)); !d.empty() && d != d.parent_path(); d = d.parent_path()) if (std::filesystem::exists(d / "steamvr.vrsettings", e)) return d;
    logf("SteamVR's settings folder was not found (%s, %d)", p, q.eError); return {};
  }
  // PICO's own boundary, drawn with its cameras on: its walls go into SteamVR when they are new. The floor is PICO's too, with floorHeightCm on top (blankPose). walls.txt has the ones SteamVR got last. Without a new one the room stays as it is, so other programs may change it.
  std::vector<std::pair<float, float>> walls_; bool wallsNew_ = false; double wallsAt_ = 0; int wallsTries_ = 0;
#ifdef _WIN32
  HANDLE wallsTool_ = nullptr;
#endif
  static bool sameWalls(const std::vector<std::pair<float, float>> &a, const std::vector<std::pair<float, float>> &b) {
    if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) if (std::fabs(a[i].first - b[i].first) > 0.01f || std::fabs(a[i].second - b[i].second) > 0.01f) return false; return true;
  }
  void newBoundary() {
    std::vector<std::pair<float, float>> p, old; { std::lock_guard l(s_->boundaryLock); p = s_->boundary; } logf("PICO's boundary arrived: %zu points", p.size());
    if (p.size() < 3) return; if (!cfg().boundary) { logf("not used, as set in n3ldp.ini"); return; } for (auto &q : p) if (!(std::fabs(q.first) < 50 && std::fabs(q.second) < 50)) { logf("not used, it is not a room"); return; }
    { std::ifstream f(home() / "walls.txt"); float x, z; while (f >> x >> z) old.push_back({x, z}); }
    walls_ = p; if (sameWalls(p, old) && savedRoom() == OwnRoom) { logf("SteamVR has these walls already"); return; }
    wallsNew_ = true; wallsTries_ = 0; wallsAt_ = 0;
  }
  void runWalls(double now) { // n3ldp_hidden.exe hands them to SteamVR as any room setup program does, so SteamVR saves them itself
#ifdef _WIN32
    if (wallsTool_) {
      DWORD r = 0; if (!GetExitCodeProcess(wallsTool_, &r) || r == STILL_ACTIVE) return; CloseHandle(wallsTool_); wallsTool_ = nullptr;
      if (r == 0) { logf("SteamVR has PICO's boundary now"); return; } logf("SteamVR did not take PICO's boundary (%lu)", r); if (wallsTries_ < 3) wallsNew_ = true, wallsAt_ = now + 5; else if (savedRoom() != OwnRoom) forSession();
      return;
    }
    if (!wallsNew_ || now < wallsAt_) return; if (deskTool_) { if (WaitForSingleObject(deskTool_, 0) == WAIT_TIMEOUT) return; CloseHandle(deskTool_); deskTool_ = nullptr; wallsAt_ = now + 0.5; return; } // two at once: SteamVR lets one of them hang
    wallsNew_ = false; wallsTries_++;
    { std::ofstream f(home() / "boundary.new", std::ios::binary); f.precision(4); f << std::fixed; for (auto &q : walls_) f << q.first << " " << q.second << "\n"; if (!f.flush()) logf("boundary.new could not be written"); }
    wallsTool_ = runTool(L"--walls"); if (!wallsTool_ && savedRoom() != OwnRoom) forSession();
#else
    if (wallsNew_ && savedRoom() != OwnRoom) forSession(); wallsNew_ = false;
#endif
  }
  void forSession() { float m = 9e9f; for (auto &q : walls_) m = std::min(m, std::max(std::fabs(q.first), std::fabs(q.second))); giveRoom(walls_, std::max(0.5f, 2 * m), true); logf("PICO's boundary is used until SteamVR closes"); }
  static constexpr const char *kFresh = "2026-01-01T00:00:00Z"; // the time in an entry of ours that SteamVR has not saved over yet
  enum { NoRoom, FreshRoom, OwnRoom };
  static std::string readAll(const std::filesystem::path &p) { std::ifstream f(p, std::ios::binary); std::stringstream t; t << f.rdbuf(); return t.str(); }
  std::filesystem::path roomFile() { auto d = configDir(); return d.empty() ? d : d / "chaperone_info.vrchap"; }
  int savedRoom() { // what SteamVR has saved for our universe
    const std::string t = readAll(roomFile()); size_t a = t.find("\"" + std::to_string(kUniverse) + "\""), k; if (a == std::string::npos) return NoRoom;
    return (k = t.rfind("\"time\"", a)) != std::string::npos && t.compare(std::min(t.size(), t.find('"', t.find(':', k)) + 1), strlen(kFresh), kFresh) == 0 ? FreshRoom : OwnRoom;
  }
  static std::string roomEntry(const std::vector<std::pair<float, float>> &p, double play) {
    std::ostringstream j; j.precision(4); j << std::fixed << "{\"collision_bounds\":["; 
#ifdef _WIN32
    const auto q = fewerWalls(p, 128);
#else
    const auto q = fewerWalls(p, 24); // SteamVR draws every wall's lines on their own, which a Steam Deck feels
#endif
    for (size_t i = 0; i < q.size(); i++) {
      auto &a = q[i], &b = q[(i + 1) % q.size()];
      j << (i ? "," : "") << "[[" << a.first << ",0," << a.second << "],[" << a.first << ",2.43," << a.second << "],[" << b.first << ",2.43," << b.second << "],[" << b.first << ",0," << b.second << "]]";
    }
    j << "],\"play_area\":[" << play << "," << play << "],\"seated\":{\"translation\":[0,0,0],\"yaw\":0},\"standing\":{\"translation\":[0," << kZero << ",0],\"yaw\":0},\"time\":\"" << kFresh << "\",\"universeID\":\"" << kUniverse << "\"}";
    return j.str();
  }
  void giveRoom(const std::vector<std::pair<float, float>> &p, double play, bool active) { // for this session only
    std::error_code x; std::string f = (std::filesystem::temp_directory_path(x) / "n3ldp_boundary").string() + (++boundaryNo_ & 1 ? "1" : "2") + ".vrchap"; std::ofstream(f, std::ios::binary) << "{\"jsonid\":\"chaperone_info\",\"version\":5,\"universes\":[" << roomEntry(p, play) << "]}";
    s_->hmd.boundaryFile = f; if (active) setS(s_->hmd.c, vr::Prop_DriverProvidedChaperonePath, f); // a new name makes SteamVR read it again
  }
  void firstRoom() { // SteamVR would start its room setup without one, and it saves a floor or play area set in VR only for a room in its own file. So ours is added there once, the others stay as they are
    if (savedRoom() != NoRoom) return; const std::vector<std::pair<float, float>> walls{{-15.f, -15.f}, {-15.f, 15.f}, {15.f, 15.f}, {15.f, -15.f}}; // the floor PICO knows, walls out of sight
    const auto f = roomFile(); std::error_code e; std::string t = readAll(f), n = roomEntry(walls, 1); bool ok = !f.empty();
    if (!ok) {} else if (t.empty()) ok = !std::filesystem::exists(f, e) || !std::filesystem::file_size(f, e), t = "{\"jsonid\":\"chaperone_info\",\"universes\":[" + n + "],\"version\":5}";
    else {
      size_t a = t.find("\"universes\""), b = a == std::string::npos ? a : t.find('[', a), d = b == std::string::npos ? b : t.find_first_not_of(" \t\r\n", b + 1); ok = d != std::string::npos;
      if (ok) t.insert(b + 1, n + (t[d] == ']' ? "" : ",")), std::filesystem::copy_file(f, std::filesystem::path(f) += ".before-n3ldp", std::filesystem::copy_options::skip_existing, e), ok = !e;
    }
    if (ok) { auto tmp = std::filesystem::path(f) += ".n3ldp"; { std::ofstream o(tmp, std::ios::binary); o << t; ok = !!o.flush(); } if (ok) std::filesystem::rename(tmp, f, e), ok = !e; }
    logf(ok ? "added a room for this headset to SteamVR" : "SteamVR's room file could not be changed, a floor set in VR lasts until it closes"); if (!ok) giveRoom(walls, 1, false);
  }
public:
  int32_t Init(vr::IVRDriverContext *ctx) override {
    g_ctx = ctx;
    g_log = (vr::IVRDriverLog *)ctx->GetGenericInterface(vr::IVRDriverLog::Version); g_host = (vr::IVRServerDriverHost *)ctx->GetGenericInterface(vr::IVRServerDriverHost::Version);
    g_props = (vr::IVRProperties *)ctx->GetGenericInterface(vr::IVRProperties::Version); g_input = (vr::IVRDriverInput *)ctx->GetGenericInterface(vr::IVRDriverInput::Version); g_input4 = (vr::IVRDriverInput4 *)ctx->GetGenericInterface(vr::IVRDriverInput4::Version);
    g_settings = (vr::IVRSettings *)ctx->GetGenericInterface(vr::IVRSettings::Version);
    if (!g_host || !g_props || !g_input) return vr::VRInitError_Init_InterfaceNotFound;
    ini_ = home() / "n3ldp.ini"; loadIni(); g_hz = cfg().window ? 0 : displayRate(); iniRead_ = false; loadIni(); Settings s = cfg(); g_startLatency = s.vsyncToPhotons; startScale_ = s.renderScale; syncPage(); applyPads();
    if (!s.udpPort && HidTransport::paths().empty()) { logf("no Neo 3 Link on USB"); return vr::VRInitError_Init_HmdNotFound; }
    s_.reset(new Session); deskAsked_ = false;
    { std::ifstream f(home() / "distortion.ini", std::ios::binary); std::stringstream t; t << f.rdbuf(); Config c; c.parse(t.str()); s_->hmd.optics.lens = lensFrom(c); logf("version 1.0, lens profile: %s", c.kv.empty() ? "built in" : "distortion.ini"); }
    s_->start();
    for (int i = 0; i < 200 && !(s_->gotAxis && s_->gotIpd); i++) Sleep(10); // have lens calibration before SteamVR asks for them
    s_->opticsDirty = false; applyFringes(); s_->fringeDirty = false; firstRoom();
    if (!g_host->TrackedDeviceAdded("PICO-N3L-DP", vr::TrackedDeviceClass_HMD, &s_->hmd)) { logf("SteamVR refused the headset"); s_.reset(); return vr::VRInitError_Init_HmdNotFound; }
#ifdef _WIN32
    if (s.picture && !g_host->TrackedDeviceAdded("PICO-N3L-PICTURE", vr::TrackedDeviceClass_DisplayRedirect, &g_pictureDevice)) logf("SteamVR refused the picture adjustments");
#endif
    return 0;
  }
  void Cleanup() override { if (s_) s_->stop(); s_.reset(); }
  const char *const *GetInterfaceVersions() override {
    static const char *const v[] = {"ITrackedDeviceServerDriver_005", "IServerTrackedDeviceProvider_004", "IVRDisplayComponent_002", "IVRDriverInput_003", "IVRServerDriverHost_006", "IVRProperties_001", nullptr}; return v;
  }
  void RunFrame() override {
    if (!s_) return;
    vr::VREvent_t e;
    while (g_host->PollNextEvent(&e, sizeof e)) {
      if (e.eventType == vr::VREvent_Input_HapticVibration) { for (int h = 0; h < 2; h++) if (s_->ctrl[h].c && e.data.haptic.containerHandle == s_->ctrl[h].c) s_->vibrate(h, e.data.haptic); }
      else if (e.eventType == vr::VREvent_SceneApplicationChanged) { // process 0: back in the void. SteamVR Home counts as a game, as in PICO's app_check.exe
        bool on = e.data.process.pid != 0; if (s_->game.exchange(on) != on) logf("%s", on ? "a game is running, controllers in the game grip" : "no game, controllers in the grip for the void");
      }
    }
    uint32_t hid = s_->hmd.id; if (hid == ~0u) return;
    if (s_->opticsDirty.exchange(false)) { s_->hmd.applyIpd(); g_host->VendorSpecificEvent(hid, vr::VREvent_LensDistortionChanged, "", 0); logf("optics updated, ipd %.1f mm", s_->hmd.optics.ipd * 1000); }
    if (s_->fringeDirty.exchange(false)) g_host->VendorSpecificEvent(hid, vr::VREvent_LensDistortionChanged, "", 0); // SteamVR asks for the lens mesh again, a few ms of work
    if (cfg().eyeDepth != s_->hmd.depthShown) { s_->hmd.applyIpd(); logf("eyes %.0f mm behind the tracked point", s_->hmd.depthShown * 1000); }
    if (s_->boundaryDirty.exchange(false)) newBoundary(); runWalls(nowSeconds());
    for (int h = 0; h < 2; h++) {
      if (s_->seen[h] && !added_[h]) { added_[h] = true; g_host->TrackedDeviceAdded(s_->ctrl[h].serial(), vr::TrackedDeviceClass_Controller, &s_->ctrl[h]); }
      if (s_->bareSeen[h] && !addedBare_[h]) { addedBare_[h] = true; if (!g_host->TrackedDeviceAdded(s_->bare[h].serial(), vr::TrackedDeviceClass_Controller, &s_->bare[h])) logf("SteamVR refused the hand"); }
      int b = s_->battery[h]; if (s_->ctrl[h].c && b >= 0 && b != battery_[h]) { battery_[h] = b; setF(s_->ctrl[h].c, vr::Prop_DeviceBatteryPercentage, b / 100.f); }
    }
    if (s_->bodySeen) for (int i = 0; i < kPartCount; i++) if (!addedBody_[i] && cfg().part[i]) {
      addedBody_[i] = true; const std::string serial = s_->body[i]->serial(), key = "/devices/n3ldp/" + serial; char r[64] = ""; int32_t e = 0;
      if (g_settings) { g_settings->GetString("trackers", key.c_str(), r, sizeof r, &e); if (!r[0]) g_settings->SetString("trackers", key.c_str(), (std::string("TrackerRole_") + kParts[i].role).c_str(), &e); } // "Manage trackers" in SteamVR; a role chosen there is kept
      if (!g_host->TrackedDeviceAdded(serial.c_str(), vr::TrackedDeviceClass_GenericTracker, s_->body[i].get())) logf("SteamVR refused the tracker %s", kParts[i].name);
    }
    for (int i = 0, n = s_->objects; i < n; i++) {
      auto &o = s_->object[i]; if (!addedObject_[i]) { addedObject_[i] = true; if (!g_host->TrackedDeviceAdded(o.t->serial().c_str(), vr::TrackedDeviceClass_GenericTracker, o.t.get())) logf("SteamVR refused the tracker %s", o.t->name.c_str()); }
      if (int b = o.battery; o.t->props && b != objectBattery_[i]) { objectBattery_[i] = b; setF(o.t->props, vr::Prop_DeviceBatteryPercentage, b / 100.f); }
    }
    double now = nowSeconds();
    if (now > nextCheck_) { nextCheck_ = now + 1; if (s_->saveLatency.exchange(false)) save("vsyncToPhotonsMs", cfg().vsyncToPhotons * 1000); s_->hmd.applySound(now); }
    if (now > nextPage_) { nextPage_ = now + 0.25; repairGames(); if (loadIni()) logf("settings reloaded, panel latency %.1f ms", cfg().vsyncToPhotons * 1000); pagePaths(); syncPage(); applyFringes(); applyPads(); showDesktop(); }
#ifdef _WIN32
    if (now > nextRing_) nextRing_ = now + 0.02, sliderRing(now);
    if (now > nextPicture_ && cfg().picture) nextPicture_ = now + 0.02, sharePicture();
#endif
    double m = cfg().mask; if (m != mask_) mask_ = m, maskAt_ = now; // SteamVR gets the mesh once the size has rested for a moment
    if (now - maskAt_ > 0.4) { s_->hmd.applyMask(m); if (g_maskChanged.exchange(false)) save("hiddenAreaSize", m * 100); }
  }
  bool ShouldBlockStandbyMode() override { return false; }
  void EnterStandby() override {}
  void LeaveStandby() override {}
} g_provider;
} // namespace

N3L_EXPORT void *HmdDriverFactory(const char *name, int *err) {
  if (!strcmp(name, vr::IServerTrackedDeviceProvider::Version)) return static_cast<vr::IServerTrackedDeviceProvider *>(&g_provider);
#ifdef _WIN32
  if (!strcmp(name, vr::IVRCompositorPluginProvider::Version)) return static_cast<vr::IVRCompositorPluginProvider *>(&g_picturePlugin);
#endif
  if (err) *err = vr::VRInitError_Init_InterfaceNotFound;
  return nullptr;
}
