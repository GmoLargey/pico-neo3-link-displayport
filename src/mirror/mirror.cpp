// The mirror window: the game's picture in its right shape (SteamVR's own mirror assumes eyes side by side, the Neo 3
// Link's are stacked), held steady, in a shape for videos, with a recorder. It reads from SteamVR and never sends it
// anything, so the headset's picture cannot change. How it is held steady: steady.h. Recorder: record.h. The controls
// are a window of their own below the picture, so OBS records the picture alone.
// Files: shared.h, load.h the frame times, shader.h, engine.h the picture, bar.h the windows.
#include "engine.h"

// --- settings, kept in mirror.ini
static struct {
  const char *n;
  std::atomic<int> *v;
  int lo, hi;
} kKeys[] = {{"shape", &g_shape, 0, 3},     {"steady", &g_steady, 0, 100}, {"view", &g_view, 40, 90},
             {"level", &g_level, 0, 1},     {"rightEye", &g_eye, 0, 1},    {"gameVolume", &g_game, 0, 100},
             {"micVolume", &g_mic, 0, 200}, {"frameTime", &g_stats, 0, 1}};

static void load() {
  std::ifstream f(g_home + L"mirror.ini");
  std::string l;
  while (std::getline(f, l))
    for (auto &k : kKeys) {
      size_t q = l.find('=');
      if (q != std::string::npos && l.substr(0, l.find_last_not_of(" \t", q - 1) + 1) == k.n)
        *k.v = std::clamp(atoi(l.c_str() + q + 1), k.lo, k.hi);
    }
}

static void save() {
  std::ofstream f(g_home + L"mirror.ini", std::ios::trunc);
  for (auto &k : kKeys) f << k.n << " = " << *k.v << "\n";
}

// --- windows
#include "bar.h"

int WINAPI wWinMain(HINSTANCE in, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  Engine e;
  e.vr = LoadLibraryW(runtimeDir().c_str());
  if (!e.vr) {
    MessageBoxW(0, L"SteamVR was not found.", L"Neo 3 Link mirror", MB_ICONERROR);
    return 1;
  }
  wchar_t p[MAX_PATH];
  GetModuleFileNameW(0, p, MAX_PATH);
  g_home = p;
  g_home = g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\..\\..\\";
  load();
  e.init = (uint32_t (*)(int *, int, const char *))GetProcAddress(e.vr, "VR_InitInternal2");
  e.down = (void (*)())GetProcAddress(e.vr, "VR_ShutdownInternal");
  e.get = (void *(*)(const char *, int *))GetProcAddress(e.vr, "VR_GetGenericInterface");
  SetUnhandledExceptionFilter(crashed);
  openWindows(in);
  std::thread th([&] { e.run(); });
  for (MSG m; GetMessageW(&m, 0, 0, 0) > 0;) TranslateMessage(&m), DispatchMessageW(&m);
  g_stop = true;
  th.join();
  return 0;
}
