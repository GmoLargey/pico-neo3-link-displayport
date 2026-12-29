// "Adjust hidden area": shows in the headset, over any game, which part of the picture the driver's hiddenAreaSize
// setting leaves undrawn, and changes it with a slider here or with the controllers in VR (both grips held, right stick
// up or down; the driver does that part). The window shows the same on an example picture of the whole field of view,
// also while SteamVR is not running (then it edits the settings file). With --ring only the ring, for the slider in
// SteamVR's own settings (started by the driver). The dark surround with its green ring is a SteamVR overlay fixed to
// the head, so it follows the size at once. The driver saves the size.
#define NOMINMAX
#include "runtime.h"
#include "preview.h"
#include <dwmapi.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <vector>
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "comctl32")
#pragma comment(lib, "dwmapi")
#pragma comment(                                                                                                       \
    linker,                                                                                                            \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
static Preview g_pic;
static RECT g_at;
static HBRUSH g_back;
static HWND g_text, g_note, g_bar;
static bool g_done = false;
static HFONT g_font;
static double g_set = -1;                    // value picked with the slider, to be sent
static constexpr int kMin = 160, kMax = 282; // the slider counts half percents; at its right end nothing is hidden

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_DESTROY) {
    PostQuitMessage(0);
    return 0;
  }
  // the colours of the main window
  if (m == WM_CTLCOLORSTATIC) {
    SetBkColor((HDC)w, 0x29220F);
    SetTextColor((HDC)w, (HWND)l == g_note ? 0xBAB49D : 0xF3F2EA);
    return (LRESULT)g_back;
  }
  if (m == WM_PAINT) {
    PAINTSTRUCT p;
    HDC dc = BeginPaint(h, &p);
    BITMAPINFO b{};
    b.bmiHeader = {sizeof b.bmiHeader, g_pic.n, -g_pic.n, 1, 32, BI_RGB};
    SetDIBitsToDevice(dc, g_at.left, g_at.top, g_pic.n, g_pic.n, 0, 0, 0, g_pic.n, g_pic.shown.data(), &b,
                      DIB_RGB_COLORS);
    EndPaint(h, &p);
    return 0;
  }
  if (m == WM_COMMAND && LOWORD(w) == IDOK) {
    g_done = true;
    return 0;
  }
  if (m == WM_DRAWITEM) { // the green button of the main window
    auto d = (DRAWITEMSTRUCT *)l;
    FillRect(d->hDC, &d->rcItem, g_back);
    HBRUSH b = CreateSolidBrush(d->itemState & ODS_SELECTED ? 0x8CAB2D : 0xA5C935);
    HPEN p = CreatePen(PS_SOLID, 2, d->itemState & ODS_FOCUS ? 0xF3F2EA : 0xA5C935);
    auto ob = SelectObject(d->hDC, b), op = SelectObject(d->hDC, p), of = SelectObject(d->hDC, g_font);
    int q = (d->rcItem.bottom - d->rcItem.top) / 3;
    RoundRect(d->hDC, d->rcItem.left + 1, d->rcItem.top + 1, d->rcItem.right, d->rcItem.bottom, q, q);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, 0x1F2506);
    wchar_t t[40];
    GetWindowTextW(d->hwndItem, t, 40);
    DrawTextW(d->hDC, t, -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(d->hDC, ob);
    SelectObject(d->hDC, op);
    SelectObject(d->hDC, of);
    DeleteObject(b);
    DeleteObject(p);
    return TRUE;
  }
  if (m == WM_HSCROLL && (HWND)l == g_bar) {
    int v = (int)SendMessageW(g_bar, TBM_GETPOS, 0, 0);
    g_set = v >= kMax ? 0 : v / 2.0;
  }
  return DefWindowProcW(h, m, w, l);
}

static std::wstring iniPath() {
  wchar_t p[MAX_PATH];
  GetModuleFileNameW(0, p, MAX_PATH);
  std::wstring s = p;
  return s.substr(0, s.find_last_of(L'\\')) + L"\\..\\..\\n3ldp.ini";
}

static std::string iniText() {
  std::ifstream f(iniPath(), std::ios::binary);
  std::stringstream b;
  b << f.rdbuf();
  return b.str();
}

static size_t iniLine(const std::string &t) {
  size_t a = t.rfind("\nhiddenAreaSize ");
  return a == std::string::npos ? a : a + 1;
}

static double iniSize() {
  std::string t = iniText();
  size_t a = iniLine(t), q = a == std::string::npos ? a : t.find('=', a);
  double v = q == std::string::npos ? 0 : atof(t.c_str() + q + 1);
  return v <= 0 || v >= kMax / 2.0 ? 0 : std::max(v, kMin / 2.0);
}

static void iniSave(double v) { // the one line, the rest of the file stays as it is
  std::string t = iniText();
  if (t.empty()) return;
  char l[64];
  snprintf(l, sizeof l, "hiddenAreaSize = %.1f", v);
  size_t a = iniLine(t);
  if (a == std::string::npos)
    t += std::string("\n") + l + "\n";
  else {
    size_t e = t.find_first_of("\r\n", a);
    t.replace(a, (e == std::string::npos ? t.size() : e) - a, l);
  }
  std::ofstream(iniPath(), std::ios::binary | std::ios::trunc) << t;
}

static constexpr float kHole = 0.5f, kFar = 50;

// black with a round hole of half the width, and a green ring where the black begins: black alone cannot be told from a
// dark sky
static uint64_t makeRing(void **ov, const char *key) {
  constexpr uint32_t N = 1024;
  uint64_t o = 0;
  if (((int (*)(const char *, const char *, uint64_t *))ov[1])(key, "Neo 3 Link hidden area", &o)) return 0;
  std::vector<uint32_t> p((size_t)N * N);
  for (uint32_t y = 0; y < N; y++)
    for (uint32_t x = 0; x < N; x++) {
      float q = std::hypot(x + .5f - N / 2, y + .5f - N / 2) - N / 2 * kHole;
      p[(size_t)y * N + x] = (uint32_t)(255 * std::clamp(q + .5f, 0.f, 1.f)) << 24 | (q < 10 ? 0xFF00 : 0);
    }
  float at[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -kFar}; // far away: the same place for both eyes
  ((int (*)(uint64_t, uint32_t))ov[19])(o, 1000);
  ((int (*)(uint64_t, uint32_t, float *))ov[34])(o, 0, at);
  ((int (*)(uint64_t, void *, uint32_t, uint32_t, uint32_t))ov[62])(o, p.data(), N, N, 4);
  return o;
}

// v: size in percent, 0 is off; k: tangent of half the field of view
static void showRing(void **ov, uint64_t o, float v, float k) {
  if (!o) return;
  if (v > 0) {
    ((int (*)(uint64_t, float))ov[21])(o, 2 * v / 100 * k * kFar / kHole);
    ((int (*)(uint64_t))ov[43])(o);
  } else
    ((int (*)(uint64_t))ov[44])(o);
}

// "--ring": no window, only the ring. The driver starts it when the slider in SteamVR's own settings is moved and says
// when it is over (an empty answer).
static int ringOnly() {
  HMODULE vr = LoadLibraryW(runtimeDir().c_str());
  if (!vr) return 1;
  int e = 0;
  ((uint32_t (*)(int *, int, const char *))GetProcAddress(vr, "VR_InitInternal2"))(&e, 3, 0);
  if (e) return 1;
  auto get = (void *(*)(const char *, int *))GetProcAddress(vr, "VR_GetGenericInterface");
  auto sys = (void **)get("FnTable:IVRSystem_022", &e), ov = (void **)get("FnTable:IVROverlay_026", &e),
       dbg = (void **)get("FnTable:IVRDebug_001", &e);
  uint64_t o = 0;
  if (sys && ov && dbg && (o = makeRing(ov, "n3ldp.hidden_ring"))) {
    float t[4], k = 1.07f, shown = -1;
    ((void (*)(int, float *, float *, float *, float *))sys[2])(0, t, t + 1, t + 2, t + 3);
    if (t[1] > 0.3f) k = t[1];
    for (bool on = true; on; Sleep(10)) {
      uint8_t ev[128];
      while (((bool (*)(void *, uint32_t))sys[29])(ev, 64))
        if (*(uint32_t *)ev == 700) ((void (*)())sys[43])(), on = false; // SteamVR closes
      char a[64] = "";
      ((uint32_t (*)(uint32_t, const char *, char *, uint32_t))dbg[3])(0, "hidden_ring", a, sizeof a);
      if (!a[0]) break;
      if (float v = (float)atof(a); v != shown) showRing(ov, o, shown = v, k);
    }
    ((int (*)(uint64_t))ov[2])(o);
  }
  ((void (*)())GetProcAddress(vr, "VR_ShutdownInternal"))();
  return 0;
}

// "--desktop": opens SteamVR's menu with desktop 1 at the start, then ends. Steam switches the menu to its own page
// about 0.2 s after that has loaded, so it is watched until then.
static int desktopOnly() {
  HMODULE vr = LoadLibraryW(runtimeDir().c_str());
  if (!vr) return 1;
  int e = 1;
  auto init = (uint32_t (*)(int *, int, const char *))GetProcAddress(vr, "VR_InitInternal2");
  for (int i = 0; i < 40 && e; i++) {
    init(&e, 3, 0);
    if (e) Sleep(250);
  }
  if (e) return 1;
  auto get = (void *(*)(const char *, int *))GetProcAddress(vr, "VR_GetGenericInterface");
  auto sys = (void **)get("FnTable:IVRSystem_022", &e), ov = (void **)get("FnTable:IVROverlay_026", &e),
       app = (void **)get("FnTable:IVRApplications_007", &e);
  if (sys && ov && app) {
    char desk[] = "system.desktop.1";
    uint64_t o = 0, x = 0;
    auto find = [&](const char *k, uint64_t *h) { return ((int (*)(const char *, uint64_t *))ov[0])(k, h) == 0; };
    double ready = 0, steam = 0, asked = 0;
    auto now = [] { return GetTickCount64() / 1000.0; };
    for (const double t0 = now();; Sleep(50)) {
      uint8_t ev[128];
      bool quit = false;
      while (((bool (*)(void *, uint32_t))sys[29])(ev, 64))
        if (*(uint32_t *)ev == 700) ((void (*)())sys[43])(), quit = true;
      const double t = now();
      if (quit || t - t0 > 45) break;
      // a game is running; SteamVR Home does not count
      if (uint32_t p = ((uint32_t (*)())app[29])()) {
        char k[256] = "";
        ((int (*)(uint32_t, char *, uint32_t))app[5])(p, k, sizeof k);
        if (strcmp(k, "openvr.tool.steamvr_environments")) break;
      }
      if (!find(desk, &o) || !find("system.systemui", &x)) continue;
      if (!ready) ready = t;
      if (!steam && find("valve.steam.gamepadui.main", &x)) steam = t;
      if (t > (steam ? steam + 2.5 : ready + 12)) break;
      if (!((bool (*)(uint64_t))ov[69])(o) && t - asked > 0.4) asked = t, ((void (*)(const char *))ov[72])(desk);
    }
  }
  ((void (*)())GetProcAddress(vr, "VR_ShutdownInternal"))();
  return 0;
}

// "--walls": gives SteamVR the walls in boundary.new (x z in metres in the driver's room) and ends. Floor and middle
// are PICO's, or a better one if that is outside the walls or hard by them.
static int wallsOnly() {
  constexpr float kFloor = -1.6f; // kZero in state.h

  struct P {
    float x, z;
  };

  std::vector<P> raw;
  wchar_t me[MAX_PATH];
  GetModuleFileNameW(0, me, MAX_PATH);
  std::wstring dir = me;
  for (int i = 0; i < 3; i++) dir.resize(dir.find_last_of(L'\\')); // <driver>\bin\win64\n3ldp_hidden.exe
  const std::wstring from = dir + L"\\boundary.new", to = dir + L"\\walls.txt";
  {
    std::ifstream f(from.c_str());
    P p;
    while (f >> p.x >> p.z) raw.push_back(p);
  }
  if (raw.size() < 3) return 2;
  CloseHandle(CreateThread(
      0, 0,
      [](void *) -> DWORD {
        Sleep(20000);
        ExitProcess(9);
      },
      0, 0, 0)); // SteamVR may leave a program waiting for ever; the driver then starts another
  HMODULE vr = LoadLibraryW(runtimeDir().c_str());
  if (!vr) return 3;
  int e = 1;
  auto init = (uint32_t (*)(int *, int, const char *))GetProcAddress(vr, "VR_InitInternal2");
  for (int i = 0; i < 40 && e; i++) {
    init(&e, 3, 0);
    if (e) Sleep(250);
  }
  if (e) return 4;
  auto get = (void *(*)(const char *, int *))GetProcAddress(vr, "VR_GetGenericInterface");
  auto room = (void **)get("FnTable:IVRChaperoneSetup_007", &e);
  int result = 5;
  if (room) {
    float m[12];
    ((void (*)())room[1])(); // start from what is in use
    if (!((bool (*)(float *))room[7])(m))
      result = 6;
    else {
      // SteamVR has two middles: "standing", moved by every recentring, and "setup standing", which its walls hang on.
      // The second one is put where PICO has its own, the first one stays.
      std::vector<P> w;
      for (size_t i = 0, step = raw.size() / 128 + 1; i < raw.size(); i += step) w.push_back(raw[i]);
      auto inside = [&](P c) {
        bool in = false;
        for (size_t i = 0, j = w.size() - 1; i < w.size(); j = i++)
          if ((w[i].z > c.z) != (w[j].z > c.z) && c.x < (w[j].x - w[i].x) * (c.z - w[i].z) / (w[j].z - w[i].z) + w[i].x)
            in = !in;
        return in;
      };
      std::vector<P> edge;
      for (size_t i = 0; i < w.size(); i++) {
        const P a = w[i], b = w[(i + 1) % w.size()];
        const int n = 1 + (int)(std::hypot(b.x - a.x, b.z - a.z) / 0.03f);
        for (int k = 0; k < std::min(n, 2000); k++)
          edge.push_back({a.x + (b.x - a.x) * k / n, a.z + (b.z - a.z) * k / n});
      }
      auto best = [&](P c, float &hx, float &hz) { // the biggest rectangle around c that touches no wall
        float area = 0;
        hx = hz = 0;
        if (!inside(c)) return area;
        for (float x = 0.1f; x < 15; x += 0.05f) {
          float z = 15, limit = 15;
          for (P q : edge) {
            const float dx = std::fabs(q.x - c.x), dz = std::fabs(q.z - c.z);
            if (dx < x) z = std::min(z, dz);
            if (dz < 0.1f) limit = std::min(limit, dx);
          }
          if (x > limit) break;
          if (x * z > area) area = x * z, hx = x, hz = z;
        }
        return area;
      };
      float hx, hz;
      P c{0, 0};
      best(c, hx, hz);
      if (std::min(hx, hz) < 0.4f) { // the middle is no use: take a better one
        float x0 = 99, x1 = -99, z0 = 99, z1 = -99, top = 0, a, b;
        for (P q : w) x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), z0 = std::min(z0, q.z), z1 = std::max(z1, q.z);
        for (int i = 1; i < 12; i++)
          for (int k = 1; k < 12; k++) {
            const P t{x0 + (x1 - x0) * i / 12, z0 + (z1 - z0) * k / 12};
            best(t, a, b);
            if (std::min(a, b) > top) top = std::min(a, b), c = t, hx = a, hz = b;
          }
      }
      float s[12] = {1, 0, 0, c.x, 0, 1, 0, kFloor, 0, 0, 1, c.z}, a, b;
      m[7] = kFloor;
      best({m[3], m[11]}, a, b);
      ((void (*)(const float *))room[13])(s);
      // games would start outside the walls or hard by them
      ((void (*)(const float *))room[12])(std::min(a, b) < 0.4f ? s : m);
      for (P &q : w) q.x -= c.x, q.z -= c.z;
      std::vector<float> q;
      for (size_t i = 0; i < w.size(); i++) {
        const P a = w[i], b = w[(i + 1) % w.size()];
        const float v[12] = {a.x, 0, a.z, a.x, 2.43f, a.z, b.x, 2.43f, b.z, b.x, 0, b.z};
        q.insert(q.end(), v, v + 12);
      }
      ((void (*)(float *, uint32_t))room[9])(q.data(), (uint32_t)w.size());
      ((void (*)(float, float))room[8])(std::max(0.5f, 2 * hx - 0.02f), std::max(0.5f, 2 * hz - 0.02f));
      if (((bool (*)(int, bool))room[0])(1, false))
        result = MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) ? 0 : 7;
      else
        result = 8;
    }
  }
  ((void (*)())GetProcAddress(vr, "VR_ShutdownInternal"))();
  return result;
}

int WINAPI wWinMain(HINSTANCE in, HINSTANCE, PWSTR line, int) {
  if (wcsstr(line, L"--desktop")) return desktopOnly();
  if (wcsstr(line, L"--ring")) return ringOnly();
  if (wcsstr(line, L"--walls")) return wallsOnly();
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HMODULE vr = LoadLibraryW(runtimeDir().c_str());
  if (!vr) {
    MessageBoxW(0, L"SteamVR was not found.", L"Adjust hidden area", MB_ICONERROR);
    return 1;
  }
  auto init = (uint32_t (*)(int *, int, const char *))GetProcAddress(vr, "VR_InitInternal2");
  auto down = (void (*)())GetProcAddress(vr, "VR_ShutdownInternal");
  auto get = (void *(*)(const char *, int *))GetProcAddress(vr, "VR_GetGenericInterface");
  INITCOMMONCONTROLSEX ic{sizeof ic, ICC_BAR_CLASSES};
  InitCommonControlsEx(&ic);
  WNDCLASSW c{};
  c.lpfnWndProc = proc;
  c.hInstance = in;
  c.hCursor = LoadCursor(0, IDC_ARROW);
  c.hbrBackground = g_back = CreateSolidBrush(0x29220F);
  c.lpszClassName = L"n3ldp_hidden";
  RegisterClassW(&c);
  int d = GetDpiForSystem();
  auto px = [d](int v) { return MulDiv(v, d, 96); };
  RECT r{0, 0, px(700), px(392)};
  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  AdjustWindowRectExForDpi(&r, style, FALSE, 0, d);
  HWND h = CreateWindowW(c.lpszClassName, L"Neo 3 Link - Adjust hidden area", style, CW_USEDEFAULT, CW_USEDEFAULT,
                         r.right - r.left, r.bottom - r.top, 0, 0, in, 0);
  HFONT f = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"),
        small_ =
            CreateFontW(-px(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"),
        big = CreateFontW(-px(20), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                          L"Segoe UI");
  BOOL dark = TRUE;
  DwmSetWindowAttribute(h, 20, &dark, sizeof dark);
  g_pic.build(px(300));
  g_at = {px(20), px(20), px(320), px(320)};
  g_text = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, px(344), px(16), px(340), px(56), h, 0, in, 0);
  HWND help = CreateWindowW(
      L"STATIC",
      L"Start a game first. The size doesn't show in the empty SteamVR void.\n\nIn the headset: hold both grips and push the right stick down until you see a green ring, then up until it's gone.\n\nOr drag the slider here.\n\nSave when it looks right, then restart the game.",
      WS_CHILD | WS_VISIBLE, px(344), px(80), px(336), px(236), h, 0, in, 0);
  g_note = CreateWindowW(L"STATIC", L"Everything one eye gets. Dark: no longer drawn.", WS_CHILD | WS_VISIBLE, px(20),
                         px(325), px(310), px(20), h, 0, in, 0);
  g_bar = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_NOTICKS | TBS_HORZ, px(12),
                        px(350), px(530), px(32), h, 0, in, 0);
  HWND save = CreateWindowW(L"BUTTON", L"Save and close", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, px(556),
                            px(345), px(124), px(34), h, (HMENU)IDOK, in, 0);
  g_font =
      CreateFontW(-px(15), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  (void)save;
  SendMessageW(g_bar, TBM_SETRANGE, TRUE, MAKELPARAM(kMin, kMax));
  SendMessageW(g_bar, TBM_SETPAGESIZE, 0, 4);
  SendMessageW(help, WM_SETFONT, (WPARAM)f, 1);
  SendMessageW(g_note, WM_SETFONT, (WPARAM)small_, 1);
  SendMessageW(g_text, WM_SETFONT, (WPARAM)big, 1);
  ShowWindow(h, SW_SHOW);
  SetFocus(g_bar);

  ULONGLONG wait = 0, look = 0;
  double pending = 0;
  void **sys = 0, **ov = 0, **dbg = 0;
  uint64_t o = 0;
  ULONGLONG next = 0;
  float k = 1.07f, shown = -1;
  std::wstring said;
  int e = 0;
  auto say = [&](const std::wstring &t) {
    if (t != said) said = t, SetWindowTextW(g_text, t.c_str());
  };
  auto drop = [&] {
    if (o) ((int (*)(uint64_t))ov[2])(o);
    o = 0;
    if (sys) down();
    sys = ov = dbg = 0;
    shown = -1;
    next = GetTickCount64() + 2000;
  };
  for (MSG m;;) {
    while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) {
      if (m.message == WM_QUIT) {
        if (wait) iniSave(pending);
        drop();
        return 0;
      }
      if (!IsDialogMessageW(h, &m)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
      }
    }
    if (!sys && GetTickCount64() > next) {
      next = GetTickCount64() + 2000;
      init(&e, 3, 0); // Background: attaches to a running SteamVR, never starts one
      if (!e) {
        sys = (void **)get("FnTable:IVRSystem_022", &e);
        ov = (void **)get("FnTable:IVROverlay_026", &e);
        dbg = (void **)get("FnTable:IVRDebug_001", &e);
        if (!sys || !ov || !dbg) {
          sys = 0;
          down();
        } else {
          float t[4];
          ((void (*)(int, float *, float *, float *, float *))sys[2])(0, t, t + 1, t + 2, t + 3);
          if (t[1] > 0.3f) k = t[1];
          o = makeRing(ov, "n3ldp.hidden_area");
        }
      }
    }
    if (sys) {
      uint8_t ev[128];
      while (((bool (*)(void *, uint32_t))sys[29])(ev, 64))
        if (*(uint32_t *)ev == 700) {
          ((void (*)())sys[43])();
          drop();
          next = GetTickCount64() + 8000;
          break;
        }
    }
    float v = -1;
    if (!sys) { // no headset: the settings file is all there is
      if (g_set >= 0) {
        v = (float)g_set;
        g_set = -1;
        wait = GetTickCount64() + 400;
        pending = v;
      } else if (wait) {
        v = shown;
        if (GetTickCount64() > wait) wait = 0, iniSave(pending);
      } else if (GetTickCount64() > look)
        look = GetTickCount64() + 1000, v = (float)iniSize();
      else
        v = shown;
    } else {
      if (wait) g_set = pending, wait = 0;
      char q[40] = "hidden_area", a[64] = "";
      if (g_set >= 0) snprintf(q, sizeof q, "hidden_area %.1f", g_set), g_set = -1;
      ((uint32_t (*)(uint32_t, const char *, char *, uint32_t))dbg[3])(0, q, a, sizeof a);
      if (!a[0])
        say(L"This needs the new Neo 3 Link driver.");
      else
        v = (float)atof(a);
    }
    if (v >= 0 && v != shown) {
      shown = v;
      SendMessageW(g_bar, TBM_SETPOS, TRUE, v > 0 ? std::lround(v * 2) : kMax);
      g_pic.mask(v);
      InvalidateRect(h, &g_at, FALSE);
      // share of a square outside the circle
      double R = v / 100, cut = R <= 0
                                    ? 0
                                    : 1 - (R <= 1 ? 3.14159265 * R * R / 4
                                                  : std::sqrt(R * R - 1) + R * R * (3.14159265 / 4 - std::acos(1 / R)));
      wchar_t t[100];
      if (v > 0)
        swprintf(t, 100,
                 std::lround(v * 2) == 230 ? L"%.0f%% fewer pixels to draw\nSize %.0f, the default"
                                           : L"%.0f%% fewer pixels to draw\nSize %.0f",
                 cut * 100, v);
      else
        swprintf(t, 100, L"Off\nEverything is drawn");
      say(t);
      showRing(ov, o, v, k);
    }
    if (g_done && g_set < 0) DestroyWindow(h); // the size is with the driver, or written on the way out
    GdiFlush();                                // or the last things drawn wait in this thread
    Sleep(sys ? 10 : wait || g_set >= 0 ? 15 : 30);
  }
}
