// n3ldp - SteamVR driver for the PICO Neo 3 Link over DisplayPort.
//
// The panel is driven by SteamVR's compositor in its own direct mode (this driver only describes the
// display), so no frame ever passes through this code. All it does per packet is decode 64 bytes and
// hand SteamVR a pose, with the time the pose was really sampled.
//
// state.h shared things, hmd.h controller.h hand_device.h tracker.h the devices, session.h the connection to the
// headset, provider.h the part SteamVR loads. Mathematics without SteamVR: core.h, hands.h. Reading the headset:
// link.h, wifi.h.
#include "provider.h"

N3L_EXPORT void *HmdDriverFactory(const char *name, int *err) {
  if (!strcmp(name, vr::IServerTrackedDeviceProvider::Version))
    return static_cast<vr::IServerTrackedDeviceProvider *>(&g_provider);
#ifdef _WIN32
  if (!strcmp(name, vr::IVRCompositorPluginProvider::Version))
    return static_cast<vr::IVRCompositorPluginProvider *>(&g_picturePlugin);
#endif
  if (err) *err = vr::VRInitError_Init_InterfaceNotFound;
  return nullptr;
}
