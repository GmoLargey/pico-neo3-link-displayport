// The headset app over the home network: finds it, keeps asking, hands over its packets. See n3ldp_wifi.h.
// Windows lets answers to our own questions in, so no firewall rule is needed.
#pragma once
#include "link.h"
#ifdef _WIN32
#include <iphlpapi.h>
#endif
#include <atomic>
#include <functional>
#include <thread>
#include "../common/n3ldp_wifi.h"

namespace n3l {
class WifiLink {
  SOCKET s_ = INVALID_SOCKET;
  std::thread t_;
  std::atomic<bool> run_{false};
  uint32_t number_ = 0;
  sockaddr_in app_{};
  bool have_ = false;
  uint16_t seq_ = 0;

  static sockaddr_in to(uint32_t net) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(N3W_PORT);
    a.sin_addr.s_addr = net;
    return a;
  }

  void hello(const sockaddr_in &a) {
    n3w_hello h{};
    h.hands = wantHands ? 1 : 0;
    h.objects = 1;
    h.h = {N3W_MAGIC, N3W_VERSION, N3W_HELLO, 0, number_};
    sendto(s_, (const char *)&h, sizeof h, 0, (const sockaddr *)&a, sizeof a);
  }

  static std::vector<uint32_t> networks() { // the broadcast address of every network this PC is on
#ifdef _WIN32
    std::vector<uint32_t> r;
    ULONG n = 0;
    GetIpAddrTable(0, &n, FALSE);
    if (!n) return r;
    std::vector<uint8_t> b(n);
    auto *t = (MIB_IPADDRTABLE *)b.data();
    if (GetIpAddrTable(t, &n, FALSE)) return r;
    for (DWORD i = 0; i < t->dwNumEntries; i++) {
      auto &e = t->table[i];
      if (e.dwAddr && (e.dwAddr & 0xFF) != 127 && e.dwMask) r.push_back(e.dwAddr | ~e.dwMask);
    }
#else
    std::vector<uint32_t> r;
    ifaddrs *l = nullptr;
    if (getifaddrs(&l)) return r;
    for (ifaddrs *i = l; i; i = i->ifa_next) {
      if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !i->ifa_netmask || !(i->ifa_flags & IFF_UP) ||
          (i->ifa_flags & IFF_LOOPBACK))
        continue;
      uint32_t a = ((sockaddr_in *)i->ifa_addr)->sin_addr.s_addr, m = ((sockaddr_in *)i->ifa_netmask)->sin_addr.s_addr;
      if (a && m) r.push_back(a | ~m);
    }
    freeifaddrs(l);
#endif
    return r;
  }

  void loop(std::string fixed, std::function<void(const n3w_data &, bool, double)> got,
            std::function<void(int, const char *)> state) {
    double asked = -9, data = -9;
    bool wasHere = false;
    while (run_) {
      double now = nowSeconds();
      if (have_ && now - data > 3) {
        have_ = false;
        state(0, inet_ntoa(app_.sin_addr));
      }
      if (now - asked > 1) {
        asked = now;
        if (have_)
          hello(app_);
        else if (!fixed.empty())
          hello(to(inet_addr(fixed.c_str())));
        else
          for (uint32_t a : networks()) hello(to(a));
      }
      fd_set f;
      FD_ZERO(&f);
      FD_SET(s_, &f);
      timeval t{0, 50000};
      if (select((int)s_ + 1, &f, 0, 0, &t) <= 0) {
        got({}, false, nowSeconds());
        continue;
      }
      n3w_data d{};
      n3w_hands k;
      static_assert(sizeof k < 1400 && sizeof k != sizeof d && sizeof k > sizeof d);
      uint8_t raw[sizeof k];
      sockaddr_in a{};
      socklen_t al = sizeof a;
      int n = (int)recvfrom(s_, (char *)raw, sizeof raw, 0, (sockaddr *)&a, &al);
      now = nowSeconds();
      if (n > 0) memcpy(&d, raw, std::min<size_t>(n, sizeof d));
      if (n == (int)sizeof k && d.h.type == N3W_HANDS && d.h.magic == N3W_MAGIC && d.h.version == N3W_VERSION &&
          d.h.number == number_ && have_ && a.sin_addr.s_addr == app_.sin_addr.s_addr) {
        memcpy(&k, raw, sizeof k);
        if (hands) hands(k, now);
        continue;
      }
      if (n3w_objects o; n == (int)sizeof o && d.h.type == N3W_OBJECTS && d.h.magic == N3W_MAGIC &&
                         d.h.version == N3W_VERSION && d.h.number == number_ && have_ &&
                         a.sin_addr.s_addr == app_.sin_addr.s_addr) {
        memcpy(&o, raw, sizeof o);
        if (objects) objects(o, now);
        continue;
      }
      if (n < N3W_SHORT || d.h.magic != N3W_MAGIC || d.h.version != N3W_VERSION || d.h.type != N3W_DATA ||
          d.h.number != number_)
        continue;
      if ((d.flags & N3W_F_BODY) && n != (int)sizeof d) continue;
      if (have_ && a.sin_addr.s_addr != app_.sin_addr.s_addr) continue; // another headset
      if (!have_) {
        have_ = true;
        app_ = a;
        app_.sin_port = htons(N3W_PORT);
        wasHere = false;
        state(1, inet_ntoa(a.sin_addr));
        hello(app_);
      } else if (wasHere && (int16_t)(d.seq - seq_) <= 0 && (int16_t)(d.seq - seq_) > -100) {
        // overtaken on the way
        data = now;
        continue;
      }
      wasHere = true;
      seq_ = d.seq;
      data = now;
      got(d, true, now);
    }
  }

public:
  std::atomic<bool> wantHands{false};
  std::function<void(const n3w_hands &, double)> hands;
  std::function<void(const n3w_objects &, double)> objects; // set before start

  // got(packet, true, time) for each packet, got({}, false, time) when none came for 50 ms. state(1 found / 0 lost,
  // address).
  bool start(const std::string &fixed, std::function<void(const n3w_data &, bool, double)> got,
             std::function<void(int, const char *)> state) {
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    s_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (s_ == INVALID_SOCKET) return false;
    int yes = 1;
    setsockopt(s_, SOL_SOCKET, SO_BROADCAST, (char *)&yes, sizeof yes);
    sockaddr_in a = to(0);
    a.sin_port = 0;
    if (bind(s_, (sockaddr *)&a, sizeof a)) return false;
    number_ = randomNumber();
    have_ = false;
    run_ = true;
    t_ = std::thread([=, this] { loop(fixed, got, state); });
    return true;
  }

  void stop() {
    if (run_.exchange(false)) t_.join();
    if (s_ != INVALID_SOCKET) {
      closesocket(s_);
      s_ = INVALID_SOCKET;
      WSACleanup();
    }
  }

  ~WifiLink() { stop(); }
};
} // namespace n3l
