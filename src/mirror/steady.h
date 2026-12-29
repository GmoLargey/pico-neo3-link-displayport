// The steady camera of the mirror window. No SteamVR and no Windows in here, so src/tests/steady.cpp can check all of
// it. A game draws every picture for a head position guessed 45 to 85 ms ahead, and that guess trembles. In the headset
// SteamVR corrects it once more, in its mirror picture it does not. SteamVR does keep a record of each frame with
// exactly that head position, so the picture can be turned to where a calm camera would look.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace steady {
constexpr double kPi = 3.14159265358979, kDeg = kPi / 180;

struct V {
  double x = 0, y = 0, z = 0;
};

inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }

inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

inline V operator*(V a, double k) { return {a.x * k, a.y * k, a.z * k}; }

inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

inline double len(V a) { return std::sqrt(dot(a, a)); }

struct Q {
  double w = 1, x = 0, y = 0, z = 0;
};

inline Q operator*(Q a, Q b) {
  return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}

inline Q conj(Q q) { return {q.w, -q.x, -q.y, -q.z}; }

inline Q norm(Q q) {
  double n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  return {q.w / n, q.x / n, q.y / n, q.z / n};
}

inline V rot(Q q, V v) {
  V u{q.x, q.y, q.z}, t = cross(u, v) * 2;
  return v + t * q.w + cross(u, t);
}

// turn as axis times angle
inline V logq(Q q) {
  if (q.w < 0) q = {-q.w, -q.x, -q.y, -q.z};
  double s = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z), k = s < 1e-9 ? 2 : 2 * std::atan2(s, q.w) / s;
  return {q.x * k, q.y * k, q.z * k};
}

inline Q expq(V v) {
  double a = len(v), k = a < 1e-9 ? .5 : std::sin(a / 2) / a;
  return norm({std::cos(a / 2), v.x * k, v.y * k, v.z * k});
}

inline Q mix(Q a, Q b, double t) { return norm(expq(logq(b * conj(a)) * t) * a); }

inline Q fromAxes(V r, V u, V b) { // columns: right, up, back
  double m[3][3] = {{r.x, u.x, b.x}, {r.y, u.y, b.y}, {r.z, u.z, b.z}}, t = m[0][0] + m[1][1] + m[2][2];
  if (t > 0) {
    double s = std::sqrt(t + 1) * 2;
    return norm({s / 4, (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s});
  }
  int i = m[1][1] > m[0][0] ? 1 : 0;
  if (m[2][2] > m[i][i]) i = 2;
  int j = (i + 1) % 3, k = (i + 2) % 3;
  double s = std::sqrt(1 + m[i][i] - m[j][j] - m[k][k]) * 2, v[3];
  v[i] = s / 4;
  v[j] = (m[j][i] + m[i][j]) / s;
  v[k] = (m[k][i] + m[i][k]) / s;
  return norm({(m[k][j] - m[j][k]) / s, v[0], v[1], v[2]});
}

// SteamVR's 3x4
inline Q fromMatrix(const float *m) { return fromAxes({m[0], m[4], m[8]}, {m[1], m[5], m[9]}, {m[2], m[6], m[10]}); }

// of the game's picture; t is up and negative, as SteamVR gives them. round: with a hidden area games draw nothing
// outside this circle
struct Tangents {
  double l = -1.0724, r = 1.0724, t = -1.0724, b = 1.0724, round = 1e9;
};

// tangents of half the shown picture
struct View {
  double x = 1, y = 1;
};

// does the shown picture, turned by rel against the head, stay within what the game drew?
inline bool inside(const Tangents &g, View v, Q rel) {
  for (int i = 0; i < 8; i++) {
    static const double sx[] = {-1, 1, -1, 1, 0, 0, -1, 1}, sy[] = {-1, -1, 1, 1, -1, 1, 0, 0};
    V d = rot(rel, {sx[i] * v.x, sy[i] * v.y, -1});
    if (d.z > -.05) return false;
    double X = d.x / -d.z, Y = -d.y / -d.z;
    if (X < g.l * .997 || X > g.r * .997 || Y < g.t * .997 || Y > g.b * .997 || std::hypot(X, Y) > g.round * .997)
      return false;
  }
  return true;
}

// how far the camera may turn away from the head
inline double room(const Tangents &g, View v) {
  return std::max(
      0., std::min(std::atan(std::min(-g.l, g.r)) - std::atan(v.x), std::atan(std::min(-g.t, g.b)) - std::atan(v.y)));
}

inline Q level(Q h, double much = 1) { // the same direction with a level horizon; straight up or down there is none
  V f = rot(h, {0, 0, -1}), r = cross(f, {0, 1, 0});
  double s = len(r), k = std::clamp((s - .25) / .25, 0., 1.) * much;
  if (k <= 0) return h;
  r = r * (1 / s);
  return mix(h, fromAxes(r, cross(r, f), f * -1), k);
}

// the camera, or as far from `from` towards it as the game's picture allows
inline Q reach(const Tangents &g, View v, Q head, Q from, Q cam, bool *hit = 0) {
  if (inside(g, v, conj(head) * cam)) return cam;
  double lo = 0, hi = 1;
  for (int i = 0; i < 14; i++) {
    double m = (lo + hi) / 2;
    (inside(g, v, conj(head) * mix(from, cam, m)) ? lo : hi) = m;
  }
  if (hit) *hit = true;
  return mix(from, cam, lo);
}

// with a straight horizon the camera gives up its lag sideways first, the level last
inline Q keep(const Tangents &g, View v, Q head, Q cam, bool *hit = 0, double flat = 0) {
  return reach(g, v, head, flat > 0 ? reach(g, v, head, head, level(head, flat)) : head, cam, hit);
}

constexpr double kSpare = 3 * kDeg; // what a straight horizon leaves the camera to be steady with, at the worst tilt

// a view whose corners stay inside the circle, with 2 degrees to spare for the camera. Changes nothing without a hidden
// area
inline View fit(const Tangents &g, View v) {
  const double most = std::tan(std::atan(g.round * .997) - 2 * kDeg) / std::hypot(v.x, v.y), k = std::min(1., most);
  return {v.x * k, v.y * k};
}

inline double least(const Tangents &g) { return std::min({-g.l, g.r, -g.t, g.b, g.round}); }

// the view that stays within the game's picture however far the head tilts: its corners have to fit, not only its sides
inline View hold(double edge, View v) {
  const double most = std::tan(std::atan(edge * .997) - kSpare) / std::hypot(v.x, v.y), k = std::min(1., most);
  return {v.x * k, v.y * k};
}

// How much of its room the camera uses, 1 at the edge. Tilting has far more room than turning: a shown picture of 90
// degrees leaves 2 degrees sideways, but 7 of tilt.
// the picture's edge often allows more, but the horizon should not lag further behind
constexpr double kTilt = 8 * kDeg;

// want: where the camera belongs, the head itself or the same with a straight horizon
inline double used(const Tangents &g, View v, Q head, Q want, Q cam) {
  const Q rest = conj(head) * want;
  const V a = logq(conj(want) * cam);
  const double size = len(a);
  if (size < 1e-7) return 0;
  double lo = 0, hi = .6 / size;
  if (inside(g, v, rest * expq(a * hi))) return 0;
  for (int i = 0; i < 12; i++) {
    double m = (lo + hi) / 2;
    (inside(g, v, rest * expq(a * m)) ? lo : hi) = m;
  }
  return 1 / std::max(lo, .4 * kDeg / size);
}

// follows the head like a heavy camera: small movements vanish, in a turn it comes along a little behind, and where the
// head stops it stops too, without running past and coming back. It never shows the edge of the game's picture
struct Camera {
  Q q, seen, aim;
  V v, slow1, slow2, quick;
  // aim: where the camera belonged last time; full, lean: how much of its room it uses, altogether and by its tilt;
  // even: 0 to 1, the horizon is straightened gently when that is switched on
  double last = -1, full = 0, lean = 0, even = 0, much = 0;

  void reset() { last = -1; }

  Q step(double t, Q head, double amount, bool flat, const Tangents &g, View view) { // amount 0 to 1
    double dt = t - last, jump = last < 0 ? 9 : len(logq(head * conj(seen)));
    even = last < 0 || dt <= 0 || dt > .3 ? flat : std::clamp(even + (flat ? dt : -dt) / .5, 0., 1.);
    much = even * even * (3 - 2 * even);
    const Q want = much > 0 ? level(head, much) : head, from = q;
    // the start, a pause, or the game turned the player
    if (last < 0 || dt <= 0 || dt > .3 || jump > .35 + 12 * dt || amount <= 0) {
      q = want;
      v = slow1 = slow2 = quick = {};
      full = lean = 0;
    } else {
      const double slow = 2 * kPi * 3.2 * std::pow(.07, amount); // 3.2 Hz down to 0.22 Hz
      const int n = std::max(1, (int)std::ceil(dt / .004));
      const double h = dt / n;
      const V way = logq(want * conj(aim)), w = way * (1 / dt);
      {
        const double k = 1 - std::exp(-dt / .19);
        slow1 = slow1 + (w - slow1) * k;
        slow2 = slow2 + (slow1 - slow2) * k;
      }
      // slow1, slow2: the turn without its trembling, a little late; quick: the turn right now
      quick = quick + (w - quick) * (1 - std::exp(-dt / .015));
      const V turn = slow1 + (slow1 - slow2) * 1.6;
      const double stiff = std::max(
          slow * 1.2,
          40 * kDeg / std::max(room(g, view), .5 * kDeg)); // the less room there is, the closer it has to follow
      for (int i = 1; i <= n;
           i++) { // a spring: the further behind, the stiffer. Sideways and tilt each at their own pace
        const Q to = expq(way * ((double)i / n)) * aim, back = conj(to);
        const V off = rot(back, logq(to * conj(q))), go = rot(back, v), tu = rot(back, turn), qu = rot(back, quick);
        const double side = std::hypot(off.x, off.y), r = std::min(used(g, view, head, to, q), 1.),
                     z = std::min(1., std::fabs(off.z) / kTilt);
        full += (r - full) * (1 - std::exp(-h / (r > full ? .12 : .4)));
        lean += (z - lean) * (1 - std::exp(-h / (z > lean ? .12 : .4)));
        // it moves along with a turn, but only in part and only while the head still turns
        const double ts = std::hypot(tu.x, tu.y),
                     as = ts < 1e-9 ? 0 : .35 * std::clamp(1.2 * (qu.x * tu.x + qu.y * tu.y) / (ts * ts), 0., 1.),
                     az = std::fabs(tu.z) < 1e-9 ? 0 : .35 * std::clamp(1.2 * qu.z / tu.z, 0., 1.);
        // speed: the camera's, along its own way; way_: how much is left of it, below 0 when it has passed
        auto brake = [](double speed, double head_, double way_) {
          return way_ >= 0 ? (speed - head_) / (way_ + .15 * kDeg) : speed / (.15 * kDeg);
        };
        const double gs = std::hypot(go.x, go.y),
                     bs = gs < 1e-9 ? 0
                                    : brake(gs, (qu.x * go.x + qu.y * go.y) / gs, (off.x * go.x + off.y * go.y) / gs),
                     sz = go.z < 0 ? -1 : 1, bz = brake(std::fabs(go.z), qu.z * sz, off.z * sz);
        const double o = std::min(std::max(slow + (stiff - slow) * full, bs), 60.),
                     oz = std::min(std::max(slow + (std::max(stiff, 11.) - slow) * std::max(full, lean), bz), 60.);
        V b = go + V{off.x * o * o + tu.x * as * 2 * o, off.y * o * o + tu.y * as * 2 * o,
                     off.z * oz * oz + tu.z * az * 2 * oz} *
                       h;
        b = {b.x / (1 + 2 * o * h), b.y / (1 + 2 * o * h), b.z / (1 + 2 * oz * h)};
        v = rot(to, b);
        q = norm(expq(v * h) * q);
      }
    }
    seen = head;
    aim = want;
    const bool moved_ = last >= 0 && dt > 0 && dt <= .3;
    last = t;
    // behind the head and looking down it would lean a little
    if (much > 0) {
      const double s = len(cross(rot(q, {0, 0, -1}), {0, 1, 0})), k = much * std::clamp((s - .5) / .1, 0., 1.);
      if (k > 0) q = mix(q, level(q), k);
    }
    bool hit = false;
    q = keep(g, view, head, q, &hit, much);
    if (hit && moved_) v = v * .5 + logq(q * conj(from)) * (.5 / dt); // at the edge it goes as fast as the edge does
    return q;
  }
};

// one of SteamVR's records: when its compositor drew it, on this PC's clock, and the head position the game drew it for
struct Frame {
  uint32_t id = 0;
  double draw = 0;
  Q head;
  float up[3]{};
};

// SteamVR stamps its records with a clock of its own. The same head position turns up in a record and, live, in "last
// poses": that gives the difference.
struct Clock {
  struct Seen {
    double t;
    float m[12];
  };

  std::deque<Seen> seen;
  std::deque<double> diffs;
  double diff = 0;
  bool known = false;
  float before[12]{};

  // not all: only tilt and height, the same for a standing and a seated game
  static double far_(const float *a, const float *b, bool all) {
    double s = 0;
    for (int i = 0; i < 12; i++)
      if (all || (i >= 4 && i < 8)) s += std::fabs(a[i] - b[i]);
    return s;
  }

  void live(double t, const float *m) {
    if (!seen.empty() && far_(seen.back().m, m, true) == 0) return;
    Seen s;
    s.t = t;
    std::copy(m, m + 12, s.m);
    seen.push_back(s);
    if (seen.size() > 300) seen.pop_front();
  }

  void record(double ready, const float *m) { // ready: SteamVR's time at which it handed this position to the game
    bool same = far_(before, m, true) == 0;
    std::copy(m, m + 12, before);
    if (same) return; // only the first of a head that rests
    int hit = -1;
    // must be the only one
    for (bool all : {true, false}) {
      int n = 0;
      for (int i = 0; i < (int)seen.size(); i++)
        if (far_(seen[i].m, m, all) < (all ? 1e-5 : 3e-6)) hit = i, n++;
      if (n == 1) break;
      hit = -1;
      if (n) return;
    }
    if (hit < 0) return;
    diffs.push_back(seen[hit].t - ready);
    if (diffs.size() > 240) diffs.pop_front();
    if (diffs.size() < 20 && known) return;
    std::vector<double> d(diffs.begin(), diffs.end());
    size_t k = d.size() / 20;
    std::nth_element(d.begin(), d.begin() + k, d.end());
    if (diffs.size() >= 20) diff = d[k], known = true; // seen a little late now and then, never early
  }
};

// Which record belongs to which picture? By time alone it cannot be said: with a busy graphics card a picture shows 0
// to 60 ms after its record's moment (src/tests/mirror_clock.cpp). But pictures come in the order of the records, and
// between two of them the scene has to move as the two records say. So every possible assignment of the last pictures
// is weighed, and the best one taken: a Viterbi search.
struct Match {
  static constexpr int kN = 192;
  static constexpr double kPixel = 1.2 / kN, kEarly = .0062; // small grey pictures of the middle, tangents -0.6 to 0.6

  struct Choice {
    uint32_t id;
    double cost;
    int from;
  };

  struct Pic {
    int slot;
    double at;
    std::vector<float> small_;
    std::vector<Choice> c;
    uint32_t best = 0, now_ = 0;
    Q head, calm;
    double off = 0;
    bool still = false;
  };

  std::deque<Pic> pics;
  double lag = .005;
  double worst = 0;
  int count = 0;

  // How the head turned between two pictures, seen from the head: in all three directions, since a tilt moves nothing
  // in the middle. `guess` is where to look.
  // tilt: false when the picture does not tell it, such as a single round thing in the middle
  struct Turn {
    bool ok = false, tilt = false;
    Q q;
  };

  static Q between(Q from, Q to) { return conj(to) * from; }

  static Turn moved(const std::vector<float> &a, const std::vector<float> &b, Q guess) {
    constexpr int kB = 12;
    double m[3][3]{}, e[3]{};
    Q nudge[3];
    for (int k = 0; k < 3; k++) {
      double w[3]{};
      w[k] = kPixel;
      nudge[k] = expq({w[0], w[1], w[2]}) * guess;
    }
    int used_ = 0;
    auto to = [](Q q, double cx, double cy, double &x, double &y) {
      V d = rot(q, {cx, -cy, -1});
      x = d.x / -d.z;
      y = -d.y / -d.z;
    };
    for (int by = 0; by < kN / kB; by++)
      for (int bx = 0; bx < kN / kB; bx++) { // piece by piece: within one of them everything moves alike
        const double cx = (bx * kB + kB * .5 - kN / 2) * kPixel, cy = (by * kB + kB * .5 - kN / 2) * kPixel;
        double gx0, gy0;
        to(guess, cx, cy, gx0, gy0);
        const double ex = (gx0 - cx) / kPixel, ey = (gy0 - cy) / kPixel;
        if (!(std::fabs(ex) < kN / 3) || !(std::fabs(ey) < kN / 3)) continue;
        const int ox = (int)std::lround(ex), oy = (int)std::lround(ey);
        const int x0 = std::max({bx * kB, 1, 1 - ox}), x1 = std::min({(bx + 1) * kB, kN - 1, kN - 1 - ox}),
                  y0 = std::max({by * kB, 1, 1 - oy}), y1 = std::min({(by + 1) * kB, kN - 1, kN - 1 - oy});
        if (x1 <= x0 || y1 <= y0) continue;
        float xx = 0, xy = 0, yy = 0, xt = 0, yt = 0;
        for (int y = y0; y < y1; y++) {
          const float *p = &a[(size_t)y * kN], *q = &b[(size_t)((y + oy) * kN + ox)];
          for (int x = x0; x < x1; x++) {
            float gx = (p[x + 1] - p[x - 1] + q[x + 1] - q[x - 1]) * .25f,
                  gy = (p[x + kN] - p[x - kN] + q[x + kN] - q[x - kN]) * .25f, gt = q[x] - p[x];
            xx += gx * gx;
            xy += gx * gy;
            yy += gy * gy;
            xt += gx * gt;
            yt += gy * gt;
          }
        }
        double J[3][2];
        for (int k = 0; k < 3; k++) {
          double x, y;
          to(nudge[k], cx, cy, x, y);
          J[k][0] = (x - gx0) / kPixel;
          J[k][1] = (y - gy0) / kPixel;
        }
        const double rx = xx * (ox - ex) + xy * (oy - ey) - xt, ry = xy * (ox - ex) + yy * (oy - ey) - yt;
        used_++;
        for (int k = 0; k < 3; k++) {
          e[k] += J[k][0] * rx + J[k][1] * ry;
          for (int l = 0; l < 3; l++)
            m[k][l] += J[k][0] * (xx * J[l][0] + xy * J[l][1]) + J[k][1] * (xy * J[l][0] + yy * J[l][1]);
        }
      }
    Turn t;
    const double least = 2e-6 * kN * kN, d = m[0][0] * m[1][1] - m[0][1] * m[0][1];
    if (used_ < 40 || m[0][0] < least || m[1][1] < least || d < .02 * m[0][0] * m[1][1]) return t;
    const double u = (m[0][2] * m[1][1] - m[1][2] * m[0][1]) / d, v = (m[1][2] * m[0][0] - m[0][2] * m[0][1]) / d,
                 z = m[2][2] - u * m[0][2] - v * m[1][2];
    t.tilt = z > .1 * least && z > .02 * m[2][2];
    const double c = t.tilt ? (e[2] - u * e[0] - v * e[1]) / z : 0, f = e[0] - m[0][2] * c, g = e[1] - m[1][2] * c,
                 ax = (f * m[1][1] - g * m[0][1]) / d, ay = (g * m[0][0] - f * m[0][1]) / d;
    t.ok = std::hypot(ax, ay) < 3 && std::fabs(c) < 8;
    t.q = expq({ax * kPixel, ay * kPixel, c * kPixel}) * guess;
    return t;
  }

  // in pixels, a tilt as it shows halfway to the edge
  static double apart(const Turn &t, Q from, Q to) {
    V d = logq(t.q * conj(between(from, to))) * (1 / kPixel);
    return std::sqrt(d.x * d.x + d.y * d.y + (t.tilt ? .25 * d.z * d.z : 0));
  }

  void clear() {
    pics.clear();
    lag = .005;
    rest = {};
  }

  // In SteamVR's own space every head position gets its picture, and SteamVR draws it for a position it guesses once
  // more itself: a fixed TIME before the newest one it tells, whatever the frame rate. That time is found by how far
  // things moved in the last 55 ms or more; meanwhile the head's speed has changed enough to tell. Only while the head
  // moves (more than about 6 degrees a second): at rest there is nothing but the tracking's noise to go by, which led
  // to a wrong time, and the picture trembled twice as much as without steadying.
  static constexpr int kTry = 11;
  static constexpr double kStep = .004;
  double miss[kTry]{}, wait = .017;
  int looks = 0;

  template <class R> static Q ago(const R &rec, int i, double frames) {
    const double f = std::clamp(frames, 0., (double)i);
    const int n = std::min((int)f, std::max(0, i - 1));
    return i < 1 ? rec[0].head : mix(rec[i - n].head, rec[i - n - 1].head, f - n);
  }

  // A head at rest: what SteamVR tells and what it draws with differ by the tracking's noise, about one arc minute, so
  // correcting by the told position only swaps one trembling for another. There the picture itself says how it moved,
  // against one kept from before; a line through the told positions only holds it in place slowly. If much moves in the
  // picture by itself (a film on a screen), the two do not fit together, and only that line is used.
  struct Rest {
    std::vector<float> kept;
    Q at, off;
    double fits = 1, share = 0;
    bool any = false;
  } rest;

  Q resting(const std::vector<float> &small_, Q told, Q mean, double speed) { // speed in radians a second
    constexpr double kArc = kPi / 10800;
    const double want = std::clamp((.04 - speed) / .02, 0., 1.);
    rest.share += std::clamp(want - rest.share, -.25, .05);
    if (rest.share <= 0) {
      rest.any = false;
      rest.fits = 1;
      return told;
    }
    Q out = mean;
    if (!rest.any || len(logq(mean * conj(rest.at))) > 2 * kPixel) {
      const Q before = rest.any ? rest.off : Q{};
      rest.kept = small_;
      rest.at = mean;
      rest.off = before;
      rest.any = true;
      return mix(told, out, rest.share);
    }
    const Turn t = moved(rest.kept, small_, between(rest.at, mean));
    if (!t.ok) return mix(told, out, rest.share);
    Q seen = rest.off * rest.at * conj(t.q);
    const V d = logq(mean * conj(seen));
    rest.fits += (len(d) / (2.5 * kArc) - rest.fits) * .05;
    rest.off = expq(d * .04) * rest.off;
    seen = expq(d * .04) * seen;
    return mix(told, mix(out, seen, std::clamp((1.6 - rest.fits) / .4, 0., 1.)), rest.share);
  }

  template <class R> void even(int slot, double at, std::vector<float> small_, const R &rec) {
    Pic p{slot, at, std::move(small_)};
    int i = -1;
    for (int k = 0; k < (int)rec.size(); k++)
      if (rec[k].draw <= at) i = k;
    if (i < 8) return;
    p.now_ = rec[i].id;
    const int n = std::min(i, 16);
    const double beat = std::clamp((rec[i].draw - rec[i - n].draw) / n, .004, .04); // seconds from one to the next
    int past = (int)pics.size() - 1;
    while (past >= 0 && at - pics[past].at < .055) past--;
    if (past >= 0) {
      const Pic &o = pics[past];
      int j = -1;
      for (int k = 0; k < (int)rec.size(); k++)
        if (rec[k].id == o.now_) j = k;
      if (j >= 6) {
        Turn t = moved(o.small_, p.small_, between(ago(rec, j, wait / beat), ago(rec, i, wait / beat)));
        if (t.ok && len(logq(between(ago(rec, j, wait / beat), ago(rec, i, wait / beat)))) > kPixel) {
          for (int k = 0; k < kTry; k++) {
            const double e = apart(t, ago(rec, j, k * kStep / beat), ago(rec, i, k * kStep / beat));
            miss[k] = miss[k] * .998 + std::min(e * e, 4.);
          }
          worst += (apart(t, ago(rec, j, wait / beat), ago(rec, i, wait / beat)) - worst) * .03;
          looks++;
        }
      }
    }
    if (looks > 60) {
      const int b = std::clamp((int)(std::min_element(miss, miss + kTry) - miss), 1, kTry - 2);
      const double l = miss[b - 1], m = miss[b], h = miss[b + 1], c = l - 2 * m + h;
      if (c > 1e-9) wait += (kStep * (b + std::clamp((l - h) / (2 * c), -1., 1.)) - wait) * .05;
    }
    pics.push_back(std::move(p));
    count++;
    const double f = wait / beat;
    for (auto &q : pics)
      for (int k = 0; k < (int)rec.size(); k++)
        if (rec[k].id == q.now_) {
          const int r = std::max(0, k - (int)std::lround(f));
          q.best = rec[r].id;
          if (!q.still) q.head = ago(rec, k, f);
          if (q.still) {
            q.head = q.calm;
            continue;
          }
          if (q.slot != slot) continue;
          lag += (at - rec[r].draw - lag) * .03;
          const int a = std::max(0, k - 9);
          const double half = (k - a) / 2.;
          V m, tilt_;
          double z = 0;
          for (int l = a; l <= k; l++) {
            const V d = logq(rec[l].head * conj(rec[k].head));
            m = m + d * (1. / (k - a + 1));
            tilt_ = tilt_ + d * (l - a - half);
            z += (l - a - half) * (l - a - half);
          }
          // a straight line through them, at the picture's own moment: an average would lag behind a slow turn
          const Q mean = expq(m + tilt_ * ((half - f) / std::max(z, 1.))) * rec[k].head;
          const double speed =
              k > a + 4 ? len(logq(rec[k].head * conj(rec[a].head))) / std::max(rec[k].draw - rec[a].draw, .01) : 1;
          q.calm = resting(q.small_, q.head, mean, speed);
          q.still = true;
        }
  }

  // rec: the records so far, oldest first, .id .draw (on our clock) .head; the ones up to `at` have to be there
  template <class R> void add(int slot, double at, std::vector<float> small_, const R &rec) {
    Pic p{slot, at, std::move(small_)};
    int last = -1, first = 0;
    for (int i = 0; i < (int)rec.size(); i++) {
      if (rec[i].draw - kEarly <= at) last = i;
      if (rec[i].draw < at - .11) first = i + 1;
    }
    if (last < 0) return;
    first = std::max({0, std::min(first, last), last - 13});
    int skip = 1; /* how many records on this picture should be, going by the time between the two */
    std::vector<int> prev;
    Turn t;
    if (!pics.empty()) {
      auto &o = pics.back();
      for (auto &c : o.c) {
        int k = -1;
        for (int i = 0; i < (int)rec.size(); i++)
          if (rec[i].id == c.id) k = i;
        prev.push_back(k);
      }
      int b = -1;
      for (int i = 0; i < (int)rec.size(); i++)
        if (rec[i].id == o.best) b = i;
      if (b >= 0) {
        const double due = rec[b].draw + at - o.at;
        int to = std::min(b + 1, last);
        for (int i = to; i <= last; i++)
          if (std::fabs(rec[i].draw - due) < std::fabs(rec[to].draw - due)) to = i;
        skip = std::max(1, to - b);
        t = moved(o.small_, p.small_, between(rec[b].head, rec[to].head));
        if (t.ok) t = moved(o.small_, p.small_, t.q);
      }
    }
    double least = 1e9;
    for (int i = first; i <= last; i++) {
      const double late = at - rec[i].draw;
      Choice c{rec[i].id, 1e9, -1};
      if (pics.empty())
        c.cost = .5 * std::pow((late - lag) / .02, 2);
      else
        for (int k = 0; k < (int)prev.size(); k++) {
          if (prev[k] < 0 || prev[k] > i || i - prev[k] > skip + 6) continue;
          double e = 0;
          if (t.ok) {
            e = apart(t, rec[prev[k]].head, rec[i].head);
            e = std::min(e * e / (2 * .3 * .3), 8.);
          }
          const int gap = i - prev[k];
          double q = pics.back().c[k].cost + e +
                     (gap == 0     ? 2.5
                      : gap > skip ? 1.1 * (gap - skip)
                      : skip > 1   ? .3 * (skip - gap)
                                   : 0) +
                     std::min(.02 * std::pow((late - lag) / .01, 2), .5);
          if (q < c.cost) c.cost = q, c.from = k;
        }
      if (c.cost < 1e8) p.c.push_back(c), least = std::min(least, c.cost);
    }
    if (p.c.empty()) {
      const bool again = !pics.empty();
      pics.clear();
      if (again) add(slot, at, std::move(p.small_), rec);
      return;
    }
    int b = 0;
    for (int i = 0; i < (int)p.c.size(); i++) {
      p.c[i].cost = std::min(p.c[i].cost - least, 40.);
      if (p.c[i].cost < p.c[b].cost) b = i;
    }
    pics.push_back(std::move(p));
    count++;
    // the best way back through all of them
    for (int k = (int)pics.size() - 1; k >= 0 && b >= 0; k--) {
      pics[k].best = pics[k].c[b].id;
      b = pics[k].c[b].from;
    }
    for (auto &r : rec)
      if (r.id == pics.back().best) lag += (std::clamp(at - r.draw, -.006, .08) - lag) * .03;
    if (t.ok && pics.size() > 1) {
      const Q *a = 0, *z = 0;
      for (auto &r : rec) {
        if (r.id == pics[pics.size() - 2].best) a = &r.head;
        if (r.id == pics.back().best) z = &r.head;
      }
      if (a && z) {
        worst += (apart(t, *a, *z) - worst) * .03;
      }
    }
  }
};
} // namespace steady
