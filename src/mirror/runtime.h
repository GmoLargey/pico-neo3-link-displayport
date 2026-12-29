// Finds the SteamVR client library.
#pragma once
#include <windows.h>
#include <fstream>
#include <sstream>
#include <string>

static std::wstring runtimeDir() { // first runtime in openvrpaths.vrpath that has openvr_api.dll
  wchar_t p[1024];
  std::wstring f;
  if (GetEnvironmentVariableW(L"VR_PATHREG_OVERRIDE", p, 1024))
    f = p;
  else {
    GetEnvironmentVariableW(L"LOCALAPPDATA", p, 1024);
    f = std::wstring(p) + L"\\openvr\\openvrpaths.vrpath";
  }
  std::ifstream i(f, std::ios::binary);
  std::stringstream s;
  s << i.rdbuf();
  std::string t = s.str();
  size_t a = t.find("\"runtime\""), e = t.find(']', a);
  for (a = a == std::string::npos ? a : t.find('[', a); a != std::string::npos && a < e;) {
    a = t.find('"', a);
    if (a == std::string::npos || a > e) break;
    std::string v;
    for (a++; a < t.size() && t[a] != '"'; a++) {
      if (t[a] == '\\') a++;
      v += t[a];
    }
    a++;
    int n = MultiByteToWideChar(CP_UTF8, 0, v.c_str(), -1, 0, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, v.c_str(), -1, w.data(), n);
    w.resize(n - 1);
    w += L"\\bin\\win64\\openvr_api.dll";
    if (GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES) return w;
  }
  return L"";
}
