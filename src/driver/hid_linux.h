// The headset's HID interface on Linux: /dev/hidraw*. Needs the rule in linux/70-neo3link.rules, otherwise only root
// may open it.
#pragma once
#include <fcntl.h>
#include <poll.h>
#include <cerrno>
#include <fstream>
#include <iterator>

namespace n3l {
class HidTransport : public Transport {
  int fd_ = -1;
  bool numbered_ = true;

  struct Form {
    bool numbered = false, out = false;
  };

  // walks the report descriptor: are the reports numbered, and can we write any?
  static Form form(const std::vector<uint8_t> &d) {
    Form f;
    for (size_t i = 0; i < d.size();) {
      uint8_t b = d[i];
      if (b == 0xFE) {
        if (i + 1 >= d.size()) break;
        i += 3 + d[i + 1];
        continue;
      }
      int n = b & 3;
      if (n == 3) n = 4;
      if ((b & 0xFC) == 0x84) f.numbered = true;
      if ((b & 0xFC) == 0x90) f.out = true;
      i += 1 + n;
    }
    return f;
  }

  static std::vector<uint8_t> bytes(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
  }

public:
  bool denied = false; // found, but not allowed to open it

  ~HidTransport() override { close(); }

  static inline std::filesystem::path root = "/"; // tests bring their own /sys and /dev

  static std::vector<std::string> paths() {
    std::vector<std::string> r;
    std::error_code e;
    for (auto &x : std::filesystem::directory_iterator(root / "sys/class/hidraw", e)) {
      std::ifstream f(x.path() / "device/uevent");
      std::string l;
      bool ours = false;
      while (std::getline(f, l))
        if (l.rfind("HID_ID=", 0) == 0) ours = l.find(":00002D40:00000016") != std::string::npos;
      if (ours) r.push_back(x.path().string());
    }
    std::sort(r.begin(), r.end());
    return r;
  }

  bool open() override {
    close();
    denied = false;
    for (auto &p : paths()) {
      Form f = form(bytes(std::filesystem::path(p) / "device/report_descriptor"));
      if (!f.out) continue;
      int fd = ::open((root / "dev" / std::filesystem::path(p).filename()).c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
      if (fd < 0) {
        denied |= errno == EACCES || errno == EPERM;
        continue;
      }
      fd_ = fd;
      numbered_ = f.numbered;
      return true;
    }
    return false;
  }

  void close() override {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
  }

  int read(uint8_t *payload, int ms) override {
    if (fd_ < 0) return -1;
    pollfd p{fd_, POLLIN, 0};
    int k = poll(&p, 1, ms);
    if (k == 0 || (k < 0 && errno == EINTR)) return 0;
    if (k < 0 || (p.revents & (POLLERR | POLLHUP | POLLNVAL))) return -1;
    uint8_t b[64];
    ssize_t n = ::read(fd_, b, sizeof b);
    if (n < 0) return errno == EAGAIN || errno == EINTR ? 0 : -1;
    if (n < 64 || b[0] != N3L_REPORT_ID) return 0;
    memcpy(payload, b + 1, N3L_PAYLOAD);
    return 1;
  }

  bool write(const uint8_t *p, size_t n) override { // the first byte is the report number, 0 if the reports have none
    if (fd_ < 0) return false;
    uint8_t b[65]{};
    int o = numbered_ ? 0 : 1;
    b[o] = N3L_REPORT_ID;
    memcpy(b + o + 1, p, n);
    return ::write(fd_, b, 64 + o) == 64 + o;
  }
};
} // namespace n3l
