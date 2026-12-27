// The mirror window: the game's picture in its right shape (SteamVR's own mirror assumes eyes side by side, the Neo 3 Link's are stacked), held steady,
// in a shape for videos, with a recorder. It reads from SteamVR and never sends it anything, so the headset's picture cannot change.
// How it is held steady: steady.h. Recorder: record.h. The controls are a window of their own below the picture, so OBS records the picture alone.
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <d3d10.h>
#include <d3dcompiler.h>
#include <dwmapi.h>
#include <dxgi1_3.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "cardtime.h"
#include "record.h"
#include "runtime.h"
#include "steady.h"
#pragma comment(lib, "d3d11")
#pragma comment(lib, "d3dcompiler")
#pragma comment(lib, "dwmapi")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "user32")
#pragma comment(lib, "windowscodecs")
#pragma comment(lib, "winmm")
using namespace steady;
enum { Wide, Square, Tall, Whole }; enum { kDone = WM_APP, kSaid, kRecord = 101, kPhoto, kFolder };
static std::atomic<int> g_shape{Wide}, g_steady{50}, g_view{80}, g_level{0}, g_eye{0}, g_game{100}, g_mic{100}, g_stats{0}, g_w{1}, g_h{1}; static std::atomic<bool> g_stop{false}, g_small{false}, g_rec{false}, g_photo{false}, g_vr{false}; static std::atomic<double> g_since{0}; // g_since: when the recording began, 0 = none
static HWND g_win, g_bar; static std::mutex g_mu; static std::wstring g_said; static std::wstring g_home;
static double now() { return Recorder::now(); }
static void say(const std::wstring &t) { { std::lock_guard<std::mutex> l(g_mu); g_said = t; } PostMessageW(g_win, kSaid, 0, 0); }
static void note(const char *f, ...) { char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); SYSTEMTIME t; GetLocalTime(&t); static bool first = true; std::ofstream o(g_home + L"mirror.log", first ? std::ios::trunc : std::ios::app); first = false; char z[40]; sprintf_s(z, "%02d:%02d:%02d ", t.wHour, t.wMinute, t.wSecond); o << z << b << "\n"; }
static LONG WINAPI crashed(EXCEPTION_POINTERS *e) { // where, for a report: places in this program found on the stack, newest first (tools/build.sh keeps a map)
  char b[700]; auto base = (uintptr_t)GetModuleHandleW(0); auto nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew); const uintptr_t end = base + nt->OptionalHeader.SizeOfImage; wchar_t mod[MAX_PATH] = L"?"; HMODULE m = 0; if (GetModuleHandleExW(6, (LPCWSTR)e->ExceptionRecord->ExceptionAddress, &m)) GetModuleFileNameW(m, mod, MAX_PATH); const wchar_t *n_ = wcsrchr(mod, L'\\');
  int n = sprintf_s(b, "crashed, %08lX in %ls+%llx, from", e->ExceptionRecord->ExceptionCode, n_ ? n_ + 1 : mod, (unsigned long long)((uintptr_t)e->ExceptionRecord->ExceptionAddress - (uintptr_t)m)); auto s = (uintptr_t *)e->ContextRecord->Rsp; MEMORY_BASIC_INFORMATION r; VirtualQuery(s, &r, sizeof r); auto top = (uintptr_t *)((char *)r.BaseAddress + r.RegionSize); for (int k = 0; s < top && k < 24; s++) if (*s > base + 0x1000 && *s < end) n += sprintf_s(b + n, sizeof b - n, " %llx", (unsigned long long)(*s - base)), k++;
  note("%s", "");  std::ofstream(g_home + L"mirror.log", std::ios::app) << b << "\n"; return EXCEPTION_EXECUTE_HANDLER;
}
static std::wstring folder() { wchar_t e[MAX_PATH]; std::wstring s; if (GetEnvironmentVariableW(L"N3LDP_VIDEOS", e, MAX_PATH)) s = e; else { PWSTR p = 0; if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, 0, &p))) s = std::wstring(p) + L"\\Neo 3 Link"; CoTaskMemFree(p); } CreateDirectoryW(s.c_str(), 0); return s; }
static std::wstring fileName(const wchar_t *ext) { SYSTEMTIME t; GetLocalTime(&t); wchar_t b[80]; swprintf(b, 80, L"\\Neo 3 Link %04d-%02d-%02d %02d-%02d-%02d%s", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, ext); return folder() + b; }
static double aspect(int shape) { return shape == Wide ? 16. / 9 : shape == Tall ? 9. / 16 : 1; }
static std::atomic<double> g_edge{1.0724}; // tangent of the nearest edge of the game's picture
static std::atomic<double> g_round{1e9}; // tangent where the driver's hidden area begins
static void readRound(double t) { // from its settings, once a second
  static double next = 0; if (t < next) return; next = t + 1; std::ifstream f(g_home + L"n3ldp.ini"); std::string l; double v = 0; while (std::getline(f, l)) if (l.rfind("hiddenAreaSize", 0) == 0) if (auto e = l.find('='); e != l.npos) v = atof(l.c_str() + e + 1);
  g_round = v > 0 && v < 141 ? std::max(v, 80.) / 100 * 1.0724 : 1e9;
}
static View viewOf(int shape, int degrees, const Tangents &g) { if (shape == Whole) return {(g.r - g.l) / 2, (g.b - g.t) / 2}; double k = std::tan(degrees / 2. * kDeg); return fit(g, {shape == Tall ? k * 9 / 16 : k, shape == Wide ? k * 9 / 16 : k}); }
static int shownView() { if (g_shape == Whole) return g_view; Tangents g; g.round = g_round; const View f = viewOf(g_shape, g_view, g), v = g_level ? hold(g_edge, f) : f; return (int)std::lround(2 * std::atan(std::max(v.x, v.y)) / kDeg); } // with a straight horizon or a hidden area it is narrower
static void sizeOf(int shape, UINT &w, UINT &h) { w = shape == Wide ? 1920 : shape == Tall ? 1080 : 1440; h = shape == Wide ? 1080 : shape == Tall ? 1920 : 1440; }

#pragma pack(push, 4)
struct Timing { uint32_t size, frame, presents, mis, dropped, flags; double at; float ms[16]; float pose[12], v[3], w[3]; int r; bool ok, there; uint16_t pad; uint32_t more[2]; };
#pragma pack(pop)
struct Pose { float m[12], v[3], w[3]; int r; bool ok, there; };
enum { PosesReady = 11, RenderStart = 15 };

static const char *kShader = R"(
cbuffer C : register(b0) { float4 r0, r1, r2; float4 g; float4 v; };  // turn from the shown view to the head; tangents of the game's picture; tangents of the view, flags
Texture2D t : register(t0); SamplerState s : register(s0);
struct O { float4 p : SV_Position; float2 u : T; };
O vs(uint i : SV_VertexID) { O o; float2 q = float2(i & 1, i >> 1); o.u = q; o.p = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); return o; }
float3 enc(float3 c) { c = saturate(c); return c < .0031308 ? c * 12.92 : 1.055 * pow(max(c, 1e-6), 1 / 2.4) - .055; }
float3 dec(float3 c) { return c < .04045 ? c / 12.92 : pow(max((c + .055) / 1.055, 1e-6), 2.4); }
float4 take(O i) : SV_Target { float2 d = float2(ddx(i.u.x), ddy(i.u.y)) * .25; float3 c = 0; for (int k = 0; k < 4; k++) { float3 a = t.SampleLevel(s, i.u + d * float2(k & 1 ? 1 : -1, k & 2 ? 1 : -1), 0).rgb; c += v.z > 0 ? a : dec(a); } return float4(c / 4, 1); }
float tiny(O i) : SV_Target { float a = 0; for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { float2 q = (i.u - .5) * 1.2 + (float2(x, y) - 1.5) / 4 * (1.2 / 192); a += dot(enc(t.SampleLevel(s, float2((q.x - g.x) / (g.y - g.x), (q.y - g.z) / (g.w - g.z)), 0).rgb), float3(.3, .6, .1)); } return a / 16; }
float3 look(float2 u) { float3 a = float3((u.x * 2 - 1) * v.x, (1 - u.y * 2) * v.y, -1), d = float3(dot(r0.xyz, a), dot(r1.xyz, a), dot(r2.xyz, a)); float2 q = float2(d.x, -d.y) / max(-d.z, .01), p = float2((q.x - g.x) / (g.y - g.x), (q.y - g.z) / (g.w - g.z)); return any(abs(p - .5) > .5) || d.z > 0 ? 0 : enc(t.SampleLevel(s, p, 0).rgb); }
float4 show(O i) : SV_Target { return float4(look(i.u), 1); }
float luma(O i) : SV_Target { return (16 + 219 * dot(look(i.u), float3(.2126, .7152, .0722))) / 255; }
float2 chroma(O i) : SV_Target { float3 c = look(i.u); float y = dot(c, float3(.2126, .7152, .0722)); return (128 + 224 * float2((c.b - y) / 1.8556, (c.r - y) / 1.5748)) / 255; }
)";

struct Load { // what SteamVR measured for the last pictures; read, never asked for
  static constexpr int kN = 240; std::mutex mu; float ms[kN]{}, budget = 11.1f, game = 0, whole = 0, card = -1, cpu = 0, fps = 0; int at = 0, dropped = 0; bool lost[kN]{}, blind = false; std::deque<std::array<double, 5>> last; double shown = 0; // last: time, game, all, processor, dropped. blind: SteamVR's number is nonsense for this game (next to nothing, or below zero), the card's load has to do
  void add(const Timing &t, double hz) { std::lock_guard<std::mutex> l(mu); if (hz > 30) budget = (float)(1000 / hz); double c = std::max(0.f, t.ms[12] - t.ms[11]); last.push_back({t.at, t.ms[0], std::max(0.f, t.ms[2]), c, (double)t.dropped}); while (last.size() > 1 && t.at - last[0][0] > 1) last.pop_front(); ms[at] = !blind ? std::max(0.f, t.ms[2]) : card >= 0 && fps > 0 ? card * 1000 / fps : 0; lost[at] = t.dropped > 0; at = (at + 1) % kN; }
  void sum(double now_) { std::lock_guard<std::mutex> l(mu); if (now_ - shown < .5 || last.size() < 3) return; shown = now_; game = whole = cpu = 0; dropped = 0; for (auto &a : last) game += (float)a[1], whole += (float)a[2], cpu += (float)a[3], dropped += (int)a[4]; float n = (float)last.size(); game /= n; whole /= n; cpu /= n; fps = (float)((n - 1) / (last.back()[0] - last[0][0])); blind = game < (blind ? .6f : .35f); if (blind) whole = card >= 0 && fps > 0 ? card * 1000 / fps : -1; }
  void busy(double b) { std::lock_guard<std::mutex> l(mu); card = b < 0 ? -1.f : card < 0 ? (float)b : card + ((float)b - card) * .2f; }
  void clear() { std::lock_guard<std::mutex> l(mu); last.clear(); std::fill(ms, ms + kN, 0.f); std::fill(lost, lost + kN, false); fps = 0; }
};
static Load g_load; static std::atomic<int> g_heard[2]{};

struct Slot { ID3D11Texture2D *t = 0, *read = 0; ID3D11RenderTargetView *rt = 0; ID3D11ShaderResourceView *sv = 0; ID3D11Query *q = 0, *from = 0, *to = 0; double at = 0, done = 0; int state = 0; uint32_t frame = 0; std::vector<float> tiny; }; // state: 0 free, 1 being copied, 2 copied, 3 belongs to a frame
struct Node { Frame f; uint32_t presents = 1; Q cam; int slot = -1; };

static constexpr double kLate = .2; // the picture is shown at most this much later
struct Engine {
  double hz = 90;
  static constexpr int kSlots = 14; HMODULE vr = 0; uint32_t (*init)(int *, int, const char *) = 0; void (*down)() = 0; void *(*get)(const char *, int *) = 0; void **sys = 0, **comp = 0;
  ID3D11Device *d = 0; ID3D11DeviceContext *x = 0; IDXGISwapChain *sc = 0; ID3D11RenderTargetView *rt = 0, *smallRt = 0; ID3D11Texture2D *smallTex = 0; ID3D11VertexShader *vs = 0; ID3D11PixelShader *take = 0, *tiny = 0, *show = 0, *luma = 0, *chroma = 0; ID3D11SamplerState *sm = 0; ID3D11Buffer *cb = 0;
  ID3D11ShaderResourceView *mirror = 0; int eye = -1; bool linear = false; UINT native = 0; Tangents tan_; Slot slot[kSlots]; UINT side = 0; int W = 0, H = 0; double sized = 0;
  CardLoad load; Clock clock; Match match; std::vector<float> before; double beforeAt = 0; Camera cam; std::deque<Node> nodes; uint32_t seen = 0; double lastShown = 0, nextLoad = 0, step = 1 / 90., vsync = 1 / 90., lastCopy = 0, delay = .045, nextLook = 0, attached = 0, told = 0, least = 9, calm_ = 0; long copies = 0, same = 0; bool following = false, bare = false; float held[12]{}; uint32_t made = 0; int without = 0; int amount = -1, shape = -1, view = -1, level = -1; Recorder rec; double tick0 = 0, late0 = 0; std::thread work; std::atomic<int> filming{0}; bool good = false; // 0 no, 1 the encoder starts, 2 it is ready, 3 recording, 4 the file is being finished, 5 finished
  struct Shot { ID3D11Texture2D *t; ID3D11Query *q; UINT w, h; std::wstring file; }; std::vector<Shot> shots;

  ID3D11PixelShader *pixel(const char *n) { ID3DBlob *b = 0, *e = 0; ID3D11PixelShader *p = 0; if (FAILED(D3DCompile(kShader, strlen(kShader), 0, 0, 0, n, "ps_5_0", 0, 0, &b, &e))) { note("shader %s: %s", n, e ? (char *)e->GetBufferPointer() : "?"); return 0; } d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &p); b->Release(); return p; }
  bool open() {
    DXGI_SWAP_CHAIN_DESC s{}; s.BufferCount = 2; s.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; s.OutputWindow = g_win; s.SampleDesc.Count = 1; s.Windowed = TRUE; s.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; // not a flip mode: OBS's window capture (BitBlt, what "Automatic" picks) sees only black then
    if (FAILED(D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, D3D11_CREATE_DEVICE_VIDEO_SUPPORT | D3D11_CREATE_DEVICE_BGRA_SUPPORT, 0, 0, D3D11_SDK_VERSION, &s, &sc, &d, 0, &x)) && FAILED(D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &s, &sc, &d, 0, &x))) return false;
    { IDXGIDevice *g = 0; IDXGIAdapter *a = 0; DXGI_ADAPTER_DESC k{}; if (SUCCEEDED(d->QueryInterface(&g)) && SUCCEEDED(g->GetAdapter(&a))) a->GetDesc(&k); if (a) a->Release(); if (g) g->Release(); load.open(k.VendorId); }
    ID3D10Multithread *mt = 0; if (SUCCEEDED(x->QueryInterface(&mt))) mt->SetMultithreadProtected(TRUE), mt->Release(); // the video encoder works on its own threads
    IDXGIFactory *f = 0; if (SUCCEEDED(sc->GetParent(IID_PPV_ARGS(&f)))) f->MakeWindowAssociation(g_win, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES), f->Release();
    ID3DBlob *b = 0, *e = 0; if (FAILED(D3DCompile(kShader, strlen(kShader), 0, 0, 0, "vs", "vs_5_0", 0, 0, &b, &e))) return false; d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &vs); b->Release();
    take = pixel("take"); tiny = pixel("tiny"); show = pixel("show"); luma = pixel("luma"); chroma = pixel("chroma"); if (!take || !tiny || !show || !luma || !chroma) return false;
    D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX; d->CreateSamplerState(&sd, &sm); D3D11_BUFFER_DESC bd{80, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}; d->CreateBuffer(&bd, 0, &cb);
    D3D11_TEXTURE2D_DESC t{Match::kN, Match::kN, 1, 1, DXGI_FORMAT_R8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0}; d->CreateTexture2D(&t, 0, &smallTex); d->CreateRenderTargetView(smallTex, 0, &smallRt);
    for (auto &q : slot) { t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d->CreateTexture2D(&t, 0, &q.read); D3D11_QUERY_DESC k{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}; d->CreateQuery(&k, &q.q); k.Query = D3D11_QUERY_TIMESTAMP; d->CreateQuery(&k, &q.from); d->CreateQuery(&k, &q.to); q.tiny.resize((size_t)Match::kN * Match::kN); } return true;
  }
  void draw(ID3D11RenderTargetView *to, float X, float Y, float w, float h, ID3D11ShaderResourceView *from, ID3D11PixelShader *ps, Q rel, View v) {
    V a = rot(rel, {1, 0, 0}), b = rot(rel, {0, 1, 0}), c = rot(rel, {0, 0, 1}); float k[20] = {(float)a.x, (float)b.x, (float)c.x, 0, (float)a.y, (float)b.y, (float)c.y, 0, (float)a.z, (float)b.z, (float)c.z, 0, (float)tan_.l, (float)tan_.r, (float)tan_.t, (float)tan_.b, (float)v.x, (float)v.y, linear ? 1.f : 0.f, 0};
    x->UpdateSubresource(cb, 0, 0, k, 0, 0); D3D11_VIEWPORT vp{X, Y, w, h, 0, 1}; x->RSSetViewports(1, &vp); x->OMSetRenderTargets(1, &to, 0); x->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); x->VSSetShader(vs, 0, 0); x->PSSetShader(ps, 0, 0); x->PSSetConstantBuffers(0, 1, &cb); x->PSSetSamplers(0, 1, &sm); x->PSSetShaderResources(0, 1, &from); x->Draw(4, 0);
    ID3D11ShaderResourceView *none = 0; x->PSSetShaderResources(0, 1, &none); ID3D11RenderTargetView *no = 0; x->OMSetRenderTargets(1, &no, 0);
  }
  void forget() { nodes.clear(); for (auto &s : slot) s.state = 0; cam.reset(); match.clear(); before.clear(); following = false; }
  void makeSlots(UINT n) { for (auto &s : slot) { if (s.sv) s.sv->Release(); if (s.rt) s.rt->Release(); if (s.t) s.t->Release(); s.t = 0; s.rt = 0; s.sv = 0; s.state = 0; D3D11_TEXTURE2D_DESC t{n, n, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0}; if (FAILED(d->CreateTexture2D(&t, 0, &s.t))) continue; d->CreateRenderTargetView(s.t, 0, &s.rt); d->CreateShaderResourceView(s.t, 0, &s.sv); } side = n; for (auto &n_ : nodes) n_.slot = -1; match.clear(); before.clear(); }
  void letGo() { forget(); if (mirror && comp) ((void (*)(void *))comp[34])(mirror); mirror = 0; eye = -1; if (sys) down(); sys = comp = 0; clock = {}; match = {}; bare = false; without = 0; seen = 0; lastShown = 0; g_load.clear(); if (g_vr) { g_vr = false; say(L""); } }
  void attach() { // Background: attaches to a running SteamVR, never starts one
    int e = 0; init(&e, 3, 0); if (e) return; sys = (void **)get("FnTable:IVRSystem_022", &e); comp = (void **)get("FnTable:IVRCompositor_027", &e); if (!sys || !comp) { sys = comp = 0; down(); return; } attached = now(); told = 0; { int q = 0; float f = ((float (*)(uint32_t, int, int *))sys[22])(0, 2002, &q); if (f > 30) hz = f; } copies = same = 0; delay = .045; g_vr = true; say(L"");
  }
  bool openMirror() {
    int want = g_eye; if (mirror && want == eye) return true; if (mirror) ((void (*)(void *))comp[34])(mirror), mirror = 0; forget(); eye = want;
    if (((int (*)(int, void *, void **))comp[33])(eye, d, (void **)&mirror) || !mirror) { mirror = 0; return false; }
    D3D11_SHADER_RESOURCE_VIEW_DESC q; mirror->GetDesc(&q); linear = q.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || q.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || q.Format == DXGI_FORMAT_R16G16B16A16_FLOAT; ID3D11Resource *r; mirror->GetResource(&r); ID3D11Texture2D *t = 0; r->QueryInterface(&t); D3D11_TEXTURE2D_DESC k; t->GetDesc(&k); native = std::min(k.Width, k.Height); t->Release(); r->Release();
    float a[4] = {-1.0724f, 1.0724f, -1.0724f, 1.0724f}; ((void (*)(int, float *, float *, float *, float *))sys[2])(eye, a, a + 1, a + 2, a + 3); tan_ = {a[0], a[1], a[2], a[3], g_round}; return true;
  }
  View view_; double narrow = 0, viewAt = 0; // narrow: 0 to 1, a straight horizon needs a little more picture around the shown one and takes it gently
  void look_(double t) {
    readRound(t); tan_.round = g_round; g_edge = steady::least(tan_);
    const View v = viewOf(g_shape, g_view, tan_); if (g_shape == Whole) { view_ = v; narrow = g_level; viewAt = t; return; } narrow = viewAt == 0 ? (double)(int)g_level : std::clamp(narrow + (g_level ? 1 : -1) * std::min(t - viewAt, .1) / .5, 0., 1.); viewAt = t;
    const View h = hold(steady::least(tan_), v); const double k = narrow * narrow * (3 - 2 * narrow); view_ = {v.x + (h.x - v.x) * k, v.y + (h.y - v.y) * k};
  }
  double base() const { return bare ? 0 : clock.diff; } // from the records' clock to ours; positions seen live are on ours already
  void measure() { if (nodes.size() > 4) { size_t a = nodes.size() > 16 ? nodes.size() - 16 : 0; double p = 0; for (size_t i = a; i + 1 < nodes.size(); i++) p += nodes[i].presents; double v = (nodes.back().f.draw - nodes[a].f.draw) / std::max(p, 1.); if (v > .003 && v < .05) vsync = v; step = vsync * nodes.back().presents; } }
  void add(Node n) { n.cam = cam.step(n.f.draw, n.f.head, g_steady / 100., g_level != 0, tan_, view_); nodes.push_back(n); lastShown = now(); while (nodes.size() > 40) nodes.pop_front(); measure(); }
  void live(const float *m) { // without a game the records have no head position, but SteamVR still tells a new one for every picture of its own space
    if (!bare || !memcmp(held, m, 48)) return; memcpy(held, m, 48); Node n; n.f = {++made, now(), fromMatrix(m)}; if (nodes.empty() || n.f.draw > nodes.back().f.draw + .002) add(n);
  }
  void records() { // SteamVR's records of the last frames, oldest first
    std::vector<Timing> add_; for (uint32_t k = 0; k < 90; k++) { Timing t{}; t.size = sizeof t; if (!((bool (*)(Timing *, uint32_t))comp[8])(&t, k) || (seen && t.frame <= seen)) break; add_.push_back(t); if (!seen && k > 20) break; } if (add_.empty()) return; if (seen && add_[0].frame > seen + 200) forget(); seen = add_[0].frame;
    for (size_t k = add_.size(); k--;) { auto &t = add_[k]; without = t.ok ? 0 : without + 1; if (bare != (without > 20)) bare = !bare, forget(); if (!t.ok) continue; g_load.add(t, hz); clock.record(t.at + t.ms[PosesReady] / 1e3, t.pose); if (!t.presents || t.ms[RenderStart] == 0 || !clock.known) continue; // never shown
      Node n; n.f = {t.frame, t.at + t.ms[RenderStart] / 1e3, fromMatrix(t.pose)}; n.presents = t.presents; if (!nodes.empty() && n.f.draw <= nodes.back().f.draw) continue; add(n); }
  }
  int freeSlot() { int o = -1; for (int i = 0; i < kSlots; i++) if (!slot[i].state) return i; for (int i = 0; i < kSlots; i++) if (slot[i].state == 3 && (o < 0 || slot[i].at < slot[o].at)) o = i; if (o < 0) return -1; while (!match.pics.empty()) { int q = match.pics.front().slot; match.pics.pop_front(); if (q == o) break; slot[q].state = 0; } slot[o].state = 0; for (auto &n : nodes) if (n.slot == o) n.slot = -1; return o; }
  void copy(bool judged) { // the mirror's picture into one of ours, a little smaller
    int i = freeSlot(); if (i < 0 || !slot[i].rt) return; auto &s = slot[i]; s.at = now(); x->Begin(s.q); x->End(s.from); draw(s.rt, 0, 0, (float)side, (float)side, mirror, take, Q{}, View{}); x->End(s.to); if (judged) { draw(smallRt, 0, 0, (float)Match::kN, (float)Match::kN, s.sv, tiny, Q{}, View{}); x->CopyResource(s.read, smallTex); } x->End(s.q); x->Flush(); s.state = 1; copies++;
  }
  std::deque<double> card; // the graphics card's clock against ours, seen from the copies
  void when(Slot &s) { // the card may only get to a copy a good while later, behind the game's work: what counts is the moment it did
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT j{}; UINT64 a = 0, b = 0; s.done = now(); if (x->GetData(s.q, &j, sizeof j, 0) != S_OK || j.Disjoint || !j.Frequency || x->GetData(s.from, &a, 8, 0) != S_OK || x->GetData(s.to, &b, 8, 0) != S_OK || b < a) return;
    double from = (double)a / j.Frequency, to = (double)b / j.Frequency; if (!card.empty() && std::fabs(s.done - to - card.back()) > .5) card.clear(); card.push_back(s.done - to); if (card.size() > 200) card.pop_front(); if (card.size() < 20) return; double k = *std::min_element(card.begin(), card.end()); s.at = std::max(s.at, from + k); s.done = std::min(s.done, to + k + .0002);
  }
  void sort() { // which frame does each copied picture show?
    const int N = Match::kN; int order[kSlots]; for (int i = 0; i < kSlots; i++) order[i] = i; std::sort(order, order + kSlots, [&](int a, int b) { return slot[a].at < slot[b].at; }); bool news = false; std::vector<Frame> rec_;
    for (int i : order) { auto &s = slot[i]; if (s.state != 1) continue; // strictly one after the other: their order is what the matching goes by
      if (x->GetData(s.q, 0, 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) break; when(s); D3D11_MAPPED_SUBRESOURCE p; if (FAILED(x->Map(s.read, 0, D3D11_MAP_READ, 0, &p))) { s.state = 0; continue; } for (int y = 0; y < N; y++) for (int k = 0; k < N; k++) s.tiny[(size_t)y * N + k] = ((uint8_t *)p.pData)[y * p.RowPitch + k] / 255.f; x->Unmap(s.read, 0); s.state = 2;
      if (s.tiny == before && s.at - beforeAt < .1) { s.state = 0; same++; continue; } before = s.tiny; beforeAt = s.at; } // still the same picture: its place is needed for others
    for (int i : order) { auto &s = slot[i]; if (s.state != 2) continue;
      if (nodes.empty() || nodes.back().f.draw + base() - Match::kEarly <= s.at) { if (now() - s.at > .35) { s.state = 0; continue; } break; } // its record may still be to come
      if (rec_.empty()) for (auto &n : nodes) rec_.push_back(n.f), rec_.back().draw += base();
      bare ? match.even(i, s.at, s.tiny, rec_) : match.add(i, s.at, s.tiny, rec_); s.state = 3; news = true; }
    if (!news) return; while (match.pics.size() > 10) match.pics.pop_front(); // every new picture can also put the ones before it right
    bool used[kSlots]{}; for (auto &n : nodes) n.slot = -1; for (auto &p : match.pics) { used[p.slot] = true; for (auto &n : nodes) if (n.f.id == p.best) n.slot = p.slot; } for (int i = 0; i < kSlots; i++) if (slot[i].state == 3 && !used[i]) slot[i].state = 0;
  }
  bool choose(double t, Q &rel, int &s) { // the picture and the view for this moment
    const double diff = base(); int b = -1; for (int k = 0; k < (int)nodes.size(); k++) if (nodes[k].f.draw + diff > t) { b = k; break; } if (b == 0) return false; if (b < 0) { delay = std::min(delay + .0015, kLate); b = (int)nodes.size() - 1; } if (b < 1) return false;
    { double spare = nodes.back().f.draw + diff - t; if (spare < least) least = spare; if (t > calm_) { if (least > .012 && filming != 3) delay = std::max(delay - std::min(least - .008, .004), .03); least = 9; calm_ = t + 2; } } // closer to now again when the records come in time
    const double ta = nodes[b - 1].f.draw + diff, tb = nodes[b].f.draw + diff; Q c = mix(nodes[b - 1].cam, nodes[b].cam, std::clamp((t - ta) / (tb - ta), 0., 1.)); int best = -1; for (int k = 0; k < (int)nodes.size(); k++) if (nodes[k].slot >= 0 && (best < 0 || std::fabs(nodes[k].f.draw + diff - t) < std::fabs(nodes[best].f.draw + diff - t))) best = k;
    if (best < 0 || std::fabs(nodes[best].f.draw + diff - t) > .3) return false; if (std::fabs(nodes[best].f.draw + diff - t) > 1.2 * step) delay = std::min(delay + .0005, kLate); Q h = nodes[best].f.head; if (bare) for (auto &p : match.pics) if (p.slot == nodes[best].slot) h = p.head; rel = conj(h) * keep(tan_, view_, h, c, 0, cam.much); s = nodes[best].slot; return true;
  }
  bool f_() const { return filming == 3; }
  void saved() { double n = (rec.last + 1) / 60.; note("recorded %.1f s, %d pictures lost, picture %.0f ms behind the sound at the end, %s; %s", n, rec.lost.load(), (delay - late0) * 1e3, good ? "saved" : rec.why.c_str(), state().c_str()); wchar_t b[60]; swprintf(b, 60, L"Video saved (%d:%02d)", (int)n / 60, (int)n % 60); say(good ? b : L"The video couldn't be saved"); }
  void film(double t, ID3D11ShaderResourceView *from, Q rel, View v) { // once every 1/60 s, also without a picture
    rec.game = (int)g_game; rec.mic = (int)g_mic; g_heard[0] = f_() ? rec.heard[0].load() : 0; g_heard[1] = f_() ? rec.heard[1].load() : 0; int f = filming; if ((f == 2 || f == 5) && work.joinable()) work.join();
    if (f == 0 && g_rec) { UINT w, h; sizeOf(g_shape, w, h); filming = 1; bool snd = g_game > 0 || g_mic > 0; std::wstring p = fileName(L".mp4"); work = std::thread([this, w, h, snd, p] { CoInitializeEx(0, COINIT_MULTITHREADED); good = rec.prepare(d, p, w, h, snd); filming = 2; }); }
    if (f == 2 && !good) { note("%s", rec.why.c_str()); g_rec = false; filming = 0; say(L"Recording didn't start: " + std::wstring(rec.why.begin(), rec.why.end())); }
    else if (f == 2 && from) { tick0 = t; delay = std::min(delay + .02, kLate); late0 = delay; rec.begin(t - delay); g_since = t; filming = f = 3; note("recording %u x %u", rec.W, rec.H); say(L"Recording"); }
    if (f == 3 && !g_rec) { filming = 4; g_since = 0; work = std::thread([this] { CoInitializeEx(0, COINIT_MULTITHREADED); good = rec.stop(); filming = 5; }); return; }
    if (f == 5) { filming = 0; saved(); }
    if (f == 3 && from) if (auto *p = rec.next()) { draw(p->y, 0, 0, (float)rec.W, (float)rec.H, from, luma, rel, v); draw(p->c, 0, 0, (float)(rec.W / 2), (float)(rec.H / 2), from, chroma, rel, v); x->Flush(); rec.picture(p, std::llround((t - tick0) * 60)); }
  }
  void photo(ID3D11ShaderResourceView *from, Q rel, View v) {
    UINT w, h; sizeOf(g_shape, w, h); w = w * 4 / 3; h = h * 4 / 3; D3D11_TEXTURE2D_DESC t{w, h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0}; ID3D11Texture2D *a = 0, *b = 0; ID3D11RenderTargetView *r = 0; if (FAILED(d->CreateTexture2D(&t, 0, &a))) return; d->CreateRenderTargetView(a, 0, &r); draw(r, 0, 0, (float)w, (float)h, from, show, rel, v);
    t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d->CreateTexture2D(&t, 0, &b); x->CopyResource(b, a); D3D11_QUERY_DESC k{D3D11_QUERY_EVENT, 0}; ID3D11Query *q = 0; d->CreateQuery(&k, &q); x->End(q); x->Flush(); r->Release(); a->Release(); shots.push_back({b, q, w, h, fileName(L".png")});
  }
  void develop(Shot s_) { // the photo is there: into a file, beside everything else
    std::thread([this, b = s_.t, w = s_.w, h = s_.h, f = s_.file] { CoInitializeEx(0, COINIT_MULTITHREADED); D3D11_MAPPED_SUBRESOURCE p; std::vector<BYTE> px((size_t)w * h * 4); if (SUCCEEDED(x->Map(b, 0, D3D11_MAP_READ, 0, &p))) { for (UINT y = 0; y < h; y++) memcpy(&px[(size_t)y * w * 4], (BYTE *)p.pData + y * p.RowPitch, w * 4); x->Unmap(b, 0); } b->Release(); IWICImagingFactory *c = 0; IWICStream *s = 0; IWICBitmapEncoder *e = 0; IWICBitmapFrameEncode *o = 0; WICPixelFormatGUID k = GUID_WICPixelFormat32bppBGR; HRESULT r_ = CoCreateInstance(CLSID_WICImagingFactory, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&c));
      if (SUCCEEDED(r_)) r_ = c->CreateStream(&s); if (SUCCEEDED(r_)) r_ = s->InitializeFromFilename(f.c_str(), GENERIC_WRITE); if (SUCCEEDED(r_)) r_ = c->CreateEncoder(GUID_ContainerFormatPng, 0, &e); if (SUCCEEDED(r_)) r_ = e->Initialize(s, WICBitmapEncoderNoCache); if (SUCCEEDED(r_)) r_ = e->CreateNewFrame(&o, 0); if (SUCCEEDED(r_)) r_ = o->Initialize(0); if (SUCCEEDED(r_)) r_ = o->SetSize(w, h); if (SUCCEEDED(r_)) r_ = o->SetPixelFormat(&k);
      if (SUCCEEDED(r_)) { if (k == GUID_WICPixelFormat24bppBGR) { for (size_t i = 0; i < (size_t)w * h; i++) memmove(&px[i * 3], &px[i * 4], 3); r_ = o->WritePixels(h, w * 3, w * h * 3, px.data()); } else r_ = o->WritePixels(h, w * 4, w * h * 4, px.data()); } if (SUCCEEDED(r_)) r_ = o->Commit(); if (SUCCEEDED(r_)) r_ = e->Commit(); if (o) o->Release(); if (e) e->Release(); if (s) s->Release(); if (c) c->Release(); say(SUCCEEDED(r_) ? L"Photo saved" : L"The photo couldn't be saved"); }).detach();
  }
  void present(ID3D11ShaderResourceView *from, Q rel, View v, bool raw) {
    if (!g_small) { if (!rt || W != g_w || H != g_h) { W = g_w; H = g_h; sized = now(); if (rt) rt->Release(), rt = 0; x->ClearState(); sc->ResizeBuffers(0, W, H, DXGI_FORMAT_UNKNOWN, 0); ID3D11Texture2D *t = 0; sc->GetBuffer(0, IID_PPV_ARGS(&t)); if (t) d->CreateRenderTargetView(t, 0, &rt), t->Release(); }
      if (rt) { float black[4]{}; x->ClearRenderTargetView(rt, black); if (from) { double a = aspect(g_shape); int w = std::min(W, (int)std::lround(H * a)), h = std::min(H, (int)std::lround(W / a)); draw(rt, (float)((W - w) / 2), (float)((H - h) / 2), (float)w, (float)h, from, show, rel, v); } sc->Present(0, 0); } }
    if (!from) return; (void)raw; if (g_photo.exchange(false)) photo(from, rel, v);
    for (size_t i = 0; i < shots.size(); i++) if (x->GetData(shots[i].q, 0, 0, 0) == S_OK) { shots[i].q->Release(); develop(shots[i]); shots.erase(shots.begin() + i); break; }
  }
  void run() {
    CoInitializeEx(0, COINIT_MULTITHREADED); timeBeginPeriod(1); { PROCESS_POWER_THROTTLING_STATE k{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0}; if (!SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &k, sizeof k)) k.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED, SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &k, sizeof k); } // Windows 11 otherwise lets a covered window wait in steps of 16 ms
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    if (!open()) { MessageBoxW(0, L"The graphics card couldn't be opened.", L"Neo 3 Link mirror", MB_ICONERROR); PostMessageW(g_win, kDone, 0, 0); return; }
    double tick = now(), retry = 0;
    while (!g_stop) {
      double t = now(); if (!sys && t > retry) retry = t + 2, attach();
      if (sys) { uint8_t ev[128]; while (((bool (*)(void *, uint32_t))sys[29])(ev, 64)) if (*(uint32_t *)ev == 700) { ((void (*)())sys[43])(); letGo(); retry = now() + 8; break; } }
      if (g_small && !filming && !g_rec) { if (following) forget(); if (t >= tick) tick = t + .1; Sleep(50); continue; }
      const bool vr_ = sys && openMirror(), whole = g_shape == Whole; if (!vr_) { if (sys) Sleep(100); g_rec = false; }
      if (vr_) {
        look_(t); const View v = g_level && !whole ? hold(steady::least(tan_), viewOf(g_shape, g_view, tan_)) : viewOf(g_shape, g_view, tan_); double dense = 0; { double a = aspect(g_shape); int w = std::min((int)g_w, (int)std::lround(g_h * a)); UINT rw, rh; sizeOf(g_shape, rw, rh); dense = std::max<double>(g_small ? 0 : w, g_rec ? rw : 0) / (2 * v.x); }
        UINT n = std::clamp((UINT)(dense * (tan_.r - tan_.l) * 1.15), 512u, std::min(native, 3072u)) / 16 * 16; if (!side || (t - sized > .3 && (n > side * 1.08 || n < side * .8))) { if (filming != 3) makeSlots(n); }
        Pose a[1]{}, b[1]{}; if (!((int (*)(Pose *, uint32_t, Pose *, uint32_t))comp[3])(a, 1, b, 1) && a[0].ok) clock.live(now(), a[0].m), live(a[0].m);
        if (t >= nextLook) nextLook = t + .003, records(), g_load.sum(t); if (t >= nextLoad) nextLoad = t + .1, g_load.busy(load.busy()); const bool can = (bare || clock.known) && nodes.size() > 6 && t - lastShown < .4 && !whole;
        if (can != following) { if (!can) forget(); following = can; } if (can) { double last = nodes.back().f.draw + base(), due = last + std::ceil((lastCopy + .5 * vsync - last) / vsync) * vsync + .001; if (t >= due) { copy(true); lastCopy = std::floor((t - .001 - last) / vsync) * vsync + last + .001; } sort(); }
        if (t - attached > 12 && t - told > 60) told = t, note("%s", state().c_str());
      }
      if (t >= tick) { double show_ = tick; tick += 1 / 60.; if (t - tick > .05) tick += std::ceil((t - tick) * 60) / 60.;
        if (!vr_) film(t, 0, Q{}, View{1, 1}), present(0, Q{}, View{1, 1}, true), tick = std::max(tick, t + .1);
        else { Q rel; int s = -1; View v = view_; if (!(following && choose(show_ - delay, rel, s)) && !following) { int i = freeSlot(); if (i >= 0 && slot[i].rt) { draw(slot[i].rt, 0, 0, (float)side, (float)side, mirror, take, Q{}, View{}); slot[i].state = 0; s = i; rel = Q{}; } } // no records, or the whole picture wanted: as the game drew it
          film(show_, s >= 0 ? slot[s].sv : 0, rel, v); if (s >= 0) present(slot[s].sv, rel, v, !following); } }
      Sleep(sys ? 1 : 20);
    }
    g_rec = false; while (filming) { film(now(), 0, Q{}, View{1, 1}); Sleep(5); } // a video is finished before the window goes
    if (sys) note("closed; %s", state().c_str()); letGo(); timeEndPeriod(1); PostMessageW(g_win, kDone, 0, 0);
  }
  std::string state() { char b[480]; float gr, sv, fp; bool bl; { std::lock_guard<std::mutex> l(g_load.mu); gr = g_load.whole; sv = g_load.game; fp = g_load.fps; bl = g_load.blind; } sprintf_s(b, "%s%s, %ld copied, %ld the same again, %d matched (off by %.2f pixels), shown %.1f ms after its record, %.0f ms behind, a picture every %.1f ms, clock %s, %u x %u, graphics %.1f ms at %.0f fps%s (SteamVR %.1f)", following ? bare ? "steady without a game" : "steady" : "as drawn", bare ? (" (" + std::to_string(match.wait * 1e3).substr(0, 4) + " ms back)").c_str() : "", copies, same, match.count, match.worst, match.lag * 1e3, delay * 1e3, step * 1e3, clock.known ? "known" : "unknown", side, side, gr, fp, bl ? " by the card's load" : "", sv); return b; }
};

// --- settings, kept in mirror.ini
static struct { const char *n; std::atomic<int> *v; int lo, hi; } kKeys[] = {{"shape", &g_shape, 0, 3}, {"steady", &g_steady, 0, 100}, {"view", &g_view, 40, 90}, {"level", &g_level, 0, 1}, {"rightEye", &g_eye, 0, 1}, {"gameVolume", &g_game, 0, 100}, {"micVolume", &g_mic, 0, 200}, {"frameTime", &g_stats, 0, 1}};
static void load() { std::ifstream f(g_home + L"mirror.ini"); std::string l; while (std::getline(f, l)) for (auto &k : kKeys) { size_t q = l.find('='); if (q != std::string::npos && l.substr(0, l.find_last_not_of(" \t", q - 1) + 1) == k.n) *k.v = std::clamp(atoi(l.c_str() + q + 1), k.lo, k.hi); } }
static void save() { std::ofstream f(g_home + L"mirror.ini", std::ios::trunc); for (auto &k : kKeys) f << k.n << " = " << *k.v << "\n"; }

// --- windows
#include "bar.h"
int WINAPI wWinMain(HINSTANCE in, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); Engine e; e.vr = LoadLibraryW(runtimeDir().c_str()); if (!e.vr) { MessageBoxW(0, L"SteamVR was not found.", L"Neo 3 Link mirror", MB_ICONERROR); return 1; }
  wchar_t p[MAX_PATH]; GetModuleFileNameW(0, p, MAX_PATH); g_home = p; g_home = g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\..\\..\\"; load();
  e.init = (uint32_t(*)(int *, int, const char *))GetProcAddress(e.vr, "VR_InitInternal2"); e.down = (void (*)())GetProcAddress(e.vr, "VR_ShutdownInternal"); e.get = (void *(*)(const char *, int *))GetProcAddress(e.vr, "VR_GetGenericInterface");
  SetUnhandledExceptionFilter(crashed); openWindows(in); std::thread th([&] { e.run(); }); for (MSG m; GetMessageW(&m, 0, 0, 0) > 0;) TranslateMessage(&m), DispatchMessageW(&m); g_stop = true; th.join(); return 0;
}
