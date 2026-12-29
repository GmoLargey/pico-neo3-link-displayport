// What all parts of the mirror window share: its settings, the log, names of files and the shapes of the picture.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <d3d10.h>
#include <d3dcompiler.h>
#include <dwmapi.h>
#include <dxgi1_3.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "cardtime.h"
#include "record.h"
#include "runtime.h"
#include "steady.h"
#pragma comment(lib, "d3d11")
#pragma comment(lib, "d3dcompiler")
#pragma comment(lib, "dwmapi")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "user32")
#pragma comment(lib, "windowscodecs")
#pragma comment(lib, "winmm")
using namespace steady;

enum { Wide, Square, Tall, Whole };

enum { kDone = WM_APP, kSaid, kRecord = 101, kPhoto, kFolder };

static std::atomic<int> g_shape{Wide}, g_steady{50}, g_view{80}, g_level{0}, g_eye{0}, g_game{100}, g_mic{100},
    g_stats{0}, g_w{1}, g_h{1};
static std::atomic<bool> g_stop{false}, g_small{false}, g_rec{false}, g_photo{false}, g_vr{false};
static std::atomic<double> g_since{0}; // g_since: when the recording began, 0 = none
static HWND g_win, g_bar;
static std::mutex g_mu;
static std::wstring g_said;
static std::wstring g_home;

static double now() { return Recorder::now(); }

static void say(const std::wstring &t) {
  {
    std::lock_guard<std::mutex> l(g_mu);
    g_said = t;
  }
  PostMessageW(g_win, kSaid, 0, 0);
}

static void note(const char *f, ...) {
  char b[400];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  SYSTEMTIME t;
  GetLocalTime(&t);
  static bool first = true;
  std::ofstream o(g_home + L"mirror.log", first ? std::ios::trunc : std::ios::app);
  first = false;
  char z[40];
  sprintf_s(z, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond);
  o << z << b << "\n";
}

// where, for a report: places in this program found on the stack, newest first (tools/build.sh keeps a map)
static LONG WINAPI crashed(EXCEPTION_POINTERS *e) {
  char b[700];
  auto base = (uintptr_t)GetModuleHandleW(0);
  auto nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
  const uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
  wchar_t mod[MAX_PATH] = L"?";
  HMODULE m = 0;
  if (GetModuleHandleExW(6, (LPCWSTR)e->ExceptionRecord->ExceptionAddress, &m)) GetModuleFileNameW(m, mod, MAX_PATH);
  const wchar_t *n_ = wcsrchr(mod, L'\\');
  int n = sprintf_s(b, "crashed, %08lX in %ls+%llx, from", e->ExceptionRecord->ExceptionCode, n_ ? n_ + 1 : mod,
                    (unsigned long long)((uintptr_t)e->ExceptionRecord->ExceptionAddress - (uintptr_t)m));
  auto s = (uintptr_t *)e->ContextRecord->Rsp;
  MEMORY_BASIC_INFORMATION r;
  VirtualQuery(s, &r, sizeof r);
  auto top = (uintptr_t *)((char *)r.BaseAddress + r.RegionSize);
  for (int k = 0; s < top && k < 24; s++)
    if (*s > base + 0x1000 && *s < end)
      n += sprintf_s(b + n, sizeof b - n, " %llx", (unsigned long long)(*s - base)), k++;
  note("%s", "");
  std::ofstream(g_home + L"mirror.log", std::ios::app) << b << "\n";
  return EXCEPTION_EXECUTE_HANDLER;
}

static std::wstring folder() {
  wchar_t e[MAX_PATH];
  std::wstring s;
  if (GetEnvironmentVariableW(L"N3LDP_VIDEOS", e, MAX_PATH))
    s = e;
  else {
    PWSTR p = 0;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, 0, &p))) s = std::wstring(p) + L"\\Neo 3 Link";
    CoTaskMemFree(p);
  }
  CreateDirectoryW(s.c_str(), 0);
  return s;
}

static std::wstring fileName(const wchar_t *ext) {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t b[80];
  swprintf(b, 80, L"\\Neo 3 Link %04d-%02d-%02d %02d-%02d-%02d%s", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
           t.wSecond, ext);
  return folder() + b;
}

static double aspect(int shape) { return shape == Wide ? 16. / 9 : shape == Tall ? 9. / 16 : 1; }

static std::atomic<double> g_edge{1.0724}; // tangent of the nearest edge of the game's picture
static std::atomic<double> g_round{1e9};   // tangent where the driver's hidden area begins

static void readRound(double t) { // from its settings, once a second
  static double next = 0;
  if (t < next) return;
  next = t + 1;
  std::ifstream f(g_home + L"n3ldp.ini");
  std::string l;
  double v = 0;
  while (std::getline(f, l))
    if (l.rfind("hiddenAreaSize", 0) == 0)
      if (auto e = l.find('='); e != l.npos) v = atof(l.c_str() + e + 1);
  g_round = v > 0 && v < 141 ? std::max(v, 80.) / 100 * 1.0724 : 1e9;
}

static View viewOf(int shape, int degrees, const Tangents &g) {
  if (shape == Whole) return {(g.r - g.l) / 2, (g.b - g.t) / 2};
  double k = std::tan(degrees / 2. * kDeg);
  return fit(g, {shape == Tall ? k * 9 / 16 : k, shape == Wide ? k * 9 / 16 : k});
}

// with a straight horizon or a hidden area it is narrower
static int shownView() {
  if (g_shape == Whole) return g_view;
  Tangents g;
  g.round = g_round;
  const View f = viewOf(g_shape, g_view, g), v = g_level ? hold(g_edge, f) : f;
  return (int)std::lround(2 * std::atan(std::max(v.x, v.y)) / kDeg);
}

static void sizeOf(int shape, UINT &w, UINT &h) {
  w = shape == Wide ? 1920 : shape == Tall ? 1080 : 1440;
  h = shape == Wide ? 1080 : shape == Tall ? 1920 : 1440;
}
