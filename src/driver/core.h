// Pure logic: maths, clock sync, packet decoding, optics, configuration. No SteamVR, no I/O.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "../common/n3ldp_protocol.h"
#include "predictor_table.h"
#include "predictor_ctl_table.h"

namespace n3l {
struct V3 {
  double x = 0, y = 0, z = 0;
};

inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }

inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

inline V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }

inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline double len(V3 a) { return std::sqrt(dot(a, a)); }

inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Q {
  double w = 1, x = 0, y = 0, z = 0;
};

inline Q operator*(Q a, Q b) {
  return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}

inline Q conj(Q a) { return {a.w, -a.x, -a.y, -a.z}; }

inline Q normalized(Q a) {
  double n = std::sqrt(a.w * a.w + a.x * a.x + a.y * a.y + a.z * a.z);
  return n > 1e-9 ? Q{a.w / n, a.x / n, a.y / n, a.z / n} : Q{};
}

inline V3 rotate(Q q, V3 v) {
  V3 u{q.x, q.y, q.z}, t = cross(u, v) * 2;
  return v + t * q.w + cross(u, t);
}

inline V3 rotvec(Q q) { // rotation vector (axis * angle, shortest way)
  if (q.w < 0) q = {-q.w, -q.x, -q.y, -q.z};
  V3 v{q.x, q.y, q.z};
  double s = len(v);
  return s < 1e-12 ? v * 2 : v * (2 * std::atan2(s, q.w) / s);
}

inline Q fromRotvec(V3 r) {
  double a = len(r);
  if (a < 1e-12) return {};
  V3 u = r * (std::sin(a / 2) / a);
  return {std::cos(a / 2), u.x, u.y, u.z};
}

struct Pose {
  Q q;
  V3 p, v, w; /* w: angular velocity in the device's own frame */
};

// Maps headset timestamps to PC time. Every packet arrives after its pose was sampled plus a varying
// delay; the smallest (arrival - timestamp) over the last few seconds is the clock offset plus the
// fixed part of the delay, so scheduling and USB jitter no longer leaks into the pose times.
class ClockSync {
  static constexpr int N = 16;
  static constexpr double kBucket = 0.25;
  double min_[N];
  double start_ = 0;
  int cur_ = 0, bad_ = 0;
  bool init_ = false;

  void reset(double d, double now) {
    std::fill(min_, min_ + N, 1e300);
    min_[0] = d;
    cur_ = 0;
    start_ = now;
    bad_ = 0;
    init_ = true;
  }

public:
  double offset() const { return *std::min_element(min_, min_ + N); }

  bool ready() const { return init_; }

  double add(double headset, double now) { // both in seconds; returns the pose time on the PC clock
    double d = now - headset;
    if (!init_) reset(d, now);
    double o = offset();
    // headset rebooted
    if (d < o - 0.05 || d > o + 0.5) {
      if (++bad_ >= 10 || now - start_ > 2) reset(d, now);
    } else {
      bad_ = 0;
      if (now - start_ > kBucket * N) reset(d, now);
      while (now - start_ > kBucket) {
        start_ += kBucket;
        cur_ = (cur_ + 1) % N;
        min_[cur_] = 1e300;
      }
      min_[cur_] = std::min(min_[cur_], d);
    }
    return headset + offset();
  }
};

// The headset stamps its packets with more than one clock: the head's poses carry the tracking service's time, the
// controllers' the system's monotonic one. They agree after a restart and part by seconds later (4.3 s, then 9.7 s on
// 2026-12-23), so every packet type is matched by itself. Never in the future and never older than 100 ms, whatever
// happens: SteamVR holds back a button press dated in the future until then.
struct LinkClock {
  ClockSync s[8];

  double add(int type, double headset, double now) { return std::clamp(s[type & 7].add(headset, now), now - 0.1, now); }
};

// PICO gives the turning speed of the head in the head's own axes and that of the controllers in the room's (measured
// in every recording). SteamVR wants the device's own axes for both.
inline V3 worldToBody(Q q, V3 w) { return rotate(conj(q), w); }

// Rigid attachment: the pose of a point fixed to the device at (offset, rot) in its own frame.
inline Pose attach(const Pose &a, Q rot, V3 offset) {
  Pose o;
  o.q = a.q * rot;
  V3 arm = rotate(o.q, offset);
  o.p = a.p + arm;
  o.v = a.v + cross(rotate(a.q, a.w), arm);
  o.w = rotate(conj(rot), a.w);
  return o;
}

// Games know where a hand is by where it holds a Touch controller. Our handle lies elsewhere from the tracked point, so
// what SteamVR gets is moved until handle, grip button and trigger lie where Touch has them; the model's zero point
// moved by the same (tools/gen_controller.py), so it is drawn where the real one is. Left hand; x mirrored for the
// right.
inline const double kTouchTurn = -11 * 3.14159265358979 / 180;
inline constexpr V3 kTouchMove{0.0065, -0.040, 0.025};

inline void holdLikeTouch(Q &rot, V3 &offset, double m) {
  Q g{std::cos(kTouchTurn / 2), std::sin(kTouchTurn / 2), 0, 0};
  rot = rot * conj(g);
  offset = rotate(g, offset) - V3{kTouchMove.x * m, kTouchMove.y, kTouchMove.z};
}

// Oculus' own software counts a Touch controller's position from its handle, SteamVR from a point 5 cm in front of it
// and turned by 40 degrees. Games with Oculus' OpenVR code correct that; numbers as in its OVRManager. Left hand.
inline const double kOculusTurn = -40 * 3.14159265358979 / 180;
inline constexpr V3 kOculusMove{0.0075, -0.005, 0.0525};

// for games that forget to: from SteamVR's point to Oculus' one
inline void holdLikeOculus(Q &rot, V3 &offset, double m) {
  Q g{std::cos(kOculusTurn / 2), std::sin(kOculusTurn / 2), 0, 0};
  rot = rot * g;
  offset = rotate(conj(g), offset + V3{kOculusMove.x * m, kOculusMove.y, kOculusMove.z});
}

// Aircar stores a middle of its own when a flight starts and adds it to SteamVR's, and its button for "Reset camera"
// (A) does nothing in SteamVR. So SteamVR recentres when A starts the flight, which leaves nothing to add, and again
// whenever A is held. Presses in the game's menu must not: once the menu button has been used, only holding counts.
struct RecentreButton {
  double since = 0, until = 0;
  bool down = false, done = false, menuUsed = false;

  // from the right controller's packets; true as long as SteamVR should see its recentre button pressed
  bool step(bool on, bool a, bool menu, double now) {
    if (!on) {
      *this = {};
      down = a; // held over from before
      done = a;
      return false;
    }
    menuUsed |= menu;
    if (a && !down) since = now, done = false;
    down = a;
    if (a && !done && (!menuUsed || now - since > 0.5)) done = true, until = now + 0.15;
    return now < until;
  }
};

// Does one of the names in `list` (split by |) end this path? "Folder/game.exe", upper and lower case alike
inline bool namesProgram(const std::string &list, const std::string &path) {
  auto plain = [](std::string s) {
    for (char &c : s) c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return s;
  };
  const std::string p = "/" + plain(path);
  std::stringstream all(plain(list));
  for (std::string n; std::getline(all, n, '|');) {
    const size_t a = n.find_first_not_of(" /"), b = n.find_last_not_of(' ');
    if (a == std::string::npos) continue;
    n = "/" + n.substr(a, b - a + 1);
    if (p.size() >= n.size() && !p.compare(p.size() - n.size(), n.size(), n)) return true;
  }
  return false;
}

// Where a game draws a hand is its own affair, so each can have a correction: the hand moved by t and turned by r, in
// its own axes. Counted for the left hand, the right one is its mirror image.
struct HandFit {
  Q r;
  V3 t{};

  static HandFit from(const double (&n)[6]) { // mm and degrees (rotation vector)
    constexpr double d = 3.14159265358979 / 180;
    return {fromRotvec({n[3] * d, n[4] * d, n[5] * d}), {n[0] / 1000, n[1] / 1000, n[2] / 1000}};
  }

  std::string text() const {
    const V3 a = rotvec(r) * (180 / 3.14159265358979);
    char b[120];
    snprintf(b, sizeof b, "%.1f %.1f %.1f %.1f %.1f %.1f", t.x * 1000, t.y * 1000, t.z * 1000, a.x, a.y, a.z);
    return b;
  }

  HandFit forHand(int h) const { return h ? HandFit{{r.w, r.x, -r.y, -r.z}, {-t.x, t.y, t.z}} : *this; }

  void apply(Q &rot, V3 &offset) const { // on top of a placement as attach() takes it
    rot = rot * r;
    offset = rotate(conj(r), offset + t);
  }

  // what brings a hand that is at `hand` to where it was `drawn`
  static HandFit between(const Pose &hand, const Pose &drawn) {
    return {conj(hand.q) * drawn.q, rotate(conj(hand.q), drawn.p - hand.p)};
  }
};

// Corrections the driver brings. Foosball VR: its glove holds 35 mm behind the wand's zero point, the fist on our
// controller is 102 mm behind it, and the glove points along the wand (its finger bones, 2026-12-29)
inline const char *const kHandFits = "Foosball VR/FoosballVR.exe: 25 -7.5 58 -45 0 0";

// "Folder/game.exe: x y z rx ry rz | ...". False if the game is not in the list or its numbers make no sense
inline bool handFitFor(const std::string &list, const std::string &path, HandFit &f) {
  std::stringstream all(list);
  for (std::string e; std::getline(all, e, '|');) {
    const size_t c = e.rfind(':');
    if (c == std::string::npos || !namesProgram(e.substr(0, c), path)) continue;
    std::stringstream v(e.substr(c + 1));
    double n[6];
    for (double &x : n)
      if (!(v >> x) || !(std::fabs(x) <= 1000)) return false;
    f = HandFit::from(n);
    return true;
  }
  return false;
}

// the list with this game's entry put in or changed
inline std::string withHandFit(const std::string &list, const std::string &program, const HandFit &f) {
  std::stringstream all(list);
  std::string r;
  for (std::string e; std::getline(all, e, '|');) {
    const size_t c = e.rfind(':'), a = e.find_first_not_of(' '), b = e.find_last_not_of(' ');
    if (c == std::string::npos || namesProgram(e.substr(0, c), program)) continue;
    r += e.substr(a, b - a + 1) + " | ";
  }
  return r + program + ": " + f.text();
}

// how such a list names a game: from Steam's folder of games on, else folder and program
inline std::string programName(std::string path) {
  for (char &c : path)
    if (c == '\\') c = '/';
  const std::string common = "/steamapps/common/";
  if (const size_t a = path.rfind(common); a != std::string::npos) return path.substr(a + common.size());
  const size_t e = path.rfind('/'), d = e == std::string::npos || !e ? std::string::npos : path.rfind('/', e - 1);
  return d == std::string::npos ? path : path.substr(d + 1);
}

struct Keys {
  uint8_t buttons = 0, touch = 0;
  float x = 0, y = 0, trigger = 0, grip = 0;
};

// PICO's boundary as at most `most` straight walls, corners first (Douglas-Peucker on a closed line). `off`: how far a
// left out point lies from its wall, in metres
inline std::vector<std::pair<float, float>> fewerWalls(const std::vector<std::pair<float, float>> &p, size_t most,
                                                       float *off = nullptr) {
  if (off) *off = 0;
  const size_t n = p.size();
  if (n <= most || most < 3) return p;
  std::vector<size_t> keep{0};
  {
    size_t f = 0;
    float b = -1;
    for (size_t i = 0; i < n; i++)
      if (float d = std::hypot(p[i].first - p[0].first, p[i].second - p[0].second); d > b) b = d, f = i;
    if (!f) return p;
    keep.push_back(f);
  }
  for (;;) { // the point farthest from its wall becomes a corner
    size_t at = 0, who = 0;
    float worst = -1;
    for (size_t k = 0; k < keep.size(); k++) {
      const size_t a = keep[k], b = k + 1 < keep.size() ? keep[k + 1] : n;
      const auto &A = p[a], &B = p[b % n];
      const float x = B.first - A.first, y = B.second - A.second, l = x * x + y * y;
      for (size_t i = a + 1; i < b; i++) {
        float u = p[i].first - A.first, v = p[i].second - A.second,
              t = l > 0 ? std::clamp((u * x + v * y) / l, 0.f, 1.f) : 0;
        if (float d = std::hypot(u - t * x, v - t * y); d > worst) worst = d, at = k, who = i;
      }
    }
    if (worst < .01f || keep.size() >= most) {
      if (off) *off = std::max(worst, 0.f);
      break;
    }
    keep.insert(keep.begin() + at + 1, who);
  }
  // SteamVR's upright lines stand where two walls meet: a long straight side without any would be hard to see
  for (size_t k = 0; k < keep.size() && keep.size() < most;) {
    const size_t a = keep[k], b = k + 1 < keep.size() ? keep[k + 1] : n;
    if (b - a > 1 && std::hypot(p[b % n].first - p[a].first, p[b % n].second - p[a].second) > .31f)
      keep.insert(keep.begin() + k + 1, (a + b) / 2);
    else
      k++;
  }
  std::vector<std::pair<float, float>> q;
  for (size_t i : keep) q.push_back(p[i]);
  return q;
}

inline float stick(uint8_t v, float dead) { // 0..255, centre 128; radial shape is left to SteamVR
  float f = std::clamp((v - 128) / 127.f, -1.f, 1.f);
  return std::fabs(f) < dead ? 0.f : f;
}

inline Keys decodeKeys(const n3l_keys &k, float dead) {
  Keys o;
  o.buttons = k.buttons;
  o.touch = k.touch;
  o.x = stick(k.stick_h, dead);
  o.y = stick(k.stick_v, dead);
  o.trigger = k.trigger / 255.f;
  o.grip = k.grip / 255.f;
  return o;
}

// A thumb rest sensor can stay on with nobody touching it (seen on a real right controller from one minute to the
// next). One thumb cannot rest there and hold the stick, so both at once for `limit` seconds means the sensor is stuck.
// It is trusted again once it has let go.
struct StuckRest {
  bool stuck = false;
  double both = 0, off = 0;

  uint8_t filter(uint8_t touch, double now, double limit) {
    bool rest = touch & N3L_TCH_THUMBREST;
    if (!rest || !(touch & N3L_TCH_STICK))
      both = 0;
    else if (!both)
      both = now;
    if (rest)
      off = 0;
    else if (!off)
      off = now;
    if (limit <= 0 || (stuck && off && now - off > 0.25))
      stuck = false; // a stuck sensor drops out for 0.04 s now and then
    else if (both && now - both >= limit)
      stuck = true;
    return stuck ? (uint8_t)(touch & ~N3L_TCH_THUMBREST) : touch;
  }
};

inline Pose fromWire(const n3l_pose &s) {
  return {normalized({s.q[0], s.q[1], s.q[2], s.q[3]}),
          {s.p[0], s.p[1], s.p[2]},
          {s.v[0], s.v[1], s.v[2]},
          {s.w[0], s.w[1], s.w[2]}};
}

// PICO's own packets (types 0..2), used when the headset helper is not running.
struct Stock {
  int type = 0, state = 0;
  uint8_t battery = 0;
  Pose pose;
  n3l_keys keys{};
  double t = 0;
};

inline Stock decodeStock(const uint8_t *b) {
  auto f = [&](int o) {
    float v;
    std::memcpy(&v, b + o, 4);
    return (double)v;
  };
  auto s = [&](int o) { return (double)(int16_t)(b[o] << 8 | b[o + 1]); };
  Stock r;
  r.battery = b[0];
  r.type = b[1] >> 5;
  r.state = b[1] & 31;
  r.pose.q = normalized({f(14), f(2), f(6), f(10)});
  r.pose.p = {f(18), f(22), f(26)};
  r.pose.v = {s(30) / 1000, s(32) / 1000, s(34) / 1000};
  r.pose.w = {s(42) / 100, s(44) / 100, s(46) / 100};
  int64_t t = 0;
  for (int i = 0; i < 8; i++) t = t << 8 | b[54 + i];
  r.t = t * 1e-9;
  uint8_t a = b[48], c = b[49];
  r.keys.buttons = (uint8_t)((a & 0x10 ? N3L_BTN_HOME : 0) | (a & 0x20 ? N3L_BTN_APP : 0) | (a & 1 ? N3L_BTN_GRIP : 0) |
                             (c & 1 ? N3L_BTN_AX : 0) | (c & 4 ? N3L_BTN_BY : 0) | (c & 0x10 ? N3L_BTN_STICK : 0) |
                             (c & 0x40 ? N3L_BTN_TRIGGER : 0));
  r.keys.stick_v = b[50];
  r.keys.stick_h = b[51];
  r.keys.trigger = b[52];
  r.keys.grip = b[53];
  // This stream has no touch data. Imply what must be true: a deflected or pressed control is touched.
  r.keys.touch =
      (uint8_t)((r.keys.buttons & N3L_BTN_AX ? N3L_TCH_AX : 0) | (r.keys.buttons & N3L_BTN_BY ? N3L_TCH_BY : 0) |
                (b[52] ? N3L_TCH_TRIGGER : 0) | (b[50] != 128 || b[51] != 128 || (c & 0x10) ? N3L_TCH_STICK : 0));
  return r;
}

// Lens model of the Neo 3 (panel 3664x1920 mounted portrait, both eyes on it). u,v run over one
// eye's viewport on the panel; the result is where to sample that eye's rendered image.
struct Lens { // PICO's own values; the ones in use come from distortion.ini
  double k[11] = {1.0,      0.346444, 0.548571, 0.012183, 0.321964, 0.80845,
                  1.781837, 0.000025, 0.725699, 0.739226, 0.752608},
         colour[6] = {-0.002894, -0.007057, 0.0062, 0.01459, -0.007586, 0.01529}, perTan = 0.040326;
};

// one step of the red and blue sliders: 0.025 % at the edge of the view, about a quarter of a pixel of the panel.
// Towards the middle it fades like CHROMATIC_ABERRATION_1 and _3
constexpr double kFringeStep = 0.0005;

struct Optics {
  float ipd = 0.0635f, axis[4] = {0, 0, 0, 0};
  Lens lens;
  float fringe[2] = {0, 0}; /* red, blue: on top of the lens profile, in steps */
};

inline double lensPoly(const double *k, double r) { // r = squared tangent of the view angle at the panel
  double s = 0;
  for (int i = 10; i >= 0; i--) s = s * r + k[i];
  return s;
}

constexpr double kImageTan = 1.07; // tangent of the half field of view that the rendered image spans

inline void distort(const Optics &o, int eye, float u, float v, float rgb[3][2]) {
  double shift = o.ipd <= 0.060f ? 0.0415412113 : o.ipd > 0.065f ? -0.0498494543 : 0;
  double x = 0.5 + 3664 * 0.5 / 1920 * ((1.0 - v) - 0.5), y = 1.0 - u; // the panel is mounted a quarter turn round
  x += (2.0 * o.axis[eye * 2] / 120.362 + (eye ? shift : -shift)) * 0.969858;
  y -= o.axis[eye * 2 + 1] / 63.07 * 0.969858;
  const double k = 1920 * 0.5 * 0.120362 / 3664 / o.lens.perTan;
  double X = (2 * x - 1) * k, Y = (1 - 2 * y) * k, r = X * X + Y * Y, q = std::sqrt(r), g = lensPoly(o.lens.k, r);
  const double *c6 = o.lens.colour;
  double s[3] = {(1 + c6[0] + (c6[1] + o.fringe[0] * kFringeStep) * r + c6[4] * q) * g, g,
                 (1 + c6[2] + (c6[3] + o.fringe[1] * kFringeStep) * r + c6[5] * q) * g};
  for (int c = 0; c < 3; c++) {
    rgb[c][0] = (float)(0.5 * (1 + X * s[c] / kImageTan));
    rgb[c][1] = (float)(0.5 * (1 + Y * s[c] / kImageTan));
  }
}

// SteamVR's prism correction for people with double vision: what glasses with a prism do, as an equal turn of
// everything one eye sees. In dioptres (1 moves the picture by 1 cm at 1 m), as SteamVR saves them: base in and base
// down are positive. A picture moves away from the prism's base: base in moves it outwards, base down moves it up. Done
// in the lens mesh, which SteamVR asks for once, so it costs nothing while playing; at the side the picture moves away
// from, the edge of the view stays black.
struct Prism {
  double side = 0, down = 0;

  bool on() const { return side != 0 || down != 0; }
};

constexpr double kPrismMax = 10; // the end of SteamVR's own sliders

inline double prismLimit(double d) { return std::isfinite(d) ? std::clamp(d, -kPrismMax, kPrismMax) : 0; }

// where the picture is sampled: from there turned back, against the way it has to move
inline void prism(Prism p, int eye, float rgb[3][2]) {
  if (!p.on()) return;
  const double a = std::atan(prismLimit(p.side) / 100) * (eye ? -1 : 1),
               b = std::atan(prismLimit(p.down) / 100); // to the right, down
  for (int c = 0; c < 3; c++) {
    const double x = (rgb[c][0] * 2 - 1) * kImageTan, y = (rgb[c][1] * 2 - 1) * kImageTan,
                 x1 = x * std::cos(a) + std::sin(a), z1 = std::cos(a) - x * std::sin(a);
    const double y2 = y * std::cos(b) + z1 * std::sin(b), z2 = std::max(z1 * std::cos(b) - y * std::sin(b), 0.05);
    rgb[c][0] = (float)(0.5 * (1 + x1 / z2 / kImageTan));
    rgb[c][1] = (float)(0.5 * (1 + y2 / z2 / kImageTan));
  }
}

// The part of each eye's picture outside a circle, which games may leave undrawn (SteamVR's "hidden area mesh"). size:
// radius of the circle in half widths of the picture: 1 touches the edges, 1.414 the corners. type 0: triangles over
// the hidden part, 1: over the visible part, 2: outline of the visible part. The picture runs from 0 to 1 both ways.
// Empty if nothing is hidden.
constexpr double kMaskMin = 0.8, kMaskOff = 1.41;

struct V2 {
  float x, y;
};

inline std::vector<V2> hiddenArea(int type, double size) {
  std::vector<V2> out;
  if (!(size > 0) || size >= kMaskOff) return out;
  constexpr double kPi = 3.14159265358979;
  size = std::max(size, kMaskMin);
  constexpr int N = 128, E = N / 8;
  V2 in[N + 1], edge[N + 1];
  // One eighth of the turn, mirrored to all: with a point exactly where the circle leaves the picture's edge, and one
  // on the corner.
  const double cross = size > 1 ? std::acos(1 / size) : 0;
  const int at = size > 1 ? std::clamp((int)std::lround(cross / (kPi / 4) * E), 1, E - 1) : 0;
  auto eighth = [&](int j) { return at && j <= at ? cross * j / at : cross + (kPi / 4 - cross) * (j - at) / (E - at); };
  for (int i = 0; i <= N; i++) {
    int j = i % (2 * E);
    double a = kPi / 2 * (i / (2 * E)) + (j <= E ? eighth(j) : kPi / 2 - eighth(2 * E - j)), x = std::cos(a),
           y = std::sin(a), q = 1 / std::max(std::fabs(x), std::fabs(y));
    // the straight pieces stay outside the circle
    double r = std::min(size / std::cos((kPi / 4 - cross) / (E - at) / 2), q);
    in[i] = {(float)(0.5 + 0.5 * r * x), (float)(0.5 + 0.5 * r * y)};
    edge[i] = {(float)(0.5 + 0.5 * q * x), (float)(0.5 + 0.5 * q * y)};
  }
  auto same = [](V2 a, V2 b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) < 1e-6f; };
  for (int i = 0; i < N; i++) {
    if (type == 2)
      out.push_back(in[i]);
    else if (type == 1)
      out.insert(out.end(), {{0.5f, 0.5f}, in[i], in[i + 1]});
    else {
      if (!same(in[i], edge[i])) out.insert(out.end(), {in[i], edge[i], edge[i + 1]});
      if (!same(in[i + 1], edge[i + 1])) out.insert(out.end(), {in[i], edge[i + 1], in[i + 1]});
    }
  }
  return out;
}

inline double area(const std::vector<V2> &t) {
  double s = 0;
  for (size_t i = 0; i + 2 < t.size(); i += 3)
    s += std::fabs((t[i + 1].x - t[i].x) * (double)(t[i + 2].y - t[i].y) -
                   (t[i + 2].x - t[i].x) * (double)(t[i + 1].y - t[i].y)) /
         2;
  return s;
}

// PICO's head position is for one point of the headset, its linear velocity for another (the motion sensor, about 8 cm
// away; measured with src/tests/lever.py). Used as it is, every turn of the head makes SteamVR predict a sideways
// movement that never happens. This gives the velocity of the point the position is for. sensor: that offset in the
// headset's own axes.
inline V3 velocityAtHead(const Pose &s, V3 sensor) { return s.v + rotate(s.q, cross(s.w, sensor)) * -1; }

// PICO's own packets round the head's turning speed to 0.01 rad/s, and HeadPredictor magnifies those steps: a still
// head trembled twice as much as with the helper (src/tests/head_still.cpp). Their directions are exact, so the speed
// is taken from how far the head turned between two packets, smoothed over 5 ms and never further from the reported
// speed than the rounding explains. t: the headset's own time stamp.
struct FineTurn {
  double t = -1;
  Q q;
  V3 w;
  bool live = false;

  V3 push(double now, Q o, V3 said) {
    const double dt = now - t;
    if (t >= 0 && dt >= 0 && dt <= 0.001) return live ? w : said; // the same packet again
    V3 r = said;
    if (t >= 0 && dt > 0.002 && dt < 0.012) {
      const V3 m = rotvec(conj(q) * o) * (1 / dt), a = live ? w + (m - w) * (1 - std::exp(-dt / 0.005)) : m;
      constexpr double e = 0.005; // half a step
      r = {std::clamp(a.x, said.x - e, said.x + e), std::clamp(a.y, said.y - e, said.y + e),
           std::clamp(a.z, said.z - e, said.z + e)};
      live = true;
    } else
      live = false; // start, or a gap
    t = now;
    q = o;
    return w = r;
  }
};

// Where will the head be in a few hundredths of a second? SteamVR draws every frame for that moment and assumes a
// steady turn. In a quick shake of the head (6 per second) that leaves about half of the movement in the picture
// whatever the panel latency is set to, because the head turns round in the meantime. This looks at the speeds of the
// last 60 ms instead, with weights learned by src/tests/fir.py. push() every sample, then ahead() gives the pose that
// far in the future; SteamVR only has to cover the small rest.
struct HeadPredictor {
  V3 w[kTaps], v[kTaps];
  int n = 0;
  double t = -1; // newest first; w in the head's own axes, v in the room's

  void push(double now, V3 wb, V3 vr) {
    double dt = now - t;
    if (n && dt <= 0.001) return;
    int k = n ? (int)std::lround(dt / 0.005) : 0;
    k = std::max(k, 1);
    // start, or a gap: as if it had always moved like this
    if (!n || dt > 0.03 || dt < 0) {
      for (int i = 0; i < kTaps; i++) w[i] = wb, v[i] = vr;
      n = 1;
      t = now;
      return;
    }
    V3 w0 = w[0], v0 = v[0];
    for (int j = 1; j <= k; j++) { // a lost packet is filled in between its neighbours
      for (int i = kTaps - 1; i > 0; i--) w[i] = w[i - 1], v[i] = v[i - 1];
      double f = (double)j / k;
      w[0] = w0 * (1 - f) + wb * f;
      v[0] = v0 * (1 - f) + vr * f;
    }
    t = now;
    n++;
  }

  static V3 mix(const V3 *h, const float (*c)[kTaps], int r, double f) {
    V3 o{};
    for (int i = 0; i < kTaps; i++) o = o + h[i] * (c[r][i] * (1 - f) + c[r + 1][i] * f);
    return o;
  }

  Pose ahead(const Pose &s, double sec) const {
    double x = std::clamp(sec / 0.005 - kFirst, 0.0, kRows - 1.001);
    int r = (int)x;
    double f = x - r;
    sec = (x + kFirst) * 0.005;
    Pose o;
    V3 a = mix(w, kTurn, r, f) * sec;
    double l = len(a), h = l > 1e-9 ? std::sin(l / 2) / l : 0.5;
    o.q = normalized(s.q * Q{std::cos(l / 2), a.x * h, a.y * h, a.z * h});
    o.p = s.p + mix(v, kTurn, r, f) * sec;
    o.w = mix(w, kSpeed, r, f);
    o.v = mix(v, kSpeed, r, f);
    return o;
  }

  // The weights are made for quick movement. With the head at rest they magnify the tracking's noise, more the further
  // ahead: a headset without root on a desk is tracked to 0.13 arcmin, the picture 25 ms ahead trembled by 0.9 and a
  // window 45 ms ahead by 2.2. So a slow head (its fastest in the last 60 ms counts) simply carries on with the speed
  // it has, and the weights come in between 3 and 11 degrees a second. No averages: those lag behind a pulse or a jaw.
  // Measured with src/tests/head_gentle.cpp and head_desk.cpp.
  static double gate(double x, double lo, double hi) {
    const double k = std::clamp((x - lo) / (hi - lo), 0.0, 1.0);
    return k * k * (3 - 2 * k);
  }

  Pose gentle(const Pose &s, double sec) const {
    sec = reach(sec);
    Pose o = ahead(s, sec);
    double tw = 0, tv = 0;
    for (int i = 0; i < kTaps; i++) tw = std::max(tw, len(w[i])), tv = std::max(tv, len(v[i]));
    const double kw = gate(tw, 0.05, 0.2), kv = std::max(kw, gate(tv, 0.015, 0.06));
    if (kw >= 1) return o;
    const V3 turn = rotvec(conj(s.q) * o.q), move = o.p - s.p, turn0 = s.w * sec, move0 = s.v * sec;
    o.q = normalized(s.q * fromRotvec(turn0 + (turn - turn0) * kw));
    o.p = s.p + move0 + (move - move0) * kv;
    o.w = s.w + (o.w - s.w) * kw;
    o.v = s.v + (o.v - s.v) * kv;
    return o;
  }

  static double reach(double sec) { return std::clamp(sec, kFirst * 0.005, (kFirst + kRows - 1.001) * 0.005); }
};

// Only with calmRecordings = 1. Games ask SteamVR for the head 45 to 85 ms ahead, and their windows and recordings show
// that picture uncorrected. SteamVR covers the time after HeadPredictor's pose with the speed that comes with it, whose
// noise trembles there, so small changes of the speed are smoothed (src/tests/head_far.cpp). NOT for the headset: its
// last correction asks for a moment BEFORE that pose. Going back with the predictor's own speed takes the predictor's
// noise out again, going back with a smoothed one does not: 14 ms ahead a still head jumped by 1.22 arcmin a frame
// instead of 0.29 (beta 9 and 10, src/tests/head_jumps.cpp).
struct CalmSpeed {
  static constexpr double kTime = 0.1, kTurn = 0.3, kMove = 0.15;
  V3 w, v;
  double t = -1;

  void push(double now, Pose &s) {
    const double dt = now - t;
    if (t >= 0 && dt >= 0 && dt <= 0.05) {
      auto step = [&](V3 &o, V3 n, double full) {
        o = o + (n - o) * std::min(std::max(1 - std::exp(-dt / kTime), len(n - o) / full), 1.0);
      };
      if (dt > 0.001) step(w, s.w, kTurn), step(v, s.v, kMove), t = now; // else the same packet again
    } else
      w = s.w, v = s.v, t = now;
    s.w = w;
    s.v = v;
  }
};

// While a controller vibrates, the headset stops updating its speed: only the cameras' corrections come through (about
// 26 a second), then it jumps to the right value. Direction and turning speed stay fresh. A hand mostly turns about the
// wrist, and that part of the speed follows from the turning (three quarters of all changes in real play), so the
// frozen speed is carried on with it. The motor also shakes the turning speed itself, which a laser pointer shows, so
// in calm movement that is smoothed a little. Measured and tuned with src/tests/ctl_frozen.cpp on real play.
struct FrozenSpeed {
  static constexpr V3 kLever{
      0.061, 0.057, -0.143}; // from the wrist to the tracked point, left hand, own axes; the right hand is mirrored
  static constexpr double
      kForget = 0.08,
      kSlow = 0.05, kSmooth = 0.015,
      kLong = 0.15; // position error fades; a fast arm slows down in a hit; turning; nothing real is frozen longer
  bool any = false;
  int same = 0;
  double t = 0, since = 0, hot = -1;
  Q q;
  V3 v, wrist, turn0, off,
      w; // v: as reported last; wrist: the part that does not come from turning; off: what the position missed

  // speeds in room axes, as the headset sends them. buzzing: the driver has a vibration running, or just had
  void fix(int hand, double now, bool buzzing, Pose &s) {
    double dt = any ? now - t : 0;
    if (dt < 0 || dt > 0.05) any = false, dt = 0;
    V3 r{hand ? -kLever.x : kLever.x, kLever.y, kLever.z}, turn = cross(s.w, rotate(s.q, r)), said = s.v;
    bool held = any && said.x == v.x && said.y == v.y && said.z == v.z,
         moved = s.q.w != q.w || s.q.x != q.x || s.q.y != q.y || s.q.z != q.z;
    if (!held)
      same = 0, wrist = said - turn, turn0 = turn, since = now;
    else if (moved)
      same++;
    double fast = len(said);
    if (buzzing && same && fast > 0 && now - since < kLong && len(s.w) < 40) {
      s.v = wrist * std::exp(-(now - since) / kSlow * std::clamp(fast - 0.5, 0.0, 1.0)) + turn;
      if (same > 1) hot = now;
    }
    off = (off + (s.v - said) * dt) * std::exp(-dt / kForget);
    s.p = s.p + off;
    w = any && now - hot < 0.03
            ? w + (s.w - w) * std::max(std::clamp((len(s.w) - 1) / 3, 0.0, 1.0), 1 - std::exp(-dt / kSmooth))
            : s.w;
    s.w = w;
    any = true;
    t = now;
    q = s.q;
    v = said;
  }
};

// The same for a controller in the hand, whose position matters too. Its reported speed runs behind the position, so
// the steps the position really made are used as well. Everything in room axes. Weights learned by src/tests/fir_ctl.py
// from real swings.
struct ControllerPredictor {
  struct Sample {
    double t;
    V3 p, v, w;
  } s[32];

  int n = 0;                 // newest first
  double topV = 0, topW = 0; // recent top speeds, fading: a swing is slow for a moment whenever it turns round

  static double rise(double x, double a, double b) {
    x = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return x * x * (3 - 2 * x);
  }

  double quick() const { return std::max(rise(topV, 0.2, 0.8), rise(topW, 1, 4)); } // 0 slow and careful .. 1 swinging

  void push(double t, V3 p, V3 v, V3 wRoom) {
    if (n) {
      double dt = t - s[0].t;
      if (dt >= 0 && dt <= 0.001) return;
      if (dt < 0 || dt > 0.03 || len(p - s[0].p - (v + s[0].v) * (dt / 2)) > 0.05)
        n = 0; // a gap, or tracking was lost and found: start afresh
    }
    double fade = n ? std::exp((s[0].t - t) / 0.25) : 0;
    topV = std::max(len(v), topV * fade);
    topW = std::max(len(wRoom), topW * fade);
    n = std::min(n + 1, 32);
    for (int i = n - 1; i > 0; i--) s[i] = s[i - 1];
    s[0] = {t, p, v, wRoom};
  }

  // The headset corrects a controller's pose 26.6 times a second, in small steps (its cameras; the motion sensor fills
  // in between). Drawn at 90 Hz that looks like a controller running at another frame rate. So the pose is carried
  // along with the reported speed and pulled towards the measured one with the time constant tau. Off in quick movement
  // and for big corrections. Call after push() with the same pose.
  double calmT = -1;
  V3 calmP;
  Q calmQ;

  // sensitivity: 2 lets go of the smoothing at half the speed, 0.5 at twice the speed.
  void calm(Pose &q, double t, double tau, double sensitivity = 1) {
    if (n < 2 || tau <= 0 || calmT != s[1].t) {
      if (t != calmT || tau <= 0) {
        calmP = q.p;
        calmQ = q.q;
        calmT = s[0].t;
      }
    } else {
      double dt = s[0].t - s[1].t, k = 1 - std::exp(-dt / tau),
             fast = std::max(rise(topV * sensitivity, 0.2, 0.8), rise(topW * sensitivity, 1, 4));
      auto pull = [&](double much) { return k + (1 - k) * std::max(fast, much); };
      V3 p = calmP + (s[0].v + s[1].v) * (dt / 2), e = q.p - p;
      calmP = p + e * pull(rise(len(e), 0.01, 0.03));
      Q o = normalized(fromRotvec((s[0].w + s[1].w) * (dt / 2)) * calmQ);
      V3 r = rotvec(q.q * conj(o));
      calmQ = normalized(fromRotvec(r * pull(rise(len(r), 0.05, 0.15))) * o);
      calmT = s[0].t;
    }
    q.p = calmP;
    q.q = calmQ;
  }

  Sample at(double t) const {
    for (int i = 1; i < n; i++)
      if (s[i].t <= t) {
        double f = std::min(1.0, (t - s[i].t) / (s[i - 1].t - s[i].t));
        auto m = [f](V3 a, V3 b) { return a * (1 - f) + b * f; };
        return {t, m(s[i].p, s[i - 1].p), m(s[i].v, s[i - 1].v), m(s[i].w, s[i - 1].w)};
      }
    Sample o = s[n - 1];
    o.p = o.p + o.v * (t - o.t);
    o.t = t;
    return o; // before the first sample: as if it had always moved like this
  }

  Pose ahead(const Pose &now, double sec) const { // in and out: turning speed in the controller's own axes
    double x = std::clamp(sec / 0.01 - 1, 0.0, kCtrlRows - 1.001);
    int r = (int)x;
    double f = x - r;
    sec = (x + 1) * 0.01;
    Sample h[kCtrlTaps];
    for (int i = 0; i < kCtrlTaps; i++) h[i] = at(s[0].t - i * 0.01);
    auto w = [&](auto &c, int i) { return c[r][i] * (1 - f) + c[r + 1][i] * f; };
    V3 move{}, speed{}, turn{}, turnSpeed{};
    for (int i = 0; i < kCtrlTaps; i++) {
      move = move + h[i].v * w(kCtrlMove, i);
      speed = speed + h[i].v * w(kCtrlSpeed, i);
      turn = turn + h[i].w * w(kCtrlTurn, i);
      turnSpeed = turnSpeed + h[i].w * w(kCtrlTurnSpeed, i);
      if (i + 1 < kCtrlTaps) {
        V3 step = (h[i].p - h[i + 1].p) * 100;
        move = move + step * w(kCtrlMove, kCtrlTaps + i);
        speed = speed + step * w(kCtrlSpeed, kCtrlTaps + i);
      }
    }
    // in slow movement the position steps are mostly noise, the reported speed alone is steadier
    double a = rise(topV, 0.2, 0.8);
    move = s[0].v * (1 - a) + move * a;
    speed = s[0].v * (1 - a) + speed * a;
    Pose o;
    o.p = now.p + move * sec;
    o.v = speed;
    o.q = normalized(fromRotvec(turn * sec) * now.q);
    o.w = worldToBody(o.q, turnSpeed);
    return o;
  }

  static double reach(double sec) { return std::clamp(sec, 0.01, (kCtrlRows - 0.001) * 0.01); }
};

// A pulse that is cut short is felt less, so the weakest strength rises, to twice its value at most.
inline double hapticWeakest(double weakest, double shortest, double longest) {
  return longest > 0 && longest < shortest ? weakest * std::min(2.0, shortest / longest) : weakest;
}

// Strength for the motor. Weak requests are lifted to the weakest one that can be felt, but never above what the user
// has set, so 0 is off.
inline float hapticAmp(float asked, double gain, double weakest) {
  return asked > 0 && gain > 0 ? (float)std::clamp(std::max(asked * gain, std::min(weakest, gain)), 0.0, 1.0) : 0.f;
}

// One controller's vibration. Games such as Beat Saber ask again every frame for what is left of a hit (130 ms, 119 ms,
// ... 8 ms). Taking each as a pulse of its own, at least minHapticMs long, buzzed on for 100 ms after every hit, and
// fast hits became one long buzz. So a hit is followed as one vibration: the shortest length counts from its start, it
// ends when the game says, and a new hit while the motor still runs is set apart by a short break. The motor is only
// told what changes. The running motor shakes the controller's motion sensor: 100 ms at any strength make the drawn
// controller tremble 2-3 times as much, 20 ms leave it as steady as none (measured, src/tests/buzz_live.py). So
// `longest` cuts ticks and hits short. A rumble the game keeps going, or a single one of over 0.25 s, stays whole.
struct HapticHand {
  struct Out {
    float seconds, strength;
  };

  double start = -1e9, asked = -1e9, end = -1e9, motorEnd = -1e9, onAt = 0, lim = 1e300, first = 0;
  float amp = 0, motorAmp = 0;
  bool steady = false, stop = false, on = false;

  void ask(double now, double sec, float a, double shortest, double gap, double longest = 0) {
    if (longest > 0) shortest = std::min(shortest, longest);
    if (a <= 0) { // the game stops it
      asked = now;
      if (end <= now) return;
      end = std::min(end, std::max(now, start + shortest));
      on = end > now;
      onAt = std::max(onAt, now);
      stop = !on && motorEnd > now;
      return;
    }
    double e = now + sec;
    bool jump = e > asked + 0.03,
         hit = now > asked + 0.025 || (jump && steady); // steady: it has been counting down to one end
    if (hit) {
      bool running = now < motorEnd + gap && now - start >= 0.06;
      start = onAt = now;
      steady = false;
      if (gap > 0 && running) {
        stop = now < motorEnd - 0.005;
        onAt = std::min(now, motorEnd) + gap;
      }
      bool cut = longest > 0 && sec <= 0.25;
      lim = cut ? onAt + longest : 1e300;
      first = e;
      if (cut) start = onAt;
      on = true;
      end = std::min(std::max(e, start + shortest), lim);
    } else {
      steady = !jump && (steady || std::fabs(e - asked) < 0.005);
      if (e > first + 0.02) lim = 1e300;
      end = std::min(std::max(e, start + shortest), lim);
      if (end > motorEnd + 0.005 || end < motorEnd - 0.015 || std::fabs(a - motorAmp) > 0.08f)
        on = true, onAt = std::max(onAt, now);
    }
    asked = e;
    amp = a;
  }

  double due() const { return stop ? 0 : on ? onAt : 1e300; } // when next() has something to send

  bool next(double now, Out &o) {
    if (stop) {
      stop = false;
      motorEnd = now;
      motorAmp = 0;
      o = {0.1f, 0};
      return true;
    }
    if (!on || now < onAt) return false;
    on = false;
    if (end - now < 0.005) return false;
    motorEnd = end;
    motorAmp = amp;
    o = {(float)(end - now), amp};
    return true;
  }
};

// The app's poses are in the headset's own room, the cable's may be shifted or turned against it (floor height, a view
// that was recentred). The head is in both, so it shows the difference: a turn about the vertical and a shift. Only a
// calm head counts, as the two are not from the same instant.
struct RoomMatch {
  bool ready = false;
  int off = 0;
  double yaw = 0, t = -1;
  V3 shift;

  static double wrap(double a) { return std::remainder(a, 6.283185307179586); }

  static Q turn(double a) { return {std::cos(a / 2), 0, std::sin(a / 2), 0}; }

  Pose apply(Pose s) const {
    Q r = turn(yaw);
    s.p = rotate(r, s.p) + shift;
    s.q = r * s.q;
    return s;
  }

  bool add(const Pose &app, const Pose &cable, double now) { // true if it jumped to a new place
    Q d = cable.q * conj(app.q);
    double y = wrap(2 * std::atan2(d.y, d.w));
    V3 m = cable.p - rotate(turn(y), app.p);
    bool away = !ready || std::fabs(wrap(y - yaw)) > 0.12 || len(cable.p - apply(app).p) > 0.12;
    if (away) {
      if (ready && ++off < 30) return false;
      bool was = ready;
      yaw = y;
      shift = m;
      t = now;
      off = 0;
      ready = true;
      return was || true;
    }
    off = 0;
    double k = 1 - std::exp(-std::clamp(now - t, 0.0, 0.1) / 1.0);
    t = now;
    yaw = wrap(yaw + wrap(y - yaw) * k);
    V3 e = cable.p - rotate(turn(yaw), app.p);
    shift = shift + (e - shift) * k;
    return false;
  }
};

// A joint of the tracked body: PICO gives no speeds, SteamVR needs them to draw it where it is now and not where it
// was.
struct BodyPoint {
  double t = -1;
  Pose s;

  Pose push(double now, V3 p, Q q) {
    double dt = now - t;
    if (t > 0 && dt <= 0.0005) return s;
    if (t < 0 || dt > 0.15 || len(p - s.p) > 0.5)
      s.v = s.w = {}; // start, a gap or a jump
    else {
      double k = 1 - std::exp(-dt / 0.04);
      V3 v = (p - s.p) * (1 / dt), w = rotvec(conj(s.q) * q) * (1 / dt);
      s.v = s.v + (v - s.v) * k;
      s.w = s.w + (w - s.w) * k;
    }
    s.p = p;
    s.q = q;
    t = now;
    return s;
  }
};

// n3ldp.ini: "key = value" lines, '#' or ';' comments, sections ignored.
struct Config {
  std::map<std::string, std::string> kv;

  static std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
  }

  void parse(const std::string &text) {
    kv.clear();
    for (size_t p = 0; p < text.size();) {
      size_t e = text.find('\n', p);
      if (e == std::string::npos) e = text.size();
      std::string l = trim(text.substr(p, e - p));
      p = e + 1;
      size_t q = l.find('=');
      if (l.empty() || l[0] == '#' || l[0] == ';' || l[0] == '[' || q == std::string::npos) continue;
      kv[trim(l.substr(0, q))] = trim(l.substr(q + 1));
    }
  }

  std::string str(const char *k, const char *d) const {
    auto i = kv.find(k);
    return i == kv.end() ? d : i->second;
  }

  double num(const char *k, double d) const {
    auto i = kv.find(k);
    if (i == kv.end()) return d;
    char *e;
    double v = std::strtod(i->second.c_str(), &e);
    return e == i->second.c_str() || !std::isfinite(v) ? d : v;
  }
};

// Sections of SteamVR's settings file with a field of view chosen for a game but without the format SteamVR needs to
// act on it.
inline std::string sectionAt(const std::string &t, size_t open) { // the name in front of a section's opening bracket
  const size_t e = t.rfind('"', open), b = e == std::string::npos || !e ? std::string::npos : t.rfind('"', e - 1);
  return b == std::string::npos ? "" : t.substr(b + 1, e - b - 1);
}

// Games whose "Use Legacy Reprojection Mode" is on
inline std::vector<std::string> legacyReprojection(const std::string &t) {
  std::vector<std::string> r;
  const std::string key = "\"disableAsync\"";
  for (size_t a = t.find(key); a != std::string::npos; a = t.find(key, a + 1)) {
    const size_t open = t.rfind('{', a), v = t.find_first_not_of(" \t\r\n:", a + key.size());
    if (open == std::string::npos || v == std::string::npos || t.compare(v, 4, "true")) continue;
    if (auto s = sectionAt(t, open); !s.empty()) r.push_back(s);
  }
  return r;
}

inline std::vector<std::string> fovWithoutFormat(const std::string &t) {
  std::vector<std::string> r;
  const std::string key = "\"fovScale\"";
  for (size_t a = t.find(key); a != std::string::npos; a = t.find(key, a + 1)) {
    const size_t open = t.rfind('{', a), close = t.find('}', a), colon = t.find(':', a);
    if (open == std::string::npos || close == std::string::npos || colon > close) continue;
    if (const size_t f = t.find("\"fovScaleFormat\"", open); f < close) continue;
    if (std::atoi(t.c_str() + colon + 1) == 100) continue;
    if (auto s = sectionAt(t, open); !s.empty()) r.push_back(s);
  }
  return r;
}

inline Lens lensFrom(const Config &c) { // the names used in the community's distortion.ini
  Lens l;
  for (int i = 0; i < 11; i++) l.k[i] = c.num(("DISTORTION_C10_K_" + std::to_string(i)).c_str(), l.k[i]);
  for (int i = 0; i < 6; i++) l.colour[i] = c.num(("CHROMATIC_ABERRATION_" + std::to_string(i)).c_str(), l.colour[i]);
  if (double m = c.num("METERS_PER_TAN_ANGLE_AT_CENTER", 0); m > 0.01 && m < 0.2) l.perTan = m;
  return l;
}
} // namespace n3l
