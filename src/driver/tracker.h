// PICO Motion Trackers, on body parts and on objects.
#pragma once
#include "state.h"

namespace {
struct Tracker : vr::ITrackedDeviceServerDriver {
  const std::string name, type, model, profile;
  std::atomic<uint32_t> id{~0u};
  std::atomic<uint64_t> props{0};
  std::mutex lock;
  vr::DriverPose_t last = blankPose(false);
  BodyPoint point;
  bool shown = false, held = false;

  explicit Tracker(const Part &p)
      : name(std::string("BODY-") + p.name),
        type(std::string("vive_tracker_") + p.type),
        model(std::string("PICO body tracking, ") + p.role),
        profile("tracker/" + type) {} // the types games already know how to use

  explicit Tracker(uint32_t object)
      : name("OBJECT-" + hex(object)), type("vive_tracker"), model("PICO Motion Tracker"), profile(type) {}

  static std::string hex(uint32_t v) {
    char s[8];
    snprintf(s, sizeof s, "%04X", (v ^ v >> 16) & 0xFFFF);
    return s;
  }

  std::string serial() const { return "PICO-N3L-" + name; }

  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i);
    const bool object = type == "vive_tracker";
    setS(k, vr::Prop_TrackingSystemName, "pico");
    setS(k, vr::Prop_ManufacturerName, "Pico");
    setS(k, vr::Prop_ModelNumber, model);
    setS(k, vr::Prop_SerialNumber, serial());
    setS(k, vr::Prop_RegisteredDeviceType, "n3ldp/" + serial());
    setS(k, vr::Prop_ControllerType, type);
    setS(k, vr::Prop_InputProfilePath, "{htc}/input/" + profile + "_profile.json");
    setS(k, vr::Prop_RenderModelName, "{htc}vr_tracker_vive_1_0");
    setI(k, vr::Prop_ControllerRoleHint, vr::TrackedControllerRole_OptOut);
    setB(k, vr::Prop_WillDriftInYaw, false);
    setB(k, vr::Prop_DeviceIsWireless, true);
    setB(k, vr::Prop_DeviceProvidesBatteryStatus, object);
    const char *st[] = {"off", "searching", "searching_alert", "ready", "ready_alert", "error", "standby", "ready_low"};
    for (int m = 0; m < 8; m++)
      setS(k, (vr::Prop)(vr::Prop_NamedIconPathDeviceOff + m),
           std::string("{htc}/icons/tracker_status_") + st[m] + ".png");
    props = k;
    id = i;
    return 0;
  }

  void Deactivate() override {
    id = ~0u;
    props = 0;
  }

  void EnterStandby() override {}

  void *GetComponent(const char *) override { return nullptr; }

  void DebugRequest(const char *, char *p, uint32_t m) override {
    if (m) p[0] = 0;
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
};
} // namespace
