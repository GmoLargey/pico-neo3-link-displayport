// A SteamVR mirror window with the right shape. SteamVR derives the shape of its own from the panel's size and assumes the eyes
// sit side by side; the Neo 3 Link's are stacked. This shows the same picture (IVRCompositor::GetMirrorTextureD3D11) undistorted.
// Reads only; draws at most 60 times a second and nothing while minimised. Click: other eye. Double click: full screen. Esc: leave it.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_3.h>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#pragma comment(lib, "d3d11")
#pragma comment(lib, "d3dcompiler")
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
static int g_eye = 0; static bool g_full = false, g_size = true; static RECT g_old;
static void full(HWND h, bool on) {
  if (on == g_full) return; g_full = on;
  if (on) { GetWindowRect(h, &g_old); MONITORINFO m{sizeof m}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m); SetWindowLongW(h, GWL_STYLE, WS_POPUP | WS_VISIBLE); auto &r = m.rcMonitor; SetWindowPos(h, 0, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED); }
  else { SetWindowLongW(h, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE); SetWindowPos(h, 0, g_old.left, g_old.top, g_old.right - g_old.left, g_old.bottom - g_old.top, SWP_FRAMECHANGED); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
  if (m == WM_SIZE) g_size = true;
  if (m == WM_LBUTTONUP) g_eye ^= 1;
  if (m == WM_LBUTTONDBLCLK) full(h, !g_full);
  if (m == WM_KEYDOWN && w == VK_ESCAPE) full(h, false);
  return DefWindowProcW(h, m, w, l);
}
static std::wstring runtimeDir() { // first runtime in openvrpaths.vrpath that has openvr_api.dll
  wchar_t p[1024]; std::wstring f; if (GetEnvironmentVariableW(L"VR_PATHREG_OVERRIDE", p, 1024)) f = p; else { GetEnvironmentVariableW(L"LOCALAPPDATA", p, 1024); f = std::wstring(p) + L"\\openvr\\openvrpaths.vrpath"; }
  std::ifstream i(f, std::ios::binary); std::stringstream s; s << i.rdbuf(); std::string t = s.str(); size_t a = t.find("\"runtime\""), e = t.find(']', a);
  for (a = a == std::string::npos ? a : t.find('[', a); a != std::string::npos && a < e;) {
    a = t.find('"', a); if (a == std::string::npos || a > e) break; std::string v; for (a++; a < t.size() && t[a] != '"'; a++) { if (t[a] == '\\') a++; v += t[a]; } a++;
    int n = MultiByteToWideChar(CP_UTF8, 0, v.c_str(), -1, 0, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, v.c_str(), -1, w.data(), n); w.resize(n - 1); w += L"\\bin\\win64\\openvr_api.dll";
    if (GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES) return w;
  }
  return L"";
}
int WINAPI wWinMain(HINSTANCE in, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HMODULE vr = LoadLibraryW(runtimeDir().c_str()); if (!vr) { MessageBoxW(0, L"SteamVR was not found.", L"Neo 3 Link mirror", MB_ICONERROR); return 1; }
  auto init = (uint32_t(*)(int *, int, const char *))GetProcAddress(vr, "VR_InitInternal2"); auto down = (void (*)())GetProcAddress(vr, "VR_ShutdownInternal"); auto get = (void *(*)(const char *, int *))GetProcAddress(vr, "VR_GetGenericInterface");
  WNDCLASSW c{}; c.style = CS_DBLCLKS; c.lpfnWndProc = proc; c.hInstance = in; c.hCursor = LoadCursor(0, IDC_ARROW); c.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); c.lpszClassName = L"n3ldp_mirror"; RegisterClassW(&c);
  HWND h = CreateWindowW(c.lpszClassName, L"Neo 3 Link mirror - waiting for SteamVR", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 916, 939, 0, 0, in, 0);
  ID3D11Device *d = 0; ID3D11DeviceContext *x = 0; IDXGISwapChain *sc = 0; ID3D11RenderTargetView *rt = 0; ID3D11VertexShader *vs = 0; ID3D11PixelShader *ps = 0; ID3D11SamplerState *sm = 0; ID3D11Buffer *cb = 0;
  DXGI_SWAP_CHAIN_DESC s{}; s.BufferCount = 2; s.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; s.OutputWindow = h; s.SampleDesc.Count = 1; s.Windowed = TRUE; s.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  if (FAILED(D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &s, &sc, &d, 0, &x))) return 2;
  const char *src = "cbuffer C{float2 k;float g;};Texture2D t;SamplerState s;struct V{float4 p:SV_Position;float2 u:T;};V v(uint i:SV_VertexID){V o;float2 q=float2(i&1,i>>1);o.u=(q*2-1)*k*.5+.5;o.p=float4(q.x*2-1,1-q.y*2,0,1);return o;}"
                    "float4 f(V i):SV_Target{float3 c=t.Sample(s,i.u).rgb;if(g>0)c=c<.0031308?c*12.92:1.055*pow(max(c,1e-6),1/2.4)-.055;return float4(any(abs(i.u-.5)>.5)?0:c,1);}";
  ID3DBlob *b = 0, *er = 0; if (FAILED(D3DCompile(src, strlen(src), 0, 0, 0, "v", "vs_5_0", 0, 0, &b, &er))) return 3; d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &vs);
  if (FAILED(D3DCompile(src, strlen(src), 0, 0, 0, "f", "ps_5_0", 0, 0, &b, &er))) return 4; d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &ps);
  D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX; d->CreateSamplerState(&sd, &sm);
  D3D11_BUFFER_DESC bd{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}; d->CreateBuffer(&bd, 0, &cb);
  void **sys = 0, **comp = 0; ID3D11ShaderResourceView *view[2]{}; float gamma = 0; ULONGLONG next = 0; UINT W = 1, H = 1; int shown = -1, e = 0;
  auto drop = [&] { for (auto &v : view) if (v) { if (comp) ((void (*)(void *))comp[34])(v); v = 0; } if (sys) down(); sys = comp = 0; shown = -1; SetWindowTextW(h, L"Neo 3 Link mirror - waiting for SteamVR"); };
  for (MSG m;;) {
    while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) { drop(); return 0; } TranslateMessage(&m); DispatchMessageW(&m); }
    if (!sys && GetTickCount64() > next) { // Background: attaches to a running SteamVR, never starts one
      next = GetTickCount64() + 2000; init(&e, 3, 0);
      if (!e) { sys = (void **)get("FnTable:IVRSystem_022", &e); comp = (void **)get("FnTable:IVRCompositor_027", &e); if (!sys || !comp) { sys = comp = 0; down(); } }
    }
    if (sys) { uint8_t ev[128]; while (((bool (*)(void *, uint32_t))sys[29])(ev, 64)) if (*(uint32_t *)ev == 700) { ((void (*)())sys[43])(); drop(); next = GetTickCount64() + 8000; break; } }
    if (IsIconic(h)) { Sleep(100); continue; }
    if (sys && !view[g_eye]) {
      if (((int (*)(int, void *, void **))comp[33])(g_eye, d, (void **)&view[g_eye])) view[g_eye] = 0, Sleep(200);
      else { D3D11_SHADER_RESOURCE_VIEW_DESC q; view[g_eye]->GetDesc(&q); gamma = q.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || q.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || q.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 1.f : 0.f; }
    }
    if (sys && shown != g_eye) { shown = g_eye; SetWindowTextW(h, g_eye ? L"Neo 3 Link mirror - right eye" : L"Neo 3 Link mirror - left eye"); }
    if (g_size) { g_size = false; RECT r; GetClientRect(h, &r); W = std::max<LONG>(r.right, 1); H = std::max<LONG>(r.bottom, 1); if (rt) rt->Release(), rt = 0; x->ClearState(); sc->ResizeBuffers(0, W, H, DXGI_FORMAT_UNKNOWN, 0); ID3D11Texture2D *t; sc->GetBuffer(0, IID_PPV_ARGS(&t)); d->CreateRenderTargetView(t, 0, &rt); t->Release(); }
    float black[4]{}; x->ClearRenderTargetView(rt, black);
    if (view[g_eye]) { // the field of view is square: fill the window, cutting the longer side, never stretching
      float k[4] = {W >= H ? 1.f : (float)W / H, W >= H ? (float)H / W : 1.f, gamma, 0}; x->UpdateSubresource(cb, 0, 0, k, 0, 0);
      D3D11_VIEWPORT vp{0, 0, (float)W, (float)H, 0, 1}; x->RSSetViewports(1, &vp); x->OMSetRenderTargets(1, &rt, 0); x->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
      x->VSSetShader(vs, 0, 0); x->PSSetShader(ps, 0, 0); x->VSSetConstantBuffers(0, 1, &cb); x->PSSetConstantBuffers(0, 1, &cb); x->PSSetSamplers(0, 1, &sm); x->PSSetShaderResources(0, 1, &view[g_eye]); x->Draw(4, 0);
      ID3D11ShaderResourceView *none = 0; x->PSSetShaderResources(0, 1, &none);
    }
    sc->Present(0, 0); Sleep(sys ? 15 : 100);
  }
}
