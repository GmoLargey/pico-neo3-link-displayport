// The refresh rate the headset's display announces, read from the graphics card. The headset only ever offers the one
// it was started with (72 or 90 Hz).
#pragma once
#include "platform.h"
#include <cstdint>
#include <cstring>
#include <fstream>

namespace n3l {
// e: 256 bytes. The only mode is a DisplayID detailed timing in the second block.
inline double edidRate(const uint8_t *e) {
  static const uint8_t pico[] = {0x41, 0x32, 0x08, 0x00};
  if (memcmp(e + 8, pico, 4) || e[128] != 0x70 || e[133] != 3) return 0;
  const uint8_t *t = e + 136;
  auto w = [&](int i) { return (t[i] | t[i + 1] << 8) + 1.0; };
  return ((t[0] | t[1] << 8 | t[2] << 16) + 1) * 10000.0 / ((w(4) + w(6)) * (w(12) + w(14)));
}
#ifdef _WIN32
inline double displayRate() { // 0 if unknown, for example with another make of graphics card
  HMODULE dll = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!dll) return 0; // stays loaded, SteamVR uses it too
  auto query = (void *(*)(uint32_t))GetProcAddress(dll, "nvapi_QueryInterface");
  if (!query) return 0;

  struct Id {
    uint32_t version;
    int32_t connector;
    uint32_t id, flags;
  };

  struct Edid {
    uint32_t version;
    uint8_t data[256];
    uint32_t size, serial, offset;
  };

  auto init = (int (*)())query(0x0150E828);
  auto gpus = (int (*)(void **, uint32_t *))query(0xE5AC921F);
  auto ids = (int (*)(void *, Id *, uint32_t *))query(0x785210A2);
  // GetAllDisplayIds: the "connected" list leaves headsets out
  auto edid = (int (*)(void *, uint32_t, Edid *))query(0x37D32E69);
  void *gpu[64];
  uint32_t n = 0;
  if (!init || !gpus || !ids || !edid || init() || gpus(gpu, &n)) return 0;
  for (uint32_t i = 0; i < n; i++) {
    Id d[64] = {};
    uint32_t k = 0;
    if (ids(gpu[i], nullptr, &k) || !k || k > 64) continue;
    for (auto &x : d) x.version = sizeof(Id) | 3 << 16;
    if (ids(gpu[i], d, &k)) continue;
    for (uint32_t j = 0; j < k && j < 64; j++) {
      if (!(d[j].flags & 1u << 17)) continue; // physically connected
      Edid e = {};
      e.version = sizeof(Edid) | 3 << 16;
      if (edid(gpu[i], d[j].id, &e)) continue;
      if (double r = edidRate(e.data)) return r;
    }
  }
  return 0;
}
#else
// the kernel shows every connector's description
inline double displayRate(const std::filesystem::path &sys = "/sys/class/drm") {
  std::error_code e;
  for (auto &x : std::filesystem::directory_iterator(sys, e)) {
    uint8_t d[256]{};
    std::ifstream f(x.path() / "edid", std::ios::binary);
    if (f.read((char *)d, sizeof d))
      if (double r = edidRate(d)) return r;
  }
  return 0;
}
#endif
} // namespace n3l
