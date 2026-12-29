// SteamVR's record of a frame, and from it the graphics time, processor time and lost frames for the display in the
// window.
#pragma once
#include "shared.h"

#pragma pack(push, 4)

struct Timing {
  uint32_t size, frame, presents, mis, dropped, flags;
  double at;
  float ms[16];
  float pose[12], v[3], w[3];
  int r;
  bool ok, there;
  uint16_t pad;
  uint32_t more[2];
};

#pragma pack(pop)

struct Pose {
  float m[12], v[3], w[3];
  int r;
  bool ok, there;
};

enum { PosesReady = 11, RenderStart = 15 };

struct Load { // what SteamVR measured for the last pictures; read, never asked for
  static constexpr int kN = 240;
  std::mutex mu;
  float ms[kN]{}, budget = 11.1f, game = 0, whole = 0, card = -1, cpu = 0, fps = 0;
  int at = 0, dropped = 0;
  bool lost[kN]{}, blind = false;
  std::deque<std::array<double, 5>> last;
  // last: time, game, all, processor, dropped. blind: SteamVR's number is nonsense for this game (next to nothing, or
  // below zero), the card's load has to do
  double shown = 0;

  void add(const Timing &t, double hz) {
    std::lock_guard<std::mutex> l(mu);
    if (hz > 30) budget = (float)(1000 / hz);
    double c = std::max(0.f, t.ms[12] - t.ms[11]);
    last.push_back({t.at, t.ms[0], std::max(0.f, t.ms[2]), c, (double)t.dropped});
    while (last.size() > 1 && t.at - last[0][0] > 1) last.pop_front();
    ms[at] = !blind ? std::max(0.f, t.ms[2]) : card >= 0 && fps > 0 ? card * 1000 / fps : 0;
    lost[at] = t.dropped > 0;
    at = (at + 1) % kN;
  }

  void sum(double now_) {
    std::lock_guard<std::mutex> l(mu);
    if (now_ - shown < .5 || last.size() < 3) return;
    shown = now_;
    game = whole = cpu = 0;
    dropped = 0;
    for (auto &a : last) game += (float)a[1], whole += (float)a[2], cpu += (float)a[3], dropped += (int)a[4];
    float n = (float)last.size();
    game /= n;
    whole /= n;
    cpu /= n;
    fps = (float)((n - 1) / (last.back()[0] - last[0][0]));
    blind = game < (blind ? .6f : .35f);
    if (blind) whole = card >= 0 && fps > 0 ? card * 1000 / fps : -1;
  }

  void busy(double b) {
    std::lock_guard<std::mutex> l(mu);
    card = b < 0 ? -1.f : card < 0 ? (float)b : card + ((float)b - card) * .2f;
  }

  void clear() {
    std::lock_guard<std::mutex> l(mu);
    last.clear();
    std::fill(ms, ms + kN, 0.f);
    std::fill(lost, lost + kN, false);
    fps = 0;
  }
};

static Load g_load;
static std::atomic<int> g_heard[2]{};
