// Transports to the headset: the USB HID interface on the DisplayPort cable, or UDP on localhost for tests.
#pragma once
#include "platform.h"
#ifdef _WIN32
#include <hidsdi.h>
#include <setupapi.h>
#endif
#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "../common/n3ldp_protocol.h"

namespace n3l {
struct Transport {
  virtual ~Transport() = default;
  virtual bool open() = 0;
  virtual void close() = 0;
  virtual int read(uint8_t payload[N3L_PAYLOAD], int ms) = 0; // 1 packet, 0 timeout, -1 link lost
  virtual bool write(const uint8_t *payload, size_t n) = 0;   // called from one thread at a time
};

#ifdef _WIN32
class HidTransport : public Transport {
  HANDLE h_ = INVALID_HANDLE_VALUE, re_ = CreateEventW(0, TRUE, FALSE, 0), we_ = CreateEventW(0, TRUE, FALSE, 0);
  OVERLAPPED ro_{}, wo_{};
  bool pending_ = false;
  std::vector<uint8_t> in_, out_;
  DWORD inLen_ = 0, outLen_ = 0;

public:
  bool denied = false; // Windows lets every user open it

  ~HidTransport() override {
    close();
    CloseHandle(re_);
    CloseHandle(we_);
  }

  static std::vector<std::wstring> paths() {
    std::vector<std::wstring> r;
    GUID g;
    HidD_GetHidGuid(&g);
    HDEVINFO s = SetupDiGetClassDevsW(&g, 0, 0, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (s == INVALID_HANDLE_VALUE) return r;
    SP_DEVICE_INTERFACE_DATA d{sizeof d};
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(s, 0, &g, i, &d); i++) {
      DWORD n = 0;
      SetupDiGetDeviceInterfaceDetailW(s, &d, 0, 0, &n, 0);
      if (!n) continue;
      std::vector<uint8_t> b(n);
      auto *p = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)b.data();
      p->cbSize = sizeof *p;
      if (!SetupDiGetDeviceInterfaceDetailW(s, &d, p, n, 0, 0)) continue;
      std::wstring w = p->DevicePath;
      for (auto &c : w) c = towlower(c);
      if (w.find(L"vid_2d40&pid_0016") != std::wstring::npos) r.push_back(p->DevicePath);
    }
    SetupDiDestroyDeviceInfoList(s);
    return r;
  }

  bool open() override {
    close();
    for (auto &p : paths()) {
      HANDLE h = CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                             OPEN_EXISTING, FILE_FLAG_OVERLAPPED, 0);
      if (h == INVALID_HANDLE_VALUE) continue;
      PHIDP_PREPARSED_DATA pp;
      HIDP_CAPS c{};
      if (HidD_GetPreparsedData(h, &pp)) {
        HidP_GetCaps(pp, &c);
        HidD_FreePreparsedData(pp);
      }
      if (c.InputReportByteLength >= 64 && c.OutputReportByteLength >= 64) {
        h_ = h;
        inLen_ = c.InputReportByteLength;
        outLen_ = c.OutputReportByteLength;
        in_.assign(inLen_, 0);
        out_.assign(outLen_, 0);
        HidD_SetNumInputBuffers(h, 128);
        return true;
      }
      CloseHandle(h);
    }
    return false;
  }

  void close() override {
    if (h_ == INVALID_HANDLE_VALUE) return;
    CancelIoEx(h_, 0);
    DWORD n;
    if (pending_) GetOverlappedResult(h_, &ro_, &n, TRUE);
    pending_ = false;
    CloseHandle(h_);
    h_ = INVALID_HANDLE_VALUE;
  }

  int read(uint8_t *payload, int ms) override {
    if (h_ == INVALID_HANDLE_VALUE) return -1;
    DWORD n = 0;
    if (!pending_) {
      ro_ = {};
      ro_.hEvent = re_;
      ResetEvent(re_);
      if (!ReadFile(h_, in_.data(), inLen_, 0, &ro_) && GetLastError() != ERROR_IO_PENDING) return -1;
      pending_ = true;
    }
    if (WaitForSingleObject(re_, ms) == WAIT_TIMEOUT) return 0;
    pending_ = false;
    if (!GetOverlappedResult(h_, &ro_, &n, FALSE)) return -1;
    const uint8_t *b = in_.data();
    if (b[0] != N3L_REPORT_ID && n > 64) b++, n--; // report without an id: Windows prepends 0
    if (n < 64 || b[0] != N3L_REPORT_ID) return 0;
    memcpy(payload, b + 1, N3L_PAYLOAD);
    return 1;
  }

  bool write(const uint8_t *p, size_t n) override {
    HANDLE h = h_;
    if (h == INVALID_HANDLE_VALUE) return false;
    std::fill(out_.begin(), out_.end(), (uint8_t)0);
    size_t o = outLen_ > 64 ? 1 : 0;
    out_[o] = N3L_REPORT_ID;
    memcpy(&out_[o + 1], p, n);
    wo_ = {};
    wo_.hEvent = we_;
    ResetEvent(we_);
    DWORD w = 0;
    if (!WriteFile(h, out_.data(), outLen_, 0, &wo_) && GetLastError() != ERROR_IO_PENDING) return false;
    if (WaitForSingleObject(we_, 200) == WAIT_TIMEOUT) {
      CancelIoEx(h, &wo_);
      GetOverlappedResult(h, &wo_, &w, TRUE);
      return false;
    }
    return GetOverlappedResult(h, &wo_, &w, FALSE) != 0;
  }
};
#else
} // namespace n3l
#include "hid_linux.h"
namespace n3l {
#endif

class UdpTransport : public Transport { // testing only: one 64 byte report per datagram, localhost only
  SOCKET s_ = INVALID_SOCKET;
  int port_;
  sockaddr_in peer_{};
  bool have_ = false;

public:
  explicit UdpTransport(int port) : port_(port) {
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
  }

  ~UdpTransport() override {
    close();
    WSACleanup();
  }

  bool open() override {
    close();
    s_ = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)port_);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s_, (sockaddr *)&a, sizeof a)) {
      close();
      return false;
    }
    fd_set f;
    FD_ZERO(&f);
    FD_SET(s_, &f);
    timeval t{0, 300000};
    char b[128];
    socklen_t al = sizeof peer_; // the first datagram tells where to answer
    have_ = select((int)s_ + 1, &f, 0, 0, &t) > 0 && recvfrom(s_, b, sizeof b, 0, (sockaddr *)&peer_, &al) > 0;
    if (!have_) close();
    return have_;
  }

  void close() override {
    if (s_ != INVALID_SOCKET) closesocket(s_);
    s_ = INVALID_SOCKET;
  }

  int read(uint8_t *payload, int ms) override {
    fd_set f;
    FD_ZERO(&f);
    FD_SET(s_, &f);
    timeval t{ms / 1000, ms % 1000 * 1000};
    if (select((int)s_ + 1, &f, 0, 0, &t) <= 0) return 0;
    uint8_t b[128];
    socklen_t al = sizeof peer_;
    int n = (int)recvfrom(s_, (char *)b, sizeof b, 0, (sockaddr *)&peer_, &al);
    if (n < 0) return 0; // a closed peer reports here; keep listening
    have_ = true;
    if (n != 64 || b[0] != N3L_REPORT_ID) return 0;
    memcpy(payload, b + 1, N3L_PAYLOAD);
    return 1;
  }

  bool write(const uint8_t *p, size_t n) override {
    if (!have_) return true;
    uint8_t b[64]{};
    b[0] = N3L_REPORT_ID;
    memcpy(b + 1, p, n);
    return sendto(s_, (char *)b, 64, 0, (sockaddr *)&peer_, sizeof peer_) == 64;
  }
};
} // namespace n3l
