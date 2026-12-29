// The few things Windows and Linux do differently. Everything above this file is the same code on both.
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#ifdef _WIN32
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#define N3L_EXPORT extern "C" __declspec(dllexport)

namespace n3l {
inline double nowSeconds() {
  static const double f = [] {
    LARGE_INTEGER q;
    QueryPerformanceFrequency(&q);
    return 1.0 / (double)q.QuadPart;
  }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (double)c.QuadPart * f;
}

inline std::filesystem::path moduleDir(const void *inside) {
  HMODULE m;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     (LPCWSTR)inside, &m);
  wchar_t p[MAX_PATH];
  GetModuleFileNameW(m, p, MAX_PATH);
  return std::filesystem::path(p).parent_path();
}

inline std::string programPath(uint32_t pid) { // empty if Windows does not tell
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p) return "";
  wchar_t w[1024];
  DWORD n = 1024;
  std::string s;
  if (QueryFullProcessImageNameW(p, 0, w, &n))
    for (DWORD i = 0; i < n; i++) s += w[i] < 128 ? (char)w[i] : '?';
  CloseHandle(p);
  return s;
}

inline void urgentThread() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); }

inline double threadCpuSeconds() {
  FILETIME a, b, k, u;
  GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u);
  auto f = [](FILETIME t) { return (double)((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) * 1e-7; };
  return f(k) + f(u);
}

inline uint32_t randomNumber() {
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (uint32_t)(c.QuadPart * 2654435761u) ^ GetCurrentProcessId();
}
} // namespace n3l
#else
#include <arpa/inet.h>
#include <dlfcn.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#define N3L_EXPORT extern "C" __attribute__((visibility("default")))
typedef int SOCKET;
constexpr SOCKET INVALID_SOCKET = -1;

inline int closesocket(SOCKET s) { return ::close(s); }

struct WSADATA {};

inline int WSAStartup(int, WSADATA *) { return 0; }

inline void WSACleanup() {}

constexpr int MAKEWORD(int, int) { return 0; } // sockets need no preparation here

inline void Sleep(unsigned ms) {
  timespec t{ms / 1000, (long)(ms % 1000) * 1000000};
  nanosleep(&t, nullptr);
}

namespace n3l {
inline double nowSeconds() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

inline std::filesystem::path moduleDir(const void *inside) {
  Dl_info i{};
  dladdr(inside, &i);
  return std::filesystem::absolute(i.dli_fname ? i.dli_fname : ".").parent_path();
}

inline std::string programPath(uint32_t pid) { // the start command's first word: under Proton the Windows path
  std::ifstream f("/proc/" + std::to_string(pid) + "/cmdline", std::ios::binary);
  std::string s;
  std::getline(f, s, '\0');
  return s;
}

// refused without the right to do so, which is fine
inline void urgentThread() {
  sched_param p{};
  p.sched_priority = 10;
  pthread_setschedparam(pthread_self(), SCHED_RR, &p);
}

inline double threadCpuSeconds() {
  timespec t;
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
  return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

inline uint32_t randomNumber() { return (uint32_t)((uint64_t)(nowSeconds() * 1e9) * 2654435761u) ^ (uint32_t)getpid(); }
} // namespace n3l
#endif
