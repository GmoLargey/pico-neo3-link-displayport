// The mirror's two windows: the picture, and the bar with its controls. The bar belongs to the picture's window and
// sticks to its lower edge.
#pragma once

enum Kind { Shapes, Steady, Angle, Level, Eye, Stats, Game, Mic, Photo, Record, Items };

static constexpr int kWide[Items] = {232, 160, 150, 128, 88, 104, 150, 150, 70, 106};

static struct {
  RECT r[Items], graph;
  int rows = 1, over = -1, drag = -1;
  HFONT font, bold;
  std::wstring line;
  double until = 0;
} B;

static bool g_full = false, g_hide = false;
static RECT g_old;
static double g_moved = 0;
static POINT g_mouse{-1, -1};

static bool slider(int i) { return i == Steady || i == Angle || i == Game || i == Mic; }

static int px(int v) { return MulDiv(v, GetDpiForWindow(g_win), 96); }

// the whole picture leaves no room to turn
static bool dead(int i) { return g_shape == Whole && (i == Steady || i == Angle || i == Level); }

static int layout(int w) {
  int x = px(12), y = 0, row = px(46);
  B.rows = 1;
  int all = px(12);
  for (int n : kWide) all += px(n) + px(8);
  const bool two = all > w; // picture above, sound and recording below
  for (int i = 0; i < Items; i++) {
    int n = px(kWide[i]);
    if (x > px(12) && (x + n > w - px(8) || (two && i == Game))) x = px(12), y += row, B.rows++;
    B.r[i] = {x, y, x + n, y + row};
    x += n + px(8);
  }
  B.graph = {px(12), y + row, w - px(12), y + row + (g_stats ? px(58) : 0)};
  return B.graph.bottom + (B.until > now() || !B.line.empty() ? px(24) : 0);
}

static RECT frame() {
  RECT r;
  if (FAILED(DwmGetWindowAttribute(g_win, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(g_win, &r);
  return r;
}

static void place() {
  if (!g_bar) return;
  if (g_hide || IsIconic(g_win) || (g_full && now() - g_moved > 2.5 && B.drag < 0)) {
    ShowWindow(g_bar, SW_HIDE);
    return;
  }
  RECT f = frame(), a;
  MONITORINFO m{sizeof m};
  GetMonitorInfoW(MonitorFromWindow(g_win, MONITOR_DEFAULTTONEAREST), &m);
  int w = g_full ? std::min<int>(px(1130), f.right - f.left) : std::max<int>(f.right - f.left, px(300)), h = layout(w);
  a.left = g_full ? (f.left + f.right - w) / 2 : f.left;
  a.top = f.bottom;
  const LONG low = g_full ? m.rcMonitor.bottom - px(24) : m.rcWork.bottom;
  if (a.top + h > low) a.top = low - h; // no room below: over the picture's lower edge
  SetWindowPos(g_bar, 0, a.left, a.top, w, h, SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
  InvalidateRect(g_bar, 0, FALSE);
}

static void title() {
  SetWindowTextW(g_win, !g_vr         ? L"Neo 3 Link mirror - waiting for SteamVR"
                        : g_since > 0 ? L"Neo 3 Link mirror - recording"
                                      : L"Neo 3 Link mirror");
}

static void fit(RECT &r, int edge) { // the window keeps the picture's shape
  RECT c, o;
  GetWindowRect(g_win, &o);
  GetClientRect(g_win, &c);
  int dx = o.right - o.left - c.right, dy = o.bottom - o.top - c.bottom, w = r.right - r.left - dx,
      h = r.bottom - r.top - dy;
  w = std::max(w, 1);
  h = std::max(h, 1);
  double a = aspect(g_shape);
  const bool up = edge == WMSZ_TOP || edge == WMSZ_BOTTOM, side = edge == WMSZ_LEFT || edge == WMSZ_RIGHT;
  if (up || (!side && h * a > w))
    w = (int)std::lround(h * a);
  else
    h = (int)std::lround(w / a);
  const int least = 200;
  if (std::min(w, h) < least) {
    w = (int)std::lround(least * std::max(1., a));
    h = (int)std::lround(least * std::max(1., 1 / a));
  }
  if (edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT)
    r.left = r.right - w - dx;
  else
    r.right = r.left + w + dx;
  if (edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT)
    r.top = r.bottom - h - dy;
  else
    r.bottom = r.top + h + dy;
}

static void full(bool on) {
  if (on == g_full) return;
  g_full = on;
  g_moved = now();
  if (on) {
    GetWindowRect(g_win, &g_old);
    MONITORINFO m{sizeof m};
    GetMonitorInfoW(MonitorFromWindow(g_win, MONITOR_DEFAULTTONEAREST), &m);
    SetWindowLongW(g_win, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    auto &r = m.rcMonitor;
    SetWindowPos(g_win, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOZORDER);
  } else {
    SetWindowLongW(g_win, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    SetWindowPos(g_win, 0, g_old.left, g_old.top, g_old.right - g_old.left, g_old.bottom - g_old.top,
                 SWP_FRAMECHANGED | SWP_NOZORDER);
  }
  place();
}

static void reshape(int shape) { // the same area in the new shape
  if (g_since > 0 || g_rec || shape == g_shape) return;
  g_shape = shape;
  save();
  if (g_full) {
    InvalidateRect(g_bar, 0, FALSE);
    return;
  }
  RECT c, o;
  GetWindowRect(g_win, &o);
  GetClientRect(g_win, &c);
  double a = aspect(shape), n = std::sqrt((double)c.right * c.bottom);
  MONITORINFO m{sizeof m};
  GetMonitorInfoW(MonitorFromWindow(g_win, MONITOR_DEFAULTTONEAREST), &m);
  int dx = o.right - o.left - c.right, dy = o.bottom - o.top - c.bottom;
  double w = n * std::sqrt(a), h = n / std::sqrt(a),
         k = std::min({1., (m.rcWork.bottom - m.rcWork.top - dy - px(150)) / h,
                       (m.rcWork.right - m.rcWork.left - dx - px(20)) / w});
  int W = (int)std::lround(w * k) + dx, H = (int)std::lround(h * k) + dy,
      X = std::clamp<int>(o.left, m.rcWork.left, std::max<int>(m.rcWork.left, m.rcWork.right - W)),
      Y = std::clamp<int>(o.top, m.rcWork.top, std::max<int>(m.rcWork.top, m.rcWork.bottom - H - px(100)));
  ShowWindow(g_win, SW_SHOWNORMAL);
  SetWindowPos(g_win, 0, X, Y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
  place();
}

static void record() {
  if (!g_vr) {
    say(L"Start SteamVR first");
    return;
  }
  g_rec = !g_rec;
  if (!g_rec) say(L"Saving...");
  InvalidateRect(g_bar, 0, FALSE);
}

static void slide(int i, int x) { // the default is easy to hit again
  RECT &r = B.r[i];
  double k = std::clamp((double)(x - r.left) / (r.right - r.left), 0., 1.);
  auto snap = [](double v, std::initializer_list<int> to, double near_) {
    for (int s : to)
      if (std::fabs(v - s) <= near_) return s;
    return (int)std::lround(v);
  };
  if (i == Steady)
    g_steady = snap(k * 100, {0, 50, 100}, 4);
  else if (i == Game)
    g_game = snap(k * 100, {0, 50, 100}, 4);
  else if (i == Mic)
    g_mic = snap(k * 200, {0, 100, 200}, 8);
  else
    g_view = snap(40 + k * 50, {80}, 1.6);
  InvalidateRect(g_bar, 0, FALSE);
}

static int hit(POINT p) {
  for (int i = 0; i < Items; i++)
    if (PtInRect(&B.r[i], p) && !dead(i)) return i;
  return -1;
}

static void press(int i, POINT p) {
  if (i == Shapes) reshape(std::clamp<int>((p.x - B.r[0].left) * 4 / (B.r[0].right - B.r[0].left), 0, 3));
  if (i == Level) g_level = !g_level;
  if (i == Eye) g_eye = !g_eye;
  if (i == Stats) g_stats = !g_stats, place();
  if (i == Photo) {
    if (g_vr)
      g_photo = true;
    else
      say(L"Start SteamVR first");
  }
  if (i == Record) record();
  if (i == Level || i == Eye || i == Stats) save();
  InvalidateRect(g_bar, 0, FALSE);
}

static void paint(HDC dc, RECT c) {
  // the main window's
  const COLORREF back = 0x29220F, card = 0x52482B, green = 0xA5C935, light = 0xF3F2EA, soft = 0xBAB49D, dim = 0x7B735B,
                 red = 0x4B4BE8;
  auto box = [&](RECT r, COLORREF f) {
    HBRUSH b = CreateSolidBrush(f);
    HPEN p = CreatePen(PS_SOLID, 1, f);
    auto ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, px(8), px(8));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
  };
  auto text = [&](const wchar_t *t, RECT r, COLORREF f, UINT how, bool bold = false) {
    SelectObject(dc, bold ? B.bold : B.font);
    SetTextColor(dc, f);
    DrawTextW(dc, t, -1, &r, how | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  };
  HBRUSH b = CreateSolidBrush(back);
  FillRect(dc, &c, b);
  DeleteObject(b);
  SetBkMode(dc, TRANSPARENT);
  for (int i = 0; i < Items; i++) {
    RECT r = B.r[i];
    InflateRect(&r, 0, -px(8));
    const bool off = dead(i);
    if (i == Shapes) {
      box(r, card);
      static const wchar_t *n[] = {L"Wide", L"Square", L"Tall", L"Whole"};
      int w = (r.right - r.left) / 4;
      for (int k = 0; k < 4; k++) {
        RECT q{r.left + k * w, r.top, k == 3 ? r.right : r.left + (k + 1) * w, r.bottom};
        if (g_shape == k) box(q, green);
        text(n[k], q, g_shape == k ? 0x1F2506 : g_rec ? dim : light, DT_CENTER, g_shape == k);
      }
    } else if (slider(i)) {
      static const wchar_t *n[] = {L"Steady", L"View", L"Game", L"Mic"};
      const wchar_t *name = n[i == Steady ? 0 : i == Angle ? 1 : i == Game ? 2 : 3];
      const int v = i == Steady ? (int)g_steady : i == Angle ? shownView() : i == Game ? (int)g_game : (int)g_mic;
      const double at = i == Angle ? (v - 40) / 50. : i == Mic ? v / 200. : v / 100.;
      wchar_t t[40];
      if (off)
        wcscpy_s(t, name);
      else if (i == Angle)
        swprintf(t, 40, L"%s  %d\u00B0", name, v);
      else if (v)
        swprintf(t, 40, i == Steady ? L"%s  %d %%" : L"%s volume  %d %%", name, v);
      else
        swprintf(t, 40, L"%s  off", name);
      RECT q = r;
      q.bottom = q.top + px(17);
      q.top -= px(1);
      text(t, q, off ? dim : light, DT_LEFT);
      int y = r.bottom - px(6), h = px(2), k = off ? 0 : r.left + (int)((r.right - r.left - px(12)) * at) + px(6);
      box({r.left, y - h, r.right, y + h}, card);
      if (off) continue;
      const int loud = i == Game ? g_heard[0] * v / 100 : i == Mic ? g_heard[1] * v / 100 : 0;
      const bool ear = (i == Game || i == Mic) && g_since > 0;
      box({r.left, y - h, k, y + h}, ear ? 0x7A9A4A : green);
      // while recording: how loud it is
      if (ear && loud > 50) {
        double db = std::clamp(1 + 20 * std::log10(loud / 32767.) / 50, 0., 1.);
        box({r.left, y - h, r.left + std::max(px(4), (int)((r.right - r.left) * db)), y + h},
            loud > 30000 ? red : light);
      }
      HBRUSH g = CreateSolidBrush(B.over == i || B.drag == i ? light : green);
      auto o = SelectObject(dc, g), p = SelectObject(dc, GetStockObject(NULL_PEN));
      Ellipse(dc, k - px(6), y - px(6), k + px(7), y + px(7));
      SelectObject(dc, o);
      SelectObject(dc, p);
      DeleteObject(g);
    } else {
      const bool lit = (i == Level && g_level && !off) || (i == Stats && g_stats) || (i == Record && g_rec);
      wchar_t t[40];
      if (i == Record && g_since > 0) {
        int s = (int)(now() - g_since);
        swprintf(t, 40, L"\u25A0  %d:%02d", s / 60, s % 60);
      } else
        wcscpy_s(t, i == Level   ? L"Straight horizon"
                    : i == Eye   ? (g_eye ? L"Right eye" : L"Left eye")
                    : i == Stats ? L"Frame time"
                    : i == Photo ? L"Photo"
                    : g_rec      ? L"\u25A0"
                                 : L"\u25CF  Record");
      box(r, i == Record ? red : lit ? green : card);
      text(t, r, off ? dim : lit && i != Record ? 0x1F2506 : light, DT_CENTER, lit || i == Record);
      if (B.over == i && !off) {
        HPEN p = CreatePen(PS_SOLID, 1, light);
        auto op = SelectObject(dc, p), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, r.left, r.top, r.right, r.bottom, px(8), px(8));
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(p);
      }
    }
  }
  if (g_stats) { // the last 240 pictures as SteamVR measured them, against the time there is for one
    RECT r = B.graph;
    r.bottom -= px(8);
    std::lock_guard<std::mutex> l(g_load.mu);
    const int mid = std::min<int>(r.left + px(330), r.left + (r.right - r.left) * 6 / 10);
    wchar_t t[120];
    const bool on = g_load.fps > 0;
    RECT a{r.left, r.top, mid, r.top + px(24)}, b2{r.left, r.top + px(24), mid, r.bottom};
    if (on && g_load.whole < 0)
      wcscpy_s(t, L"Graphics  not measured");
    else if (on)
      swprintf(t, 120, g_load.blind ? L"Graphics  about %.0f of %.1f ms" : L"Graphics  %.1f of %.1f ms", g_load.whole,
               g_load.budget);
    else
      wcscpy_s(t, L"No game running");
    text(t, a,
         !on || g_load.whole < 0               ? soft
         : g_load.whole > g_load.budget        ? red
         : g_load.whole > g_load.budget * .85f ? 0x4BB8F2
                                               : green,
         DT_LEFT, true);
    if (on) {
      swprintf(t, 120, L"%.0f fps    Processor %.1f ms    Dropped %d", g_load.fps, g_load.cpu, g_load.dropped);
      text(t, b2, soft, DT_LEFT | DT_END_ELLIPSIS);
    }
    RECT g{mid + px(8), r.top, r.right, r.bottom};
    box(g, 0x352B17);
    const double full_ = g_load.budget * 2, w = (double)(g.right - g.left) / Load::kN;
    const int H = g.bottom - g.top;
    HBRUSH col[3] = {CreateSolidBrush(green), CreateSolidBrush(0x4BB8F2), CreateSolidBrush(red)};
    for (int i = 0; i < Load::kN; i++) {
      int q = (g_load.at + i) % Load::kN;
      float v = g_load.ms[q];
      if (v <= 0) continue;
      int h = std::max(1, (int)(H * std::min(1., v / full_)));
      RECT z{g.left + (int)(i * w), g.bottom - h,
             std::max<LONG>(g.left + (int)((i + 1) * w), g.left + (int)(i * w) + 1), g.bottom};
      FillRect(dc, &z, col[g_load.lost[q] || v > g_load.budget ? 2 : v > g_load.budget * .85f ? 1 : 0]);
    }
    HBRUSH lb = CreateSolidBrush(soft);
    RECT z{g.left, g.bottom - H / 2, g.right, g.bottom - H / 2 + 1};
    FillRect(dc, &z, lb);
    DeleteObject(lb);
    for (auto k : col) DeleteObject(k);
  }
  if (!B.line.empty()) {
    RECT r{px(12), c.bottom - px(26), c.right - px(12), c.bottom - px(4)};
    text(B.line.c_str(), r, soft, DT_LEFT | DT_END_ELLIPSIS);
  }
}

static LRESULT CALLBACK barProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
  if (m == WM_PAINT) {
    PAINTSTRUCT s;
    HDC dc = BeginPaint(h, &s);
    RECT c;
    GetClientRect(h, &c);
    HDC a = CreateCompatibleDC(dc);
    HBITMAP b = CreateCompatibleBitmap(dc, c.right, c.bottom);
    auto o = SelectObject(a, b);
    paint(a, c);
    BitBlt(dc, 0, 0, c.right, c.bottom, a, 0, 0, SRCCOPY);
    SelectObject(a, o);
    DeleteObject(b);
    DeleteDC(a);
    EndPaint(h, &s);
    return 0;
  }
  if (m == WM_ERASEBKGND) return 1;
  if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
  if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) {
    int i = hit(p);
    if (i >= 0 && slider(i))
      B.drag = i, SetCapture(h), slide(i, p.x);
    else if (i >= 0)
      press(i, p);
    else if (!B.line.empty() && p.y > B.graph.bottom && B.line.find(L"saved") != std::wstring::npos)
      SendMessageW(g_win, WM_COMMAND, kFolder, 0);
    return 0;
  }
  if (m == WM_MOUSEMOVE) {
    g_moved = now();
    if (B.drag >= 0) slide(B.drag, p.x);
    int i = hit(p);
    if (i != B.over) {
      B.over = i;
      InvalidateRect(h, 0, FALSE);
      TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
      TrackMouseEvent(&t);
    }
    return 0;
  }
  if (m == WM_MOUSELEAVE) {
    B.over = -1;
    InvalidateRect(h, 0, FALSE);
  }
  if (m == WM_LBUTTONUP && B.drag >= 0) {
    B.drag = -1;
    ReleaseCapture();
    save();
    InvalidateRect(h, 0, FALSE);
  }
  if (m == WM_SETCURSOR) {
    POINT q;
    GetCursorPos(&q);
    ScreenToClient(h, &q);
    SetCursor(LoadCursor(0, hit(q) >= 0 ? IDC_HAND : IDC_ARROW));
    return TRUE;
  }
  return DefWindowProcW(h, m, w, l);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  // the picture's thread finishes the video first
  if (m == WM_CLOSE) {
    g_rec = false;
    g_stop = true;
    ShowWindow(g_bar, SW_HIDE);
    if (g_since > 0 || B.line == L"Saving...") SetWindowTextW(h, L"Neo 3 Link mirror - saving the video");
    return 0;
  }
  if (m == kDone) {
    DestroyWindow(h);
    return 0;
  }
  if (m == WM_DESTROY) {
    PostQuitMessage(0);
    return 0;
  }
  // Windows shuts down: save what there is
  if (m == WM_QUERYENDSESSION && g_since > 0) {
    g_rec = false;
    for (int i = 0; i < 60 && B.line.find(L"saved") == std::wstring::npos; i++) {
      Sleep(50);
      std::lock_guard<std::mutex> k(g_mu);
      if (g_said.find(L"saved") != std::wstring::npos) break;
    }
    return TRUE;
  }
  if (m == kSaid) {
    std::wstring s;
    {
      std::lock_guard<std::mutex> k(g_mu);
      s = g_said;
    }
    if (s.find(L"saved") != std::wstring::npos && s.find(L"couldn't") == std::wstring::npos)
      s += L" in Videos > Neo 3 Link. Click here to open the folder.";
    if (s == L"Recording")
      s = g_game > 0 && g_mic > 0 ? L"Recording, with the sound of this PC and your microphone."
          : g_game > 0            ? L"Recording, with the sound of this PC. The microphone is off."
          : g_mic > 0             ? L"Recording, with your microphone. The sound of this PC is off."
                                  : L"Recording without sound.";
    B.line = s;
    B.until = now() + 12;
    title();
    place();
    return 0;
  }
  if (m == WM_TIMER) {
    if (!B.line.empty() && now() > B.until) B.line.clear(), place();
    if (g_since > 0 || g_rec || g_stats) InvalidateRect(g_bar, 0, FALSE);
    if (g_full && now() - g_moved > 2.5 && IsWindowVisible(g_bar)) place();
    return 0;
  }
  if (m == WM_SIZE) {
    g_small = w == SIZE_MINIMIZED;
    if (w != SIZE_MINIMIZED) g_w = std::max<int>(LOWORD(l), 1), g_h = std::max<int>(HIWORD(l), 1);
    place();
  }
  if (m == WM_WINDOWPOSCHANGED) {
    LRESULT r = DefWindowProcW(h, m, w, l);
    place();
    return r;
  }
  if (m == WM_SIZING) {
    fit(*(RECT *)l, (int)w);
    return TRUE;
  }
  if (m == WM_MOUSEMOVE && g_full) {
    POINT p;
    GetCursorPos(&p);
    if (p.x != g_mouse.x || p.y != g_mouse.y) {
      g_mouse = p;
      bool show_ = !IsWindowVisible(g_bar);
      g_moved = now();
      if (show_) place();
    }
  }
  if (m == WM_SETCURSOR && g_full && LOWORD(l) == HTCLIENT && !IsWindowVisible(g_bar)) {
    SetCursor(0);
    return TRUE;
  }
  if (m == WM_LBUTTONDBLCLK) full(!g_full);
  if (m == WM_RBUTTONUP) {
    g_hide = !g_hide;
    g_moved = now();
    place();
  }
  if (m == WM_KEYDOWN) {
    if (w == VK_ESCAPE) full(false);
    if (w == VK_F11) full(!g_full);
    if (w == 'R') record();
    if (w == 'P' && g_vr) g_photo = true;
  }
  if (m == WM_COMMAND) {
    if (LOWORD(w) == kRecord) record();
    if (LOWORD(w) == kPhoto) g_photo = true;
    if (LOWORD(w) == kFolder) ShellExecuteW(0, L"open", folder().c_str(), 0, 0, SW_SHOWNORMAL);
  }
  if (m == WM_DPICHANGED) {
    RECT &r = *(RECT *)l;
    SetWindowPos(h, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
  }
  return DefWindowProcW(h, m, w, l);
}

static void openWindows(HINSTANCE in) {
  WNDCLASSW c{};
  c.style = CS_DBLCLKS;
  c.lpfnWndProc = proc;
  c.hInstance = in;
  c.hCursor = LoadCursor(0, IDC_ARROW);
  c.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
  c.lpszClassName = L"n3ldp_mirror";
  RegisterClassW(&c);
  c.lpfnWndProc = barProc;
  c.hbrBackground = 0;
  c.lpszClassName = L"n3ldp_mirror_bar";
  RegisterClassW(&c);
  int dpi = GetDpiForSystem();
  auto p = [dpi](double v) { return MulDiv((int)v, dpi, 96); };
  double a = aspect(g_shape), w = 1080 * std::sqrt(a / (16. / 9)), h = w / a;
  RECT r{0, 0, p(w), p(h)};
  AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
  RECT k;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &k, 0);
  int H = r.bottom - r.top, W = r.right - r.left, y = std::max<int>(k.top, k.top + (k.bottom - k.top - H - p(80)) / 3);
  g_win = CreateWindowW(L"n3ldp_mirror", L"Neo 3 Link mirror - waiting for SteamVR", WS_OVERLAPPEDWINDOW,
                        std::max<int>(k.left, (k.left + k.right - W) / 2), y, W, H, 0, 0, in, 0);
  BOOL dark = TRUE;
  DwmSetWindowAttribute(g_win, 20, &dark, sizeof dark);
  B.font = CreateFontW(-px(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  B.bold =
      CreateFontW(-px(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  g_bar = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"n3ldp_mirror_bar", L"Neo 3 Link mirror controls",
                          WS_POPUP, 0, 0, 10, 10, g_win, 0, in, 0);
  ShowWindow(g_win, SW_SHOW);
  place();
  SetTimer(g_win, 1, 100, 0);
}
