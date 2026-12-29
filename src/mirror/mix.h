// Puts the game's sound and the microphone together on one timeline. No Windows in here, so src/tests/steady.cpp can
// check it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct Mix {
  static constexpr int kRate = 48000;
  long long base = 0;
  std::vector<float> sum;
  float hold = 1; // base: number of the first sample not yet given away, counted from 0:00 of the video; two channels

  int add(long long first, const short *v, uint32_t n, float loud) { // returns the loudest sample
    int most = 0;
    for (uint32_t i = 0; i < n; i++) {
      most = std::max({most, std::abs((int)v[i * 2]), std::abs((int)v[i * 2 + 1])});
      long long at = first + i - base;
      if (at < 0 || at >= kRate * 10) continue;
      if ((size_t)at * 2 + 2 > sum.size()) sum.resize((size_t)at * 2 + 2);
      sum[at * 2] += v[i * 2] * loud;
      sum[at * 2 + 1] += v[i * 2 + 1] * loud;
    }
    return most;
  }

  void take(long long upTo, std::vector<short> &out) { // everything before upTo; where nothing came in there is silence
    long long n = std::max(0LL, upTo - base);
    out.assign((size_t)n * 2, 0);
    if (!n) return;
    if ((long long)sum.size() < n * 2) sum.resize((size_t)n * 2);
    for (long long i = 0; i < n; i += 480) {
      long long m = std::min(480LL, n - i);
      float top = 0;
      for (long long q = i * 2; q < (i + m) * 2; q++) top = std::max(top, std::fabs(sum[q]));
      float want = top > 30000 ? 30000 / top : 1, from = hold;
      // both at once can be too loud: turned down for a moment instead of crackling
      hold = want < hold ? want : std::min(want, hold + .01f);
      for (long long q = 0; q < m * 2; q++)
        out[i * 2 + q] =
            (short)std::clamp(sum[i * 2 + q] * (from + (hold - from) * std::min(1.f, q / 96.f)), -32767.f, 32767.f);
    }
    sum.erase(sum.begin(), sum.begin() + n * 2);
    base = upTo;
  }
};
