// The headset as SteamVR sees it: display, lenses, hidden area, settings and position.
#pragma once
#include "state.h"
#include "sound.h"
#include "camera.h"

namespace {
struct Hmd : vr::ITrackedDeviceServerDriver, vr::IVRDisplayComponent {
  std::atomic<uint32_t> id{~0u};
  uint64_t c = 0;
  Settings s = cfg();
  std::mutex lock;
  Optics optics;
  Camera camera;
  float groups[12] = {};
  bool haveGroups = false;
  vr::DriverPose_t last = blankPose(true);
  std::string boundaryFile;

  std::string sound[2];
  bool soundOn = false;
  double soundAt = 0;

  // SteamVR switches to these while it runs, unless other devices are chosen in its own audio settings
  void applySound(double now) {
#ifdef _WIN32
    Settings x = cfg();
    if (x.sound == soundOn && (!x.sound || now < soundAt || (!sound[0].empty() && !sound[1].empty()))) return;
    bool turned = x.sound != soundOn;
    soundOn = x.sound;
    soundAt = now + 3; // Windows can take a while to set the device up
    for (int m = 0; m < 2; m++) {
      std::string d = x.sound ? soundDevice(m, std::wstring(x.soundUsb.begin(), x.soundUsb.end())) : "";
      if (d == sound[m]) continue;
      sound[m] = d;
      setS(c, m ? vr::Prop_AudioRecording : vr::Prop_AudioPlayback, d);
      if (!d.empty()) logf("the headset's own %s found, offered to SteamVR", m ? "microphone" : "speakers");
    }
    if (turned && !x.sound) logf("sound stays on the PC's own devices");
#endif
  }

  void selectAxis() { // PICO calibrates the lens axis for three IPD ranges
    if (haveGroups) memcpy(optics.axis, groups + (optics.ipd <= 0.060f ? 0 : optics.ipd <= 0.065f ? 4 : 8), 16);
  }

  int32_t Activate(uint32_t i) override {
    c = g_props->TrackedDeviceToPropertyContainer(i);
    setS(c, vr::Prop_TrackingSystemName, "pico");
    setS(c, vr::Prop_ManufacturerName, "Pico");
    setS(c, vr::Prop_ModelNumber, "Pico Neo 3 Link");
    setS(c, vr::Prop_SerialNumber, "PICO-N3L-DP");
    setS(c, vr::Prop_HardwareRevision, "V1.0");
    setS(c, vr::Prop_DriverVersion, "n3ldp 1.0");
    setS(c, vr::Prop_ControllerType, "pico_hmd");
    setS(c, vr::Prop_InputProfilePath, "{n3ldp}/input/n3ldp_hmd_profile.json");
    setB(c, vr::Prop_WillDriftInYaw, false);
    setB(c, vr::Prop_ContainsProximitySensor, true);
    camera.describe(c, s.testCamera, s.usbCamera, s.cameraLook);
    setB(c, vr::Prop_IsOnDesktop, s.window);
    setF(c, vr::Prop_UserHeadToEyeDepthMeters, 0);
    {
      double real = s.window ? 0 : displayRate();
      setF(c, vr::Prop_DisplayFrequency, (float)(real ? real : s.frequency));
      logf(real ? "the headset's display runs at %.2f Hz"
                : "refresh rate of the headset's display unknown, using %.0f Hz from the settings",
           real ? real : s.frequency);
    }
    setF(c, vr::Prop_SecondsFromVsyncToPhotons, (float)s.vsyncToPhotons);
    setB(c, vr::Prop_DisplayAllowNightMode, true);
    setB(c, vr::Prop_SupportsPrismCorrection, true);
    // SteamVR's own menus only show these two if the driver says so; it dims by itself, the prisms are ours
    readPrism();
    if (!boundaryFile.empty())
      setS(c, vr::Prop_DriverProvidedChaperonePath, boundaryFile); // SteamVR reads it when the universe is set
    // Not told: Prop_SupportsInHMDRoomSetup. Its Playspace Setup is drawn blind, and its floor setting cannot be had
    // without it. See floorHeightCm and newBoundary
    // not the 12 of PICO's driver: its rooms have the zero point on the floor
    setU(c, vr::Prop_CurrentUniverseId, kUniverse);
    if (s.window)
      setB(c, vr::Prop_DisplayDebugMode, true); // tests: without it the compositor paints a desktop window red
    else
      setI(c, vr::Prop_EdidVendorID, 0x3241); // how the compositor finds the panel for direct mode
#ifndef _WIN32
    if (!s.window) setI(c, vr::Prop_EdidProductID, 8);
#endif
    const char *st[] = {"off", "searching", "searching_alert", "ready", "ready_alert", "error", "standby", "ready_low"};
    for (int k = 0; k < 8; k++)
      setS(c, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + k), std::string("{n3ldp}/icons/hmd_") + st[k] + ".png");
    // Without this SteamVR switches the picture off as soon as the head is held still for a few seconds.
    g_input->CreateBooleanComponent(c, "/proximity", &worn_);
    g_input->UpdateBooleanComponent(worn_, wornNow_, 0);
    g_input->CreateBooleanComponent(c, "/input/system/click", &key_[0]);
    g_input->CreateBooleanComponent(c, "/input/select/click", &key_[1]);
    g_input->CreateBooleanComponent(c, "/input/recenter/click", &key_[2]);
    g_input->CreateBooleanComponent(c, "/input/screenshot/click", &key_[3]);
    g_input->CreateBooleanComponent(c, "/input/mute/click", &key_[4]);
    // for gestures of the hands, however those are shown to SteamVR
    g_input->CreateBooleanComponent(c, "/input/menu/click", &key_[5]);
    applySound(nowSeconds());
    id = i;
    applyIpd();
    applyMask(cfg().mask);
    return 0;
  }

  uint64_t worn_ = 0;
  std::atomic<bool> wornNow_{true}; // worn until the headset says otherwise

  void worn(bool on) {
    if (wornNow_.exchange(on) != on) {
      logf(on ? "headset put on" : "headset taken off");
      if (id != ~0u) g_input->UpdateBooleanComponent(worn_, on, 0);
    }
  }

  uint64_t key_[6]{};
  int keysNow_ = 0; // the PICO and select buttons on the headset's right side, and what gestures ask for

  // bit 0 PICO, 1 select, 2 recentre, 3 screenshot, 4 microphone, 5 SteamVR's menu, from the link thread only
  void buttons(int now) {
    static const char *const name[] = {"button: PICO",          "button: select",        "recentre",
                                       "screenshot by gesture", "microphone by gesture", "menu by gesture"};
    if (now == keysNow_ || id == ~0u) return;
    for (int k = 0; k < 6; k++)
      if ((now ^ keysNow_) >> k & 1) {
        g_input->UpdateBooleanComponent(key_[k], now >> k & 1, 0);
        if (now >> k & 1) logf("headset %s", name[k]);
      }
    keysNow_ = now;
  }

  void applyIpd() {
    float ipd;
    {
      std::lock_guard l(lock);
      ipd = optics.ipd;
    }
    setF(c, vr::Prop_UserIpdMeters, ipd);
    depthShown = cfg().eyeDepth;
    setF(c, vr::Prop_UserHeadToEyeDepthMeters, (float)depthShown);
    vr::HmdMatrix34_t l{{{1, 0, 0, -ipd / 2}, {0, 1, 0, 0}, {0, 0, 1, (float)depthShown}}}, r = l;
    r.m[0][3] = ipd / 2; // the third axis points backwards
    g_host->SetDisplayEyeToHead(id, l, r);
  }

  double maskShown = 0, depthShown = 0;
  // left, right eye, fixed before SteamVR asks for the lens mesh; its menu says that a change needs a restart
  Prism prisms[2];

  void readPrism() {
    if (!g_settings) return;
    int32_t e = 0;
    const bool on = g_settings->GetBool("steamvr", "prismCorrectionEnable", &e);
    if (e || !on) return;
    // whole numbers can be saved as such
    auto get = [](const char *k) {
      int32_t e = 0;
      double v = g_settings->GetFloat("steamvr", k, &e);
      if (e) {
        e = 0;
        v = g_settings->GetInt32("steamvr", k, &e);
      }
      return e ? 0 : prismLimit(v);
    };
    prisms[0] = {get("prismCorrectionHL"), get("prismCorrectionVL")};
    prisms[1] = {get("prismCorrectionHR"), get("prismCorrectionVR")};
    if (prisms[0].on() || prisms[1].on())
      logf("prism correction on"); // no values: they are from somebody's prescription, and logs get shared
  }

  void applyMask(double size) { // games read it when they start, some while they run
    // Only the hidden part (type 0). If the visible part or its outline is there when SteamVR starts, its compositor
    // cuts the panel's picture to that, as if the eyes were side by side: ours are above each other, so half of the
    // right eye and all of the left eye stay black. Test: steamvr_test.py . cut mask=110
    if (size == maskShown) return;
    maskShown = size;
    for (int t = 0; t < 3; t++)
      for (int e = 0; e < 2; e++) {
        auto m = t ? std::vector<V2>{} : hiddenArea(0, size);
        vr::PropertyWrite_t w{};
        w.prop = (vr::Prop)(vr::Prop_DisplayHiddenArea_Start + 2 * t + e);
        w.unTag = 30;
        if (m.empty())
          w.writeType = 1;
        else
          w.pvBuffer = m.data(), w.unBufferSize = (uint32_t)(m.size() * sizeof m[0]); // 1: take it away again
        if (int32_t r = g_props->WritePropertyBatch(c, &w, 1)) logf("SteamVR refused the hidden area mesh (%d)", r);
      }
    logf("hidden area %.0f, %.1f%% of the picture need not be drawn", size * 100, 100 * area(hiddenArea(0, size)));
  }

  void Deactivate() override {
    id = ~0u;
    camera.stop();
  }

  void EnterStandby() override {}

  void *GetComponent(const char *n) override {
    if (camera.format && !strcmp(n, vr::IVRCameraComponent::Version))
      return static_cast<vr::IVRCameraComponent *>(&camera);
    return !strcmp(n, vr::IVRDisplayComponent::Version) ? static_cast<vr::IVRDisplayComponent *>(this) : nullptr;
  }

  // the "adjust hidden area" window: "hidden_area" asks for the size, "hidden_area 112.5" sets it
  void DebugRequest(const char *q, char *b, uint32_t n) override {
    if (n) b[0] = 0;
    // the ring alone, ends with an empty answer or when the window opens
    if (q && !strcmp(q, "hidden_ring")) {
      const double now = nowSeconds();
      if (now < g_ringEnd && now - g_maskTool > 1) snprintf(b, n, "%.2f", g_ring * 100);
      return;
    }
    if (q && !strncmp(q, "hidden_area", 11)) {
      g_maskTool = nowSeconds();
      if (q[11] == ' ') setMask(atof(q + 12) / 100);
      snprintf(b, n, "%.2f", cfg().mask * 100);
    }
  }

  vr::DriverPose_t GetPose() override {
    std::lock_guard l(lock);
    return last;
  }

  void submit(const vr::DriverPose_t &p) {
    {
      std::lock_guard l(lock);
      last = p;
    }
    uint32_t i = id;
    if (i != ~0u) g_host->TrackedDevicePoseUpdated(i, p, sizeof p);
  }

  void GetWindowBounds(int32_t *x, int32_t *y, uint32_t *w, uint32_t *h) override {
    *x = *y = 0;
    panel(w, h);
    if (s.winW && s.winH) *w = s.winW, *h = s.winH;
  }

  void panel(uint32_t *w, uint32_t *h) const {
    *w = s.window ? 480 : 1920;
    *h = s.window ? 916 : 3664;
  }

  bool IsDisplayOnDesktop() override { return s.window; }

  bool IsDisplayRealDisplay() override { return !s.window; }

  // The panel's size per eye times 1.5, as PICO's driver: 2748x2880. Not square although the field of view is; the lens
  // profile allows for it.
  void GetRecommendedRenderTargetSize(uint32_t *w, uint32_t *h) override {
    *w = eyePixels(1832, s.renderScale);
    *h = eyePixels(1920, s.renderScale);
    if (s.testW && s.testH) *w = s.testW, *h = s.testH;
  }

  void GetEyeOutputViewport(int32_t eye, uint32_t *x, uint32_t *y, uint32_t *w, uint32_t *h) override {
    uint32_t W, H;
    panel(&W, &H);
    *x = 0;
    *w = W;
    *h = H / 2;
    *y = eye == 0 ? H / 2 : 0;
  }

  void GetProjectionRaw(int32_t, float *l, float *r, float *t, float *b) override {
    float k = (float)std::tan(s.fov * 3.14159265358979 / 360);
    *l = *t = -k;
    *r = *b = k;
  }

  vr::DistortionCoordinates_t ComputeDistortion(int32_t eye, float u, float v) override {
    vr::DistortionCoordinates_t d;
    Optics o;
    {
      std::lock_guard l(lock);
      o = optics;
    }
    distort(o, eye & 1, u, v, (float (*)[2]) & d);
    prism(prisms[eye & 1], eye & 1, (float (*)[2]) & d);
    return d;
  }
};
} // namespace
