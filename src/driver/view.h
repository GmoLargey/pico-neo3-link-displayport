// How the picture of a USB camera is shown: turned, mirrored, at the size its angle asks for, and stretched at the
// edges to fill the view. NV12 only. No dependency on the rest, so src/tests/unit.cpp can try it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace n3l {
struct CameraLook {
  int turn = 0; // degrees clockwise: 0, 90, 180, 270
  bool mirror = false, fill = false;
  double angle = 70; // what the camera sees along its long side

  bool operator==(const CameraLook &o) const {
    return turn == o.turn && mirror == o.mirror && fill == o.fill && angle == o.angle;
  }
};

inline float cameraFocal(double angle, uint32_t pixels) {
  return (float)(pixels / 2. / tan(std::clamp(angle, 30., 150.) * .00872664626));
}

// what SteamVR is told about the picture. It asks only once, when it starts
struct CameraFrame {
  uint32_t w, h;
  float focal;
};

inline CameraFrame cameraFrame(const CameraLook &l, uint32_t w, uint32_t h) {
  if (l.fill) return {1440, 1440, cameraFocal(104, 1440)}; // a little more than the headset shows
  if (l.turn % 180) std::swap(w, h);
  return {w, h, cameraFocal(l.angle, std::max(w, h))};
}

class CameraView {
public:
  // pictures of w x h become `f`
  void set(const CameraLook &l, uint32_t w, uint32_t h, const CameraFrame &f) {
    l_ = l, w_ = w, h_ = h, f_ = f;
    tw_ = l.turn % 180 ? h : w, th_ = l.turn % 180 ? w : h;
    const float focal = cameraFocal(l.angle, std::max(w, h));
    turned_ = l.turn || l.mirror;
    sized_ = tw_ != f.w || th_ != f.h || fabs(focal - f.focal) > .01f || l.fill;
    for (int c = 0; c < 2; c++) { // brightness, then colour in half the size
      x_[c] = axis(f.w >> c, f.focal / (1 << c), tw_ >> c, focal / (1 << c), l.fill);
      y_[c] = axis(f.h >> c, f.focal / (1 << c), th_ >> c, focal / (1 << c), l.fill);
    }
  }

  bool plain() const { return !turned_ && !sized_; } // nothing to do

  void apply(const uint8_t *from, uint8_t *to) {
    if (turned_) {
      uint8_t *t = to;
      if (sized_) buffer_.resize(tw_ * th_ * 3 / 2), t = buffer_.data();
      turn<1>(from, t, w_, h_);
      turn<2>(from + w_ * h_, t + tw_ * th_, w_ / 2, h_ / 2);
      from = t;
    }
    if (!sized_) {
      if (!turned_) memcpy(to, from, w_ * h_ * 3 / 2);
      return;
    }
    size<1>(from, to, 0, 16);
    size<2>(from + tw_ * th_, to + f_.w * f_.h, 1, 128);
  }

private:
  struct At {
    int first;  // of two pixels, -1: outside the camera's picture
    int second; // its share, of 256
  };

  CameraLook l_;
  CameraFrame f_{};
  uint32_t w_ = 0, h_ = 0, tw_ = 0, th_ = 0; // of the camera's picture, and after turning it
  bool turned_ = false, sized_ = false;
  std::vector<At> x_[2], y_[2];
  std::vector<uint8_t> buffer_, row_;

  // where in `m` pixels each of `n` comes from
  static std::vector<At> axis(uint32_t n, float focal, uint32_t m, float cameraFocal, bool fill) {
    std::vector<At> r(n);
    const float half = n / 2.f / focal, sees = m / 2.f / cameraFocal;
    // Filling: true to size in the middle, more and more stretched towards the edge, where both ends meet
    const float a = fill && sees < half ? (half * half / (sees * sees) - 1) / (half * half) : 0;
    for (uint32_t i = 0; i < n; i++) {
      float t = (i + .5f - n / 2.f) / focal;
      t /= sqrtf(1 + a * t * t);
      const float p = t * cameraFocal + m / 2.f - .5f;
      if (p < -.51f || p > m - .49f) {
        r[i] = {-1, 0};
        continue;
      }
      const float q = std::clamp(p, 0.f, m - 1.f);
      const int first = std::min((int)q, (int)m - 2);
      r[i] = {first, (int)((q - first) * 256 + .5f)};
    }
    return r;
  }

  template <int C> void turn(const uint8_t *from, uint8_t *to, int w, int h) const {
    int start = 0, right = C, down = w * C; // in the camera's picture, for a step in the turned one
    if (l_.turn == 90) start = (h - 1) * w * C, right = -w * C, down = C;
    if (l_.turn == 180) start = (h * w - 1) * C, right = -C, down = -w * C;
    if (l_.turn == 270) start = (w - 1) * C, right = w * C, down = -C;
    if (l_.turn % 180) std::swap(w, h);
    if (l_.mirror) start += (w - 1) * right, right = -right;
    for (int y = 0; y < h; y++) {
      const uint8_t *p = from + start + y * down;
      for (int x = 0; x < w; x++, p += right, to += C)
        for (int c = 0; c < C; c++) to[c] = p[c];
    }
  }

  template <int C> void size(const uint8_t *from, uint8_t *to, int half, uint8_t none) {
    const int m = (tw_ >> half) * C, n = (int)(f_.w >> half) * C;
    row_.resize(m);
    for (const At &y : y_[half]) {
      if (y.first < 0) {
        memset(to, none, n);
        to += n;
        continue;
      }
      const uint8_t *a = from + y.first * m, *b = a + m;
      uint8_t *row = row_.data();
      const int s = y.second;
      for (int i = 0; i < m; i++) row[i] = (uint8_t)((a[i] * (256 - s) + b[i] * s) >> 8);
      for (const At &x : x_[half]) {
        const uint8_t *p = row + x.first * C;
        for (int c = 0; c < C; c++)
          to[c] = x.first < 0 ? none : (uint8_t)((p[c] * (256 - x.second) + p[c + C] * x.second) >> 8);
        to += C;
      }
    }
  }
};
} // namespace n3l
