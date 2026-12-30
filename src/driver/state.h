// What all parts of the driver share: SteamVR's interfaces, the log, the settings in use, properties and poses.
#pragma once
#include "link.h"
#include "wifi.h"
#include "core.h"
#include "rate.h"
#include "openvr_min.h"
#include "thumb_poses.h"
#include "hands.h"
#include "page.h"
#include "view.h"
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
vr::IVRDriverContext *g_ctx;
vr::IVRServerDriverHost *g_host;
vr::IVRProperties *g_props;
vr::IVRDriverInput *g_input;
vr::IVRDriverInput4 *g_input4;
vr::IVRDriverLog *g_log;
vr::IVRSettings *g_settings;

void logf(const char *f, ...) {
  char b[512];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b - 1, f, a);
  va_end(a); // SteamVR puts the driver name in front
  size_t n = strlen(b);
  b[n] = '\n';
  b[n + 1] = 0;
  if (g_log) g_log->Log(b);
}

// the folder with n3ldp.ini
std::filesystem::path home() {
  static const char here = 0;
  return moduleDir(&here) / ".." / "..";
}

// What a gesture of the bare hands does, by its name in n3ldp.ini.
int gesture(const Config &c, const char *key, const char *def, std::initializer_list<const char *> names) {
  const std::string v = c.str(key, def);
  int n = 0;
  for (const char *k : names) {
    if (v == k) return n;
    n++;
  }
  return 0;
}

// Body parts shown to SteamVR as trackers. The setting switches each on or off; role is what SteamVR calls it.
struct Part {
  const char *name, *role, *type, *setting;
  int joint;
  bool on;
};

const Part kParts[] = {{"HIPS", "Waist", "waist", "bodyHips", N3W_J_HIPS, true},
                       {"FOOT-L", "LeftFoot", "left_foot", "bodyFeet", N3W_J_ANKLE_L, true},
                       {"FOOT-R", "RightFoot", "right_foot", "bodyFeet", N3W_J_ANKLE_R, true},
                       {"KNEE-L", "LeftKnee", "left_knee", "bodyKnees", N3W_J_KNEE_L, true},
                       {"KNEE-R", "RightKnee", "right_knee", "bodyKnees", N3W_J_KNEE_R, true},
                       {"CHEST", "Chest", "chest", "bodyChest", N3W_J_CHEST, false},
                       {"ELBOW-L", "LeftElbow", "left_elbow", "bodyElbows", N3W_J_ELBOW_L, false},
                       {"ELBOW-R", "RightElbow", "right_elbow", "bodyElbows", N3W_J_ELBOW_R, false}};
constexpr int kPartCount = sizeof kParts / sizeof kParts[0];
std::atomic<double> g_hz{0}; // what the headset's display announces, 0 unknown

struct Settings {
  bool wifi, part[kPartCount];
  char address[48];
  bool tune, predictor, gentle, ctrlPredictor, calmRecordings;
  double fov, ctrlExtra, ctrlCalm, ctrlSense, minStrength, predictAhead, vsyncToPhotons, poseLatency, headPrediction,
      ctrlPrediction, stickDeadzone, ipd, renderScale, frequency, minHaptic, maxHaptic, hapticGap, hapticGain, mask,
      eyeDepth /* how far the eyes are behind the point the head's position is for */;
  V3 sensor, ctrlRot[2], ctrlOff[2];
  bool gameGrip, buzzFix, sound, pads, picture, hands, handPads, desktop;
  int palm[2][2] /* hand, finger: HandReader::act */, point[3] /* index, middle, fist: 1 click, 2 right click */;
  std::string soundUsb;
  double stuckRest;
  std::string usbCamera; // part of its name, empty: none
  CameraLook cameraLook;
  int udpPort, testW, testH, winW, winH, testCamera;
  bool window, boundary, light;

  static Settings from(const Config &c) {
    Settings s;
    s.predictor = c.num("headPredictor", 1) != 0;
    s.gentle = c.num("headGentle", 1) != 0;
    s.ctrlPredictor = c.num("controllerPredictor", 1) != 0;
    s.ctrlExtra = std::clamp(c.num("controllerExtraMs", 0), 0.0, 40.0) / 1000;
    s.ctrlSense = std::clamp(c.num("controllerSensitivity", 1), 0.25, 4.0);
    s.picture = c.num("pictureControls", 1) != 0;
    s.hands = c.num("handTracking", 0) != 0;
    s.handPads = c.num("handsAsControllers", 0) != 0;
    s.desktop = c.num("desktopAtStart", 0) != 0;
    for (int h = 0; h < 2; h++)
      for (int f = 0; f < 2; f++)
        s.palm[h][f] = gesture(c,
                               f   ? h ? "gestureRightPalmMiddle" : "gestureLeftPalmMiddle"
                               : h ? "gestureRightPalm"
                                   : "gestureLeftPalm",
                               h && !f ? "menu" : "none", {"none", "menu", "recenter", "screenshot", "mute"});
    const char *point[] = {"gesturePinch", "gesturePinchMiddle", "gestureFist"};
    for (int f = 0; f < 3; f++)
      s.point[f] = gesture(c, point[f], f ? "none" : "click", {"none", "click", "rightclick"});
    s.ctrlCalm = std::clamp(c.num("controllerSmoothMs", 60), 0.0, 300.0) / 1000;
    s.predictAhead = c.num("predictAheadMs", 0) / 1000;
    s.calmRecordings = c.num("calmRecordings", 0) != 0;
    s.tune = c.num("tuneWithControllers", 0) != 0;
    {
      const double ms = c.num("vsyncToPhotonsMs", 0);
      s.vsyncToPhotons = (ms > 0 ? ms : timingFor(g_hz ? (double)g_hz : c.num("displayFrequency", 90))) / 1000;
    }
    s.poseLatency = c.num("poseLatencyMs", 0.5) / 1000;
    s.headPrediction = c.num("headPrediction", 1);
    s.ctrlPrediction = c.num("controllerPrediction", 1);
    s.stickDeadzone = c.num("stickDeadzone", 0.04);
    s.ipd = c.num("ipdMm", 0) / 1000;
    s.eyeDepth = std::clamp(c.num("eyeDepthMm", 38), -30.0, 100.0) / 1000;
    s.renderScale = std::clamp(c.num("renderScale", 1.5), 0.5, 4.0);
    s.frequency = c.num("displayFrequency", 90);
    s.fov = std::clamp(c.num("fovDegrees", 94), 60.0, 120.0);
    s.minHaptic = c.num("minHapticMs", 100) / 1000;
    s.maxHaptic = c.num("hapticMaxMs", 40) / 1000;
    s.maxHaptic = s.maxHaptic > 0 ? std::max(s.maxHaptic, 0.01) : 0;
    s.hapticGap = std::clamp(c.num("hapticGapMs", 30), 0.0, 100.0) / 1000;
    s.minStrength = c.num("minHapticStrength", 0.3);
    s.hapticGain = c.num("hapticStrength", 1);
    // Left hand; mirrored for the right. PICO's driver has one grip for the empty void and another while a game runs.
    s.ctrlRot[0] = {c.num("controllerPitch", 23), c.num("controllerYaw", 6), c.num("controllerRoll", -5)};
    s.ctrlRot[1] = {c.num("gamePitch", 24), c.num("gameYaw", 1), c.num("gameRoll", 4)};
    s.sensor = {c.num("sensorX", -0.057), c.num("sensorY", -0.014), c.num("sensorZ", -0.057)};
    s.winW = (int)c.num("testWindowWidth", 0);
    s.winH = (int)c.num("testWindowHeight", 0);
    s.ctrlOff[0] = {c.num("controllerX", -0.0035), c.num("controllerY", -0.0135), c.num("controllerZ", -0.055)};
    s.ctrlOff[1] = {c.num("gameX", 0.002), c.num("gameY", -0.02), c.num("gameZ", -0.085)};
    s.stuckRest = c.num("stuckThumbrestMs", 500) / 1000;
    s.gameGrip = c.num("gameGrip", 0) != 0;
    s.buzzFix = c.num("vibrationRepair", 1) != 0;
    s.udpPort = (int)c.num("testUdpPort", 0);
    s.window = c.num("testWindow", 0) != 0;
    s.testW = (int)c.num("testRenderWidth", 0);
    s.testH = (int)c.num("testRenderHeight", 0);
    s.testCamera = (int)c.num("testCamera", 0);
    s.usbCamera = c.str("usbCamera", "");
    s.cameraLook.angle = c.num("usbCameraAngle", 70);
    const int turn = (int)c.num("usbCameraTurn", 0);
    s.cameraLook.turn = turn == 90 || turn == 180 || turn == 270 ? turn : 0;
    s.cameraLook.mirror = c.num("usbCameraMirror", 0) != 0;
    s.cameraLook.fill = c.num("usbCameraFill", 0) != 0;
    s.boundary = c.num("useHeadsetBoundary", 1) != 0;
    s.light = c.num("lightSteamVR", 0) != 0;
    s.wifi = c.num("headsetApp", 1) != 0;
    snprintf(s.address, sizeof s.address, "%s", c.str("headsetAddress", "").c_str());
    for (int i = 0; i < kPartCount; i++) s.part[i] = c.num(kParts[i].setting, kParts[i].on) != 0;
    s.pads = c.num("picoControllers", 1) != 0;
    s.sound = c.num("headsetSound", 1) != 0;
    s.soundUsb = c.str("testSoundUsb", "VID_2D40&PID_0016");
    s.mask = c.num("hiddenAreaSize", 115) / 100;
    s.mask = s.mask <= 0 || s.mask >= kMaskOff ? 0 : std::max(s.mask, kMaskMin);
    return s;
  }
};

// panel latency SteamVR was told at start. It reads it once, so later changes are made by shifting the time of the
// poses
double g_startLatency = 0.011;
// size the slider in SteamVR's settings stands at, and until when the green ring shows it in the headset
std::atomic<double> g_ring{0}, g_ringEnd{-9};
// when the "adjust hidden area" window last asked; its value is not in the settings file yet
std::atomic<double> g_maskTool{-9};
std::atomic<bool> g_maskChanged{false};
std::mutex g_cfgLock;
Settings g_cfg; // copied out under the lock by every user

Settings cfg() {
  std::lock_guard l(g_cfgLock);
  return g_cfg;
}

template <class T> int32_t setProp(uint64_t c, vr::Prop p, T v, uint32_t tag) {
  vr::PropertyWrite_t w{};
  w.prop = p;
  w.pvBuffer = &v;
  w.unBufferSize = sizeof v;
  w.unTag = tag;
  return g_props->WritePropertyBatch(c, &w, 1);
}

void setF(uint64_t c, vr::Prop p, float v) { setProp(c, p, v, 1); }

void setI(uint64_t c, vr::Prop p, int32_t v) { setProp(c, p, v, 2); }

void setU(uint64_t c, vr::Prop p, uint64_t v) { setProp(c, p, v, 3); }

void setB(uint64_t c, vr::Prop p, bool v) { setProp(c, p, v, 4); }

void setS(uint64_t c, vr::Prop p, const std::string &v) {
  vr::PropertyWrite_t w{};
  w.prop = p;
  w.pvBuffer = (void *)v.c_str();
  w.unBufferSize = (uint32_t)v.size() + 1;
  w.unTag = 5;
  g_props->WritePropertyBatch(c, &w, 1);
}

// at either end the stick no longer changes anything: nothing to save
void setMask(double v) {
  std::lock_guard l(g_cfgLock);
  v = v <= 0 || v >= kMaskOff ? 0 : std::max(v, kMaskMin);
  if (v != g_cfg.mask) g_cfg.mask = v, g_maskChanged = true;
}

// PICO's zero point is on the floor, other headsets have theirs at the head, and SteamVR's own room programs start 1.6
// m below it. So it is moved up. The user's floor height is added here, for every device alike: it moves at once and
// SteamVR's room file is not touched.
std::atomic<double> g_floor{0};
constexpr double kZero = 1.6;
constexpr uint64_t kUniverse = 0x4E334C; // "N3L"

vr::DriverPose_t blankPose(bool connected) {
  vr::DriverPose_t p{};
  p.qWorldFromDriverRotation.w = p.qDriverFromHeadRotation.w = p.qRotation.w = 1;
  p.vecWorldFromDriverTranslation[1] = -kZero - g_floor.load(std::memory_order_relaxed);
  p.result = connected ? vr::TrackingResult_Running_OutOfRange : vr::TrackingResult_Running_OK;
  p.deviceIsConnected = connected;
  return p;
}

// scale: how much of the reported velocity SteamVR may use to predict ahead
vr::DriverPose_t makePose(const Pose &s, double offset, double scale, double maxV, double maxW) {
  vr::DriverPose_t p = blankPose(true);
  p.result = vr::TrackingResult_Running_OK;
  p.poseIsValid = true;
  p.poseTimeOffset = std::clamp(offset, -0.1, 0.0) - (cfg().vsyncToPhotons - g_startLatency);
  p.qRotation = {s.q.w, s.q.x, s.q.y, s.q.z};
  p.vecPosition[0] = s.p.x;
  p.vecPosition[1] = s.p.y;
  p.vecPosition[2] = s.p.z;
  V3 v = len(s.v) < maxV ? s.v * scale : V3{}, w = len(s.w) < maxW ? s.w * scale : V3{};
  p.vecVelocity[0] = v.x;
  p.vecVelocity[1] = v.y;
  p.vecVelocity[2] = v.z;
  p.vecAngularVelocity[0] = w.x;
  p.vecAngularVelocity[1] = w.y;
  p.vecAngularVelocity[2] = w.z;
  return p;
}
} // namespace
