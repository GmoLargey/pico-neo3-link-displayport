// The example picture in the "Adjust hidden area" window: everything one eye gets, with the part that is no longer
// drawn darkened.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct Preview {
  int n = 0;
  std::vector<uint32_t> scene, shown;

  // x, y: -1 to 1 over the picture, y up. A floor with a grid, hills and an evening sky, seen with the headset's field
  // of view.
  static void colour(double x, double y, double out[3]) {
    const double k = 1.07, tx = x * k, ty = y * k;
    auto mix = [&](double t, const double *a, const double *b) {
      for (int i = 0; i < 3; i++) out[i] = a[i] + (b[i] - a[i]) * t;
    };
    static const double top[] = {38, 74, 128}, low[] = {250, 178, 120}, sun[] = {255, 240, 200}, far_[] = {92, 96, 140},
                        near_[] = {52, 62, 98}, floor_[] = {36, 58, 66}, line[] = {110, 205, 190},
                        haze[] = {150, 130, 135};
    const double hill1 = 0.16 + 0.07 * std::sin(tx * 3.1 + 0.6) + 0.04 * std::sin(tx * 7.3),
                 hill2 = 0.05 + 0.05 * std::sin(tx * 4.7 + 2.2) + 0.02 * std::sin(tx * 11);
    if (ty < 0) {
      double d = 1.6 / std::max(-ty, 1e-3), X = tx * d, w = 0.018 + d * 0.004;
      auto on = [&](double v) {
        double f = std::fabs(v - std::floor(v + 0.5));
        return std::clamp((w - f) / (w * 0.5), 0.0, 1.0);
      };
      double g = std::max(on(X), on(d)) * std::clamp(1.3 - d / 14, 0.0, 1.0);
      double c[3];
      mix(g, floor_, line);
      std::copy(out, out + 3, c);
      mix(std::clamp(d / 22, 0.0, 1.0), c, haze);
    } else if (ty < hill2)
      std::copy(near_, near_ + 3, out);
    else if (ty < hill1)
      std::copy(far_, far_ + 3, out);
    else {
      double c[3];
      mix(std::pow(std::clamp(1 - ty / k, 0.0, 1.0), 1.6), top, low);
      std::copy(out, out + 3, c);
      double s = std::hypot(tx - 0.35, ty - 0.42);
      mix(std::clamp((0.09 - s) / 0.01, 0.0, 1.0) + 0.35 * std::exp(-s * 7) * (s > 0.09), c, sun);
    }
  }

  void build(int size) {
    n = size;
    scene.assign((size_t)n * n, 0);
    shown = scene;
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        double s[3] = {};
        for (int q = 0; q < 9; q++) {
          double c[3];
          colour((i + (q % 3 + 0.5) / 3) / n * 2 - 1, 1 - (j + (q / 3 + 0.5) / 3) / n * 2, c);
          for (int e = 0; e < 3; e++) s[e] += c[e] / 9;
        }
        scene[(size_t)j * n + i] = (uint32_t)std::clamp(s[0], 0.0, 255.0) << 16 |
                                   (uint32_t)std::clamp(s[1], 0.0, 255.0) << 8 | (uint32_t)std::clamp(s[2], 0.0, 255.0);
      }
  }

  void mask(double percent) { // radius of the drawn circle in percent of half the width, 0 = everything is drawn
    if (percent <= 0) {
      shown = scene;
      return;
    }
    const double R = percent / 100 * n / 2, line = std::max(1.5, n / 130.0);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        double d = std::hypot(i + 0.5 - n / 2.0, j + 0.5 - n / 2.0) - R, dark = std::clamp(d + 0.5, 0.0, 1.0) * 0.88,
               ring = std::clamp(std::min(d + 0.5, line - d + 0.5), 0.0, 1.0);
        uint32_t p = scene[(size_t)j * n + i], o = 0;
        for (int s = 0; s < 24; s += 8) {
          double c = (p >> s & 255) * (1 - dark), g = s == 8 ? 255 : s == 0 ? 90 : 40;
          o |= (uint32_t)(c + (g - c) * ring) << s;
        }
        shown[(size_t)j * n + i] = o;
      }
  }
};
