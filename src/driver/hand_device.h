// Bare hands as devices of their own, as VRChat asks for: all finger joints, tracking level "full", nothing that
// pretends to be a controller and nothing that vibrates.
#pragma once
#include "state.h"

namespace {
struct HandDevice : vr::ITrackedDeviceServerDriver {
  int hand;
  std::atomic<uint32_t> id{~0u};
  std::mutex lock;
  vr::DriverPose_t last = blankPose(false);
  uint64_t pinch[4]{}, fist = 0, system = 0, skel = 0, tip = 0, aim = 0, click[2]{};

  explicit HandDevice(int h) : hand(h) {}

  const char *serial() const { return hand ? "PICO-N3L-HAND-R" : "PICO-N3L-HAND-L"; }

  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i);
    const std::string side = hand ? "right" : "left";
    setS(k, vr::Prop_TrackingSystemName, "pico");
    setS(k, vr::Prop_ManufacturerName, "Pico");
    setS(k, vr::Prop_ModelNumber, "Neo 3 Link bare hand");
    setS(k, vr::Prop_SerialNumber, serial());
    setS(k, vr::Prop_RegisteredDeviceType, std::string("n3ldp/") + serial());
    setS(k, vr::Prop_ControllerType, "n3ldp_hand");
    setS(k, vr::Prop_InputProfilePath, "{n3ldp}/input/n3ldp_hand_profile.json");
    setS(k, vr::Prop_RenderModelName, std::string("{n3ldp}/rendermodels/hand_") + side[0]);
    setI(k, vr::Prop_ControllerRoleHint, hand ? 2 : 1);
    setB(k, vr::Prop_WillDriftInYaw, false);
    setB(k, vr::Prop_DeviceIsWireless, true);
    setB(k, vr::Prop_DeviceProvidesBatteryStatus, false);
    const char *st[] = {"off.png",   "searching.gif", "searching.gif", "ready.png",
                        "ready.png", "off.png",       "off.png",       "ready.png"};
    for (int n = 0; n < 8; n++)
      setS(k, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + n), "{vrlink}/icons/" + side + "_handtracking_" + st[n]);
    const char *f[] = {"/input/index_pinch/value", "/input/middle_pinch/value", "/input/ring_pinch/value",
                       "/input/pinky_pinch/value"};
    for (int n = 0; n < 4; n++) g_input->CreateScalarComponent(k, f[n], &pinch[n], 0, 0);
    g_input->CreateScalarComponent(k, "/input/grip/value", &fist, 0, 0);
    g_input->CreateBooleanComponent(k, "/input/system/click", &system);
    g_input->CreateScalarComponent(k, "/input/menu_click/value", &click[0], 0, 0);
    g_input->CreateScalarComponent(
        k, "/input/menu_rightclick/value", &click[1], 0,
        0); // only SteamVR's own windows listen to these, so games keep every finger whatever is chosen
    vr::VRBoneTransform_t t[31];
    const float open[5] = {};
    handPose(hand, open, 1, t);
    int32_t e = g_input->CreateSkeletonComponent(k, ("/input/skeleton/" + side).c_str(),
                                                 ("/skeleton/hand/" + side).c_str(), "/pose/raw", 2, t, 31, &skel);
    if (e) {
      logf("hand skeleton refused (%d)", e);
      skel = 0;
    }
    if (!g_input4 || g_input4->CreatePoseComponent(k, "/pose/tip", &tip)) {
      logf("this SteamVR takes no pointer from the hand, the laser follows the back of the hand");
      tip = 0;
    }
    if (tip && g_input4->CreatePoseComponent(k, "/pose/openxr_aim", &aim))
      aim = 0; // the same ray for OpenXR games that know Oculus Touch
    id = i;
    return 0;
  }

  void Deactivate() override { id = ~0u; }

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

  void show(const HandReader::Out *o) { // null: nothing may stay pressed
    if (id == ~0u) return;
    for (int n = 0; n < 4; n++) g_input->UpdateScalarComponent(pinch[n], o && !o->system ? o->pinch[n] : 0.f, 0);
    g_input->UpdateScalarComponent(fist, o ? o->fist : 0.f, 0);
    g_input->UpdateBooleanComponent(system, o && o->act == HandReader::Menu, 0);
    const Settings s = cfg();
    for (int c = 0; c < 2; c++) {
      float v = 0;
      if (o && !o->system)
        for (int f = 0; f < 3; f++)
          if (s.point[f] == c + 1) v = std::max(v, f == 2 ? o->fist : o->pinch[f]);
      g_input->UpdateScalarComponent(click[c], v, 0);
    }
    if (o && tip) {
      vr::HmdMatrix34_t m;
      const V3 c[4] = {rotate(o->tip.q, {1, 0, 0}), rotate(o->tip.q, {0, 1, 0}), rotate(o->tip.q, {0, 0, 1}), o->tip.p};
      for (int i = 0; i < 4; i++) m.m[0][i] = (float)c[i].x, m.m[1][i] = (float)c[i].y, m.m[2][i] = (float)c[i].z;
      g_input4->UpdatePoseComponent(tip, &m, 0);
      if (aim) g_input4->UpdatePoseComponent(aim, &m, 0);
    }
    if (o && skel)
      g_input->UpdateSkeletonComponent(skel, 0, o->bone, 31), g_input->UpdateSkeletonComponent(skel, 1, o->bone, 31);
  }
};
} // namespace
