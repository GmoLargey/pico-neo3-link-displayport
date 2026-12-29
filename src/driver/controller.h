// The two controllers: buttons, touch, vibration, fingers and position.
#pragma once
#include "state.h"

namespace {
struct Controller : vr::ITrackedDeviceServerDriver {
  int hand;
  std::atomic<uint32_t> id{~0u};
  std::atomic<uint64_t> c{0}, haptic{0};
  std::mutex lock;
  vr::DriverPose_t last = blankPose(false);

  enum { SYS, MENU, AX, BY, STICK, TRIG, GRIP, tAX, tBY, tSTICK, tTRIG, tGRIP, tREST, NB };

  enum { JX, JY, TV, GV, NS };

  uint64_t b[NB]{}, sc[NS]{}, skel = 0;
  int prevB[NB];
  float prevS[NS];
  float curl[5]{};
  double lastSkel = 0;

  explicit Controller(int h) : hand(h) {
    std::fill(prevB, prevB + NB, -1);
    std::fill(prevS, prevS + NS, -9.f);
  }

  const char *serial() const { return hand ? "PICO-N3L-DP-R" : "PICO-N3L-DP-L"; }

  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i);
    const std::string side = hand ? "right" : "left";
    setS(k, vr::Prop_TrackingSystemName, "pico");
    setS(k, vr::Prop_ManufacturerName, "Pico");
    setS(k, vr::Prop_ModelNumber, "Pico Neo 3 Controller");
    setS(k, vr::Prop_SerialNumber, serial());
    setS(k, vr::Prop_ControllerType, "pico_controller");
    setS(k, vr::Prop_InputProfilePath, "{n3ldp}/input/n3ldp_controller_profile.json");
    setS(k, vr::Prop_RenderModelName, std::string("{n3ldp}/rendermodels/neo3_") + side[0]);
    setI(k, vr::Prop_ControllerRoleHint, hand ? 2 : 1);
    setB(k, vr::Prop_WillDriftInYaw, false);
    setB(k, vr::Prop_DeviceIsWireless, true);
    setB(k, vr::Prop_DeviceProvidesBatteryStatus, true);
    const char *st[] = {"off", "searching", "searching_alert", "ready", "ready_alert", "error", "standby", "ready_low"};
    // SteamVR keeps recoloured copies of an icon and never renews them: a changed icon needs a new name
    for (int n = 0; n < 8; n++)
      setS(k, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + n), "{n3ldp}/icons/pad_" + side + "_" + st[n] + ".png");
    const char *btn[NB] = {"/input/system/click",
                           "/input/application_menu/click",
                           hand ? "/input/a/click" : "/input/x/click",
                           hand ? "/input/b/click" : "/input/y/click",
                           "/input/joystick/click",
                           "/input/trigger/click",
                           "/input/grip/click",
                           hand ? "/input/a/touch" : "/input/x/touch",
                           hand ? "/input/b/touch" : "/input/y/touch",
                           "/input/joystick/touch",
                           "/input/trigger/touch",
                           "/input/grip/touch",
                           "/input/thumbrest/touch"};
    for (int n = 0; n < NB; n++) g_input->CreateBooleanComponent(k, btn[n], &b[n]);
    const char *scl[NS] = {"/input/joystick/x", "/input/joystick/y", "/input/trigger/value", "/input/grip/value"};
    for (int n = 0; n < NS; n++) g_input->CreateScalarComponent(k, scl[n], &sc[n], 0, n < TV ? 1 : 0);
    int32_t e = g_input->CreateSkeletonComponent(k, hand ? "/input/skeleton/right" : "/input/skeleton/left",
                                                 hand ? "/skeleton/hand/right" : "/skeleton/hand/left", "/pose/raw", 0,
                                                 nullptr, 0, &skel);
    if (e) {
      logf("skeleton component refused (%d)", e);
      skel = 0;
    }
    uint64_t hp = 0;
    g_input->CreateHapticComponent(k, "/output/haptic", &hp);
    haptic = hp;
    c = k;
    id = i;
    return 0;
  }

  void Deactivate() override {
    id = ~0u;
    c = 0;
  }

  void EnterStandby() override {}

  void *GetComponent(const char *) override { return nullptr; }

  void DebugRequest(const char *, char *p, uint32_t n) override {
    if (n) p[0] = 0;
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

  StuckRest rest;

  // called for every packet, from the link thread only
  void keys(Keys k, double off, double now, const float *fingers = nullptr) {
    if (id == ~0u) return;
    bool was = rest.stuck;
    k.touch = rest.filter(k.touch, now, cfg().stuckRest);
    if (rest.stuck != was)
      logf("%s thumb rest %s", hand ? "right" : "left",
           rest.stuck ? "sensor is stuck on (touched together with the stick), ignored until it lets go"
                      : "sensor works again");
    auto bit = [](int v, int m) { return (v & m) != 0; };
    bool v[NB] = {bit(k.buttons, N3L_BTN_HOME),
                  bit(k.buttons, N3L_BTN_APP),
                  bit(k.buttons, N3L_BTN_AX),
                  bit(k.buttons, N3L_BTN_BY),
                  bit(k.buttons, N3L_BTN_STICK),
                  k.trigger > 0.9f,
                  k.grip > 0.9f || (bit(k.buttons, N3L_BTN_GRIP) && k.grip <= 0),
                  bit(k.touch, N3L_TCH_AX) || bit(k.buttons, N3L_BTN_AX),
                  bit(k.touch, N3L_TCH_BY) || bit(k.buttons, N3L_BTN_BY),
                  bit(k.touch, N3L_TCH_STICK) || bit(k.buttons, N3L_BTN_STICK),
                  bit(k.touch, N3L_TCH_TRIGGER) || k.trigger > 0.02f,
                  k.grip > 0.02f || bit(k.buttons, N3L_BTN_GRIP),
                  bit(k.touch, N3L_TCH_THUMBREST)};
    for (int n = 0; n < NB; n++)
      if (prevB[n] != (int)v[n]) {
        g_input->UpdateBooleanComponent(b[n], v[n], off);
        prevB[n] = v[n];
      }
    float f[NS] = {k.x, k.y, k.trigger, k.grip > 0 ? k.grip : bit(k.buttons, N3L_BTN_GRIP) ? 1.f : 0.f};
    for (int n = 0; n < NS; n++)
      if (prevS[n] != f[n]) {
        g_input->UpdateScalarComponent(sc[n], f[n], off);
        prevS[n] = f[n];
      }
    if (skel && now - lastSkel > 0.010) { // finger poses follow the touch sensors
      float a = lastSkel ? 1.f - std::exp(-(float)std::min(now - lastSkel, 0.2) / 0.035f) : 1.f;
      lastSkel = now;
      const bool on[4] = {v[tSTICK], v[tAX], v[tBY], v[tREST]}, down[4] = {v[STICK], v[AX], v[BY], false};
      float spot[4];
      thumbPlace(on, down, spot);
      float want[5] = {0.f, v[tTRIG] ? 0.35f + 0.65f * k.trigger : 0.f, 0.15f + 0.85f * f[GV], 0.15f + 0.85f * f[GV],
                       0.15f + 0.85f * f[GV]};
      if (fingers)
        for (int n = 0; n < 5; n++) want[n] = fingers[n];
      bool moved = false;
      for (int n = 0; n < 5; n++) {
        float d = (want[n] - curl[n]) * a;
        if (std::fabs(d) > 1e-4f) moved = true;
        curl[n] += d;
      }
      for (int n = 0; n < 4; n++) {
        float d = ((fingers ? 0.f : spot[n]) - thumbAt[n]) * a;
        if (std::fabs(d) > 1e-4f) moved = true;
        thumbAt[n] += d;
      }
      if (moved || prevB[SYS] < 0 || !skelSent) {
        vr::VRBoneTransform_t t[31];
        handPose(hand, curl, 0.8f, t);
        if (!fingers) thumbPose(hand, thumbAt, t);
        g_input->UpdateSkeletonComponent(skel, 0, t, 31);
        handPose(hand, curl, 1.f, t);
        if (!fingers) thumbPose(hand, thumbAt, t);
        g_input->UpdateSkeletonComponent(skel, 1, t, 31);
        skelSent = true;
      }
    }
  }

  bool skelSent = false;
  float thumbAt[4]{}; // stick, A or X, B or Y, rest
};
} // namespace
