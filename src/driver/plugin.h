// Picture adjustments inside SteamVR's compositor, see picture.h.
#pragma once
#include "state.h"
#ifdef _WIN32
#include "picture.h"
#endif

#ifdef _WIN32
namespace {
// has nothing but a name; with it SteamVR's compositor loads our plug-in
struct PictureDevice : vr::ITrackedDeviceServerDriver {

  int32_t Activate(uint32_t i) override {
    uint64_t k = g_props->TrackedDeviceToPropertyContainer(i);
    setS(k, vr::Prop_TrackingSystemName, "n3ldp");
    setS(k, vr::Prop_ModelNumber, "Neo 3 Link picture adjustments");
    setS(k, vr::Prop_SerialNumber, "PICO-N3L-PICTURE");
    return 0;
  }

  void Deactivate() override {}

  void EnterStandby() override {}

  void *GetComponent(const char *) override { return nullptr; }

  void DebugRequest(const char *, char *p, uint32_t n) override {
    if (n) p[0] = 0;
  }

  vr::DriverPose_t GetPose() override { return blankPose(false); }
} g_pictureDevice;

struct PicturePlugin : vr::IVRCompositorPluginProvider { // runs inside vrcompositor.exe

  int32_t Init(vr::IVRDriverContext *ctx) override {
    g_log = (vr::IVRDriverLog *)ctx->GetGenericInterface(vr::IVRDriverLog::Version);
    Picture &p = Picture::get();
    p.say = logf;
    if (p.start(home() / "n3ldp.ini")) logf("picture adjustments loaded");
    return 0;
  }

  void Cleanup() override {
    Picture::get().set({}, false);
    Picture::get().say = [](const char *, ...) {};
  }

  const char *const *GetInterfaceVersions() override {
    static const char *const v[] = {vr::IVRDriverLog::Version, nullptr};
    return v;
  }

  void *GetComponent(const char *) override { return nullptr; }
} g_picturePlugin;
} // namespace
#endif
