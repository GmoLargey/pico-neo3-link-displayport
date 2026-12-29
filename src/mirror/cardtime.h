// How busy the graphics card is, from NVIDIA's own driver (nvml.dll comes with it). For games whose time SteamVR cannot
// measure: a game that draws before it calls xrBeginFrame looks as if it needed nothing (src/tests/xrgame.cpp).
// Windows' own count per program is no use for this: it said 1 % while the card was at 99 %.
#pragma once
#include <windows.h>

struct CardLoad {
  void *dev = 0;
  int (*ask)(void *, unsigned *) = 0;
  HMODULE m = 0;

  bool open(UINT vendor) { // only with a single NVIDIA card, or it could be the wrong one
    if (vendor != 0x10DE) return false;
    m = LoadLibraryExW(L"nvml.dll", 0, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return false;
    auto init = (int (*)())GetProcAddress(m, "nvmlInit_v2");
    auto count = (int (*)(unsigned *))GetProcAddress(m, "nvmlDeviceGetCount_v2");
    auto get = (int (*)(unsigned, void **))GetProcAddress(m, "nvmlDeviceGetHandleByIndex_v2");
    ask = (int (*)(void *, unsigned *))GetProcAddress(m, "nvmlDeviceGetUtilizationRates");
    unsigned n = 0;
    if (!init || !count || !get || !ask || init() || count(&n) || n != 1 || get(0, &dev)) dev = 0;
    return dev != 0;
  }

  // 0 to 1, over the last moments; -1: not known
  double busy() const {
    unsigned u[2]{};
    return dev && !ask(dev, u) ? u[0] / 100. : -1;
  }
};
