// "Adjust hidden area": shows in the headset, over any game, which part of the picture the driver's hiddenAreaSize setting leaves undrawn,
// and changes it with a slider here or with the controllers in VR (both grips held, right stick up or down; the driver does that part).
// The dark surround with its green ring is a SteamVR overlay fixed to the head, so it follows the size at once. The driver saves the size.
#define NOMINMAX
#include "runtime.h"
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "comctl32")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
static HWND g_text, g_bar; static double g_set = -1; // value picked with the slider, to be sent
static constexpr int kMin = 160, kMax = 282; // the slider counts half percents; at its right end nothing is hidden
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
  if (m == WM_HSCROLL && (HWND)l == g_bar) { int v = (int)SendMessageW(g_bar, TBM_GETPOS, 0, 0); g_set = v >= kMax ? 0 : v / 2.0; }
  return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE in, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HMODULE vr = LoadLibraryW(runtimeDir().c_str()); if (!vr) { MessageBoxW(0, L"SteamVR was not found.", L"Adjust hidden area", MB_ICONERROR); return 1; }
  auto init = (uint32_t(*)(int *, int, const char *))GetProcAddress(vr, "VR_InitInternal2"); auto down = (void (*)())GetProcAddress(vr, "VR_ShutdownInternal"); auto get = (void *(*)(const char *, int *))GetProcAddress(vr, "VR_GetGenericInterface");
  INITCOMMONCONTROLSEX ic{sizeof ic, ICC_BAR_CLASSES}; InitCommonControlsEx(&ic);
  WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = in; c.hCursor = LoadCursor(0, IDC_ARROW); c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); c.lpszClassName = L"n3ldp_hidden"; RegisterClassW(&c);
  int d = GetDpiForSystem(); auto px = [d](int v) { return MulDiv(v, d, 96); }; RECT r{0, 0, px(520), px(330)}; DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; AdjustWindowRectExForDpi(&r, style, FALSE, 0, d);
  HWND h = CreateWindowW(c.lpszClassName, L"Neo 3 Link - Adjust hidden area", style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, 0, 0, in, 0);
  HFONT f = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), big = CreateFontW(-px(20), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  HWND help = CreateWindowW(L"STATIC", L"Put the headset on as you wear it in games and look straight ahead.\n\nHold both grips and push the right stick down until you just see a green ring, then up until it is gone. Look around with your eyes to be sure. Or drag the slider here.\n\n"
                            L"It is saved by itself. Close this window when you are done, and restart a running game so it uses the new size. Look at frame times only after that: showing the ring takes graphics time itself.", WS_CHILD | WS_VISIBLE, px(20), px(112), px(480), px(205), h, 0, in, 0);
  g_text = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, px(20), px(16), px(480), px(30), h, 0, in, 0);
  g_bar = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_NOTICKS | TBS_HORZ, px(12), px(58), px(496), px(36), h, 0, in, 0);
  SendMessageW(g_bar, TBM_SETRANGE, TRUE, MAKELPARAM(kMin, kMax)); SendMessageW(g_bar, TBM_SETPAGESIZE, 0, 4); SendMessageW(help, WM_SETFONT, (WPARAM)f, 1); SendMessageW(g_text, WM_SETFONT, (WPARAM)big, 1);
  ShowWindow(h, SW_SHOW); SetFocus(g_bar);

  void **sys = 0, **ov = 0, **dbg = 0; uint64_t o = 0; ULONGLONG next = 0; float k = 1.07f, shown = -1; std::wstring said; int e = 0; constexpr float kHole = 0.5f, kFar = 50; constexpr uint32_t N = 1024;
  auto say = [&](const std::wstring &t) { if (t != said) said = t, SetWindowTextW(g_text, t.c_str()); };
  auto drop = [&] { if (o) ((int (*)(uint64_t))ov[2])(o); o = 0; if (sys) down(); sys = ov = dbg = 0; shown = -1; next = GetTickCount64() + 2000; };
  for (MSG m;;) {
    while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) { drop(); return 0; } if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    if (!sys && GetTickCount64() > next) {
      next = GetTickCount64() + 2000; init(&e, 3, 0); // Background: attaches to a running SteamVR, never starts one
      if (!e) {
        sys = (void **)get("FnTable:IVRSystem_022", &e); ov = (void **)get("FnTable:IVROverlay_026", &e); dbg = (void **)get("FnTable:IVRDebug_001", &e);
        if (!sys || !ov || !dbg) { sys = 0; down(); }
        else {
          float t[4]; ((void (*)(int, float *, float *, float *, float *))sys[2])(0, t, t + 1, t + 2, t + 3); if (t[1] > 0.3f) k = t[1];
          if (((int (*)(const char *, const char *, uint64_t *))ov[1])("n3ldp.hidden_area", "Neo 3 Link hidden area", &o)) o = 0;
          else { // black with a round hole of half the width, and a green ring where the black begins: black alone cannot be told from a dark sky
            std::vector<uint32_t> p((size_t)N * N); for (uint32_t y = 0; y < N; y++) for (uint32_t x = 0; x < N; x++) { float q = std::hypot(x + .5f - N / 2, y + .5f - N / 2) - N / 2 * kHole; p[(size_t)y * N + x] = (uint32_t)(255 * std::clamp(q + .5f, 0.f, 1.f)) << 24 | (q < 10 ? 0xFF00 : 0); }
            float at[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -kFar}; // far away: the same place for both eyes
            ((int (*)(uint64_t, uint32_t))ov[19])(o, 1000); ((int (*)(uint64_t, uint32_t, float *))ov[34])(o, 0, at); ((int (*)(uint64_t, void *, uint32_t, uint32_t, uint32_t))ov[62])(o, p.data(), N, N, 4);
          }
        }
      }
    }
    if (sys) { uint8_t ev[128]; while (((bool (*)(void *, uint32_t))sys[29])(ev, 64)) if (*(uint32_t *)ev == 700) { ((void (*)())sys[43])(); drop(); next = GetTickCount64() + 8000; break; } }
    if (!sys) say(L"Waiting for SteamVR. Start it now.");
    else {
      char q[40] = "hidden_area", a[64] = ""; if (g_set >= 0) snprintf(q, sizeof q, "hidden_area %.1f", g_set), g_set = -1;
      ((uint32_t(*)(uint32_t, const char *, char *, uint32_t))dbg[3])(0, q, a, sizeof a);
      if (!a[0]) say(L"This needs the new Neo 3 Link driver.");
      else {
        float v = (float)atof(a);
        if (v != shown) {
          shown = v; SendMessageW(g_bar, TBM_SETPOS, TRUE, v > 0 ? std::lround(v * 2) : kMax);
          double R = v / 100, cut = R <= 0 ? 0 : 1 - (R <= 1 ? 3.14159265 * R * R / 4 : std::sqrt(R * R - 1) + R * R * (3.14159265 / 4 - std::acos(1 / R))); // share of a square outside the circle
          wchar_t t[100]; if (v > 0) swprintf(t, 100, L"Size %.0f   -   %.0f%% fewer pixels to draw", v, cut * 100); else swprintf(t, 100, L"Off   -   everything is drawn"); say(t);
          if (o) { if (v > 0) { ((int (*)(uint64_t, float))ov[21])(o, 2 * v / 100 * k * kFar / kHole); ((int (*)(uint64_t))ov[43])(o); } else ((int (*)(uint64_t))ov[44])(o); }
        }
      }
    }
    Sleep(sys ? 10 : 50);
  }
}
