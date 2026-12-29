// Bare hands instead of the controllers: turns the finger joints PICO's hand tracking finds into a controller's place,
// buttons and finger poses.
#pragma once
#include "../common/n3ldp_wifi.h"
#include "core.h"
#include "hand_poses.h"

namespace n3l {
inline V3 unit(V3 v) {
  double n = len(v);
  return n > 1e-9 ? v * (1 / n) : V3{1, 0, 0};
}

// side: out of the back of the right hand and out of the palm of the left, ahead: wrist to middle finger
struct HandFrame {
  Q q;
  V3 side, ahead;
};

// from the wrist and the knuckles, which do not move against each other
inline HandFrame handFrame(V3 wrist, V3 index, V3 middle, V3 little) {
  V3 x = unit(middle - wrist), z = unit(cross(x, index - little)), y = cross(z, x);
  double t = x.x + y.y + z.z;
  Q q; // the matrix with the columns x y z as a quaternion
  if (t > 0) {
    double s = std::sqrt(t + 1) * 2;
    q = {s / 4, (y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s};
  } else if (x.x > y.y && x.x > z.z) {
    double s = std::sqrt(1 + x.x - y.y - z.z) * 2;
    q = {(y.z - z.y) / s, s / 4, (y.x + x.y) / s, (z.x + x.z) / s};
  } else if (y.y > z.z) {
    double s = std::sqrt(1 + y.y - x.x - z.z) * 2;
    q = {(z.x - x.z) / s, (y.x + x.y) / s, s / 4, (z.y + y.z) / s};
  } else {
    double s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    q = {(x.y - y.x) / s, (z.x + x.z) / s, (z.y + y.z) / s, s / 4};
  }
  return {normalized(q), z, x};
}

struct HandReader {
  struct Out {
    Pose pose;
    Keys keys;
    float curl[5];
    float pinch[4] /* index to little finger against the thumb */, fist;
    bool system /* a pinch with the palm to the face, no ordinary one */;
    int act /* what the user chose for it */;
    vr::VRBoneTransform_t bone[31];
    Pose tip; /* where the laser starts and points, seen from the device */
  };

  int right;
  HandFrame held;
  V3 heldWrist;
  bool pinch = false, fist = false;
  int palmPinch = 0 /* the finger that pinches with the palm to the face: 1 index, 2 middle */;
  double at = -1;
  Pose last;
  V3 speed;

  enum { None, Menu, Recenter, Screenshot, Mute };

  int act[2] = {Menu, None}; // what those two do, set before read()

  explicit HandReader(int r) : right(r) { // where the wrist sits in SteamVR's hand that holds the controller
    float open[5] = {};
    vr::VRBoneTransform_t b[31];
    handPose(right, open, 1, b);
    V3 p[31];
    Q q[31];
    static const int parent[31] = {-1, 0,  1,  2,  3,  4, 1,  6,  7,  8,  9, 1, 11, 12, 13, 14,
                                   1,  16, 17, 18, 19, 1, 21, 22, 23, 24, 0, 0, 0,  0,  0};
    for (int i = 0; i < 31; i++) {
      V3 a{b[i].pos[0], b[i].pos[1], b[i].pos[2]};
      Q r{b[i].w, b[i].x, b[i].y, b[i].z};
      if (i)
        p[i] = p[parent[i]] + rotate(q[parent[i]], a), q[i] = q[parent[i]] * r;
      else
        p[i] = a, q[i] = r;
    }
    heldWrist = p[1];
    held = handFrame(p[1], p[7], p[12], p[22]);
  }

  static double part(double v, double from, double to) { return std::clamp((v - from) / (to - from), 0.0, 1.0); }

  // j: 26 joints in OpenXR's order, in the same room as the head. False if they cannot be a hand.
  // aim: PICO's pointing ray in the same room, which is what a user expects of a hand that points with the fingers up.
  // Without it the laser follows the back of the hand.
  bool read(const V3 *j, const Q *turn, V3 head, double t, Out &o, const Pose *aim = nullptr) {
    enum { WRIST = 1, THUMB = 5, INDEX = 7, MIDDLE = 12, RING = 17, LITTLE = 22 };

    const double size = len(j[MIDDLE] - j[WRIST]);
    if (!(size > 0.05 && size < 0.13)) return false;
    // finger tip to wrist against knuckle to wrist, as recorded
    static const double open[4] = {1.80, 1.93, 1.93, 1.70}, closed[4] = {1.05, 0.95, 0.95, 0.85};
    static const int knuckle[4] = {INDEX, MIDDLE, RING, LITTLE};
    for (int f = 0; f < 4; f++)
      o.curl[f + 1] =
          (float)part(len(j[knuckle[f] + 3] - j[WRIST]) / len(j[knuckle[f]] - j[WRIST]), open[f], closed[f]);
    const double scale = size / 0.083, thumb = len(j[THUMB] - j[LITTLE]) / scale,
                 gap = len(j[THUMB] - j[INDEX + 3]) / scale;
    o.curl[0] = (float)part(thumb, 0.120, 0.080);
    HandFrame f = handFrame(j[WRIST], j[INDEX], j[MIDDLE], j[LITTLE]);
    const V3 palm = f.side * (right ? -1 : 1);
    const bool facing = dot(palm, unit(head - j[WRIST])) > 0.6;
    double grip = part((o.curl[2] + o.curl[3] + o.curl[4]) / 3, 0.45, 0.85);
    fist = grip > (fist ? 0.3 : 0.7);
    double to[4];
    // only one finger pinches, the nearest; another one takes over once it is clearly nearer
    for (int k = 0; k < 4; k++) to[k] = len(j[THUMB] - j[knuckle[k] + 3]) / scale;
    if (to[near_] > 0.045) near_ = 0;
    for (int k = 0; k < 4; k++)
      if (to[k] < to[near_] - (to[near_] > 0.045 ? 0 : 0.006)) near_ = k;
    const bool was = pinch, wasMiddle = middle_, second = act[1] != None && near_ == 1;
    pinch = !fist && gap < (pinch ? 0.035 : 0.020);
    middle_ = !fist && to[1] < (middle_ ? 0.035 : 0.020);
    if (palmPinch == 1 ? !pinch : !middle_)
      palmPinch = 0; // starts with the palm to the face, then lasts until the fingers part
    if (!palmPinch && facing) {
      if (second)
        palmPinch = middle_ && !wasMiddle ? 2 : 0;
      else if (pinch && !was)
        palmPinch = 1;
    }
    o.system = palmPinch != 0;
    o.act = palmPinch ? act[palmPinch - 1] : None;
    o.keys = {};
    o.keys.grip = (float)grip;
    o.keys.trigger = o.act || (facing && !pinch && !fist) ? 0.f
                                                          : (float)(fist    ? part(o.curl[1], 0.35, 0.8)
                                                                    : pinch ? 1.0
                                                                            : part(gap, 0.045, 0.020) * 0.8);
    o.keys.touch = o.curl[0] > 0.5f ? N3L_TCH_THUMBREST : 0;
    for (int k = 0; k < 4; k++) o.pinch[k] = fist || k != near_ ? 0.f : (float)part(to[k], 0.045, 0.018);
    o.fist = (float)grip;
    Pose p;
    p.q = normalized(f.q * conj(held.q));
    p.p = j[WRIST] - rotate(p.q, heldWrist);
    double dt = t - at;
    if (turn) skeleton(j, turn, p, at < 0 || dt > 0.25 || dt <= 0 ? 1 : 1 - std::exp(-dt / 0.015), o.bone);
    // just found
    if (at < 0 || dt > 0.25 || dt <= 0 || len(p.p - last.p) > 0.5) {
      p.v = p.w = {};
    } else { // calm while the hand is calm
      V3 v = (p.p - last.p) * (1 / dt), w = rotvec(conj(last.q) * p.q) * (1 / dt);
      double k = 1 - std::exp(-dt / 0.05);
      v = last.v + (v - last.v) * k;
      w = last.w + (w - last.w) * k;
      double quick = std::max(part(len(v), 0.05, 0.5), part(len(w), 0.3, 3)),
             a = 1 - std::exp(-dt / (0.07 * (1 - quick) + 1e-4));
      p.p = last.p + (p.p - last.p) * a;
      p.q = normalized(last.q * fromRotvec(rotvec(conj(last.q) * p.q) * a));
      p.v = v;
      p.w = w;
    }
    o.tip.p = {right ? -0.030 : 0.030, -0.004, 0.070};
    o.tip.q = {0.98277, -0.18480, 0, 0};
    // steady as it is; PICO starts it 8 cm in front of the fingers
    if (aim) {
      o.tip.q = normalized(conj(p.q) * aim->q);
      o.tip.p = rotate(conj(p.q), aim->p - rotate(aim->q, {0, 0, -0.08}) - p.p);
    }
    at = t;
    last = p;
    o.pose = p;
    return true;
  }

  // Every bone where PICO sees it. SteamVR's bones have other axes than OpenXR's joints: along the finger, back of the
  // hand and side are x, y and z, on the left hand all three the other way.
  Pose was[26];
  int near_ = 0;
  bool middle_ = false;

  void skeleton(const V3 *j, const Q *turn, const Pose &device, double k, vr::VRBoneTransform_t *b) {
    constexpr double h = 0.70710678118654752;
    const Q finger = right ? Q{h, 0, -h, 0} : Q{0, h, 0, -h}, wrist = right ? Q{0, h, -h, 0} : Q{0, h, h, 0};
    static const int up[26] = {-1, 0,  1,  2, 3,  4,  1,  6,  7, 8,  9,  1,  11,
                               12, 13, 14, 1, 16, 17, 18, 19, 1, 21, 22, 23, 24};
    V3 p[26];
    Q q[26];
    auto put = [](vr::VRBoneTransform_t &o, V3 a, Q r) {
      o = {{(float)a.x, (float)a.y, (float)a.z, 1.f}, (float)r.w, (float)r.x, (float)r.y, (float)r.z};
    };
    put(b[0], {}, {});
    for (int i = 1; i < 26; i++) {
      p[i] = rotate(conj(device.q), j[i] - device.p);
      q[i] = normalized(conj(device.q) * turn[i] * (i == 1 ? wrist : finger));
      Pose l;
      const int u = up[i];
      if (u)
        l.p = rotate(conj(q[u]), p[i] - p[u]), l.q = normalized(conj(q[u]) * q[i]);
      else
        l.p = p[i], l.q = q[i];
      if (k < 1)
        l.p = was[i].p + (l.p - was[i].p) * k,
        l.q = normalized(was[i].q * fromRotvec(rotvec(conj(was[i].q) * l.q) * k));
      was[i] = l;
      put(b[i], l.p, l.q);
    }
    static const int last[5] = {4, 9, 14, 19, 24};
    // SteamVR's extra five hang on the root; on the left hand they are turned like the wrist, not like the fingers
    for (int i = 0; i < 5; i++) put(b[26 + i], p[last[i]], right ? q[last[i]] : q[last[i]] * Q{0, 1, 0, 0});
  }

  void forget() {
    at = -1;
    pinch = fist = middle_ = false;
    palmPinch = 0;
  }
};
} // namespace n3l
