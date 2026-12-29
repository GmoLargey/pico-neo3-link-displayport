// Finds the headset's own sound devices, so SteamVR can switch to them. Windows calls them "AC Interface"; names can be
// changed or translated, so they are recognised by the USB device they belong to.
#pragma once
#include <string>
#ifdef _WIN32
#include <windows.h>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")

namespace n3l {
// empty if it is not there or switched off
inline std::string soundDevice(bool microphone, std::wstring usb = L"VID_2D40&PID_0016") {
  HKEY k;
  std::string found;
  const wchar_t *root = microphone ? L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Capture"
                                   : L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render";
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ, &k)) return found;
  wchar_t name[64], v[512];
  DWORD n = 64;
  CharUpperW(usb.data());
  for (DWORD i = 0; found.empty() && !RegEnumKeyExW(k, i, name, &n, nullptr, nullptr, nullptr, nullptr); i++, n = 64) {
    DWORD state = 0, size = sizeof state;
    if (RegGetValueW(k, name, L"DeviceState", RRF_RT_REG_DWORD, nullptr, &state, &size) || state != 1)
      continue; // 1: plugged in and allowed
    size = sizeof v;
    if (RegGetValueW(k, (std::wstring(name) + L"\\Properties").c_str(), L"{b3f8fa53-0004-438e-9003-51a46e139bfc},2",
                     RRF_RT_REG_SZ, nullptr, v, &size))
      continue; // the hardware behind it
    CharUpperW(v);
    if (std::wstring(v).find(usb) == std::wstring::npos && _wcsicmp(name, usb.c_str())) continue;
    found = microphone ? "{0.0.1.00000000}." : "{0.0.0.00000000}.";
    for (const wchar_t *c = name; *c; c++) found += (char)*c;
  }
  RegCloseKey(k);
  return found;
}
} // namespace n3l
#endif
