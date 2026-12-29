// Sharpening and colours, Windows only. Off (the default) means none of this is loaded.
//
// SteamVR offers drivers a place in its compositor (IVRCompositorPluginProvider), but only next to a "display redirect"
// device, made for wireless adapters. We add such a device without a display of its own, so SteamVR loads us and goes
// on showing the picture itself. There is no call for changing the picture, so the plug-in watches Direct3D: the
// compositor draws both eyes onto the panel's surface and then lets go of it. That is the moment for one more pass over
// it. Only entries in Direct3D's function tables in memory are changed, no code and no files.
#pragma once
#include <d3d11.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include "core.h"
#include "openvr_min.h"
#include "picture_shader.h"
#pragma comment(lib, "d3d11.lib")

namespace n3l {
struct PictureValues {
  float sharpness = 0, brightness = 1, contrast = 1, saturation = 1, vibrance = 0;
  int width = 0, eye = 0, unused = 0; // as in picture.hlsl

  static PictureValues from(const Config &c) {
    PictureValues v;
    if (c.num("pictureControls", 1) == 0) return v;
    v.sharpness = (float)std::clamp(c.num("sharpness", 0), 0.0, 1.0);
    v.brightness = (float)std::clamp(c.num("brightness", 1), 0.5, 1.5);
    v.contrast = (float)std::clamp(c.num("contrast", 1), 0.5, 1.5);
    v.saturation = (float)std::clamp(c.num("saturation", 1), 0.0, 2.0);
    v.vibrance = (float)std::clamp(c.num("vibrance", 0), -1.0, 1.0);
    return v;
  }

  bool neutral() const {
    return sharpness == 0 && brightness == 1 && contrast == 1 && saturation == 1 && vibrance == 0;
  }
};

// The driver in vrserver.exe hands the values to the plug-in in vrcompositor.exe, so a slider acts in the next picture.
struct PictureShare {
  struct Data {
    volatile LONG no;
    float v[5];
  };

  HANDLE h = nullptr;
  Data *d = nullptr;
  LONG seen = 0; // no: odd while being written

  static const char *name() { return "Local\\n3ldp_picture"; }

  bool open(bool make) {
    if (d) return true;
    h = make ? CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Data), name())
             : OpenFileMappingA(FILE_MAP_READ, FALSE, name());
    if (!h) return false;
    d = (Data *)MapViewOfFile(h, make ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, sizeof(Data));
    if (!d) CloseHandle(h), h = nullptr;
    return d != nullptr;
  }

  void write(const PictureValues &p) {
    if (!d) return;
    InterlockedOr(&d->no, 1);
    memcpy(d->v, &p, sizeof d->v);
    MemoryBarrier();
    InterlockedIncrement(&d->no);
  }

  bool read(PictureValues &p) { // true if there is something new
    if (!d) return false;
    const LONG a = d->no;
    if (a == seen || a & 1) return false;
    MemoryBarrier();
    float v[5];
    memcpy(v, d->v, sizeof v);
    MemoryBarrier();
    if (d->no != a) return false;
    memcpy(&p, v, sizeof v);
    seen = a;
    return true;
  }
};

class Picture {
  typedef ID3D11DeviceContext Ctx;

  template <class T> struct Ref {
    T *p = nullptr;

    ~Ref() {
      if (p) p->Release();
    }

    T **operator&() { return &p; }

    T *operator->() const { return p; }

    explicit operator bool() const { return p; }

    void drop() {
      if (p) p->Release();
      p = nullptr;
    }
  };

  typedef HRESULT(STDMETHODCALLTYPE *NewContext)(ID3D11Device *, UINT, Ctx **);
  typedef void(STDMETHODCALLTYPE *SetTargets)(Ctx *, UINT, ID3D11RenderTargetView *const *, ID3D11DepthStencilView *);

  enum { kNewContext = 27, kSetTargets = 33 }; // places in Direct3D's tables

  static inline NewContext newContext_;
  static inline SetTargets setTargets_;
  std::mutex lock_;
  PictureValues now_;
  std::atomic<bool> idle_{true}, broken_{false};
  bool window_ = false, told_ = false;
  std::filesystem::path ini_;
  std::filesystem::file_time_type at_{};
  ULONGLONG next_ = 0;
  ID3D11Device *device_ = nullptr;
  Ref<ID3D11VertexShader> vs_;
  Ref<ID3D11PixelShader> ps_;
  Ref<ID3D11Buffer> values_;
  PictureValues made_;
  Ref<ID3D11Texture2D> copy_;
  Ref<ID3D11ShaderResourceView> view_;
  D3D11_TEXTURE2D_DESC size_{};
  Ref<ID3D11RenderTargetView> plain_;
  ID3D11Texture2D *plainOf_ = nullptr;
  UINT plainPart_ = 0;
  int passes_ = 0;
  ULONGLONG firstAt_ = 0;
  Ref<ID3D11RasterizerState> raster_;
  Ref<ID3D11DepthStencilState> depth_;

  static void *swap(void **entry, void *mine) {
    DWORD was;
    if (!VirtualProtect(entry, 8, PAGE_READWRITE, &was)) return nullptr;
    void *old = *entry;
    *entry = mine;
    VirtualProtect(entry, 8, was, &was);
    return old;
  }

  static HRESULT STDMETHODCALLTYPE onNewContext(ID3D11Device *d, UINT flags, Ctx **c) {
    HRESULT r = newContext_(d, flags, c);
    if (SUCCEEDED(r) && c && *c) get().watch(*c);
    return r;
  }

  static void STDMETHODCALLTYPE onSetTargets(Ctx *c, UINT n, ID3D11RenderTargetView *const *v,
                                             ID3D11DepthStencilView *d) {
    ID3D11RenderTargetView *to = n && v ? v[0] : nullptr;
    Picture &p = get();
    if (!p.broken_) p.leaves(c, to);
    setTargets_(c, n, v, d);
    if (!p.broken_ && to) p.arrives(c, to);
  }

  // The compositor draws the left eye, does other things, then draws the right eye. What follows differs: nothing, or
  // the right eye's picture for a mirror window or a recorder. So the pass runs as soon as both eyes are on the panel;
  // waiting for "nothing" left the picture unsharpened with such a window open.
  Ctx *on_ = nullptr;
  ID3D11RenderTargetView *panel_ = nullptr;
  ID3D11Resource *drawnOn_ = nullptr;
  D3D11_VIEWPORT eyeAt_{};
  int drawn_ = 0; // drawn_: 1 the upper eye, 2 the lower one

  bool isPanel(const D3D11_TEXTURE2D_DESC &k) const {
    return window_ ? k.BindFlags == D3D11_BIND_RENDER_TARGET : k.Width == 1920 && k.Height == 3664;
  }

  void arrives(Ctx *c, ID3D11RenderTargetView *v) {
    Ref<ID3D11Resource> r;
    v->GetResource(&r);
    Ref<ID3D11Texture2D> t;
    if (!r || FAILED(r->QueryInterface(&t))) return;
    D3D11_TEXTURE2D_DESC k;
    t->GetDesc(&k);
    if (!isPanel(k)) return;
    if (drawnOn_ != r.p) drawnOn_ = r.p, drawn_ = 0;
    on_ = c;
    panel_ = v;
    D3D11_VIEWPORT port[16];
    UINT n = 16;
    c->RSGetViewports(&n, port);
    eyeAt_ = n ? port[0] : D3D11_VIEWPORT{}; // set before the panel is, and changed again before it is let go
  }

  void leaves(Ctx *c, ID3D11RenderTargetView *to) {
    if (!panel_ || c != on_) {
      if (!to) pass(c);
      return;
    }
    if (to == panel_) return;
    const float h = eyeAt_.Height;
    drawn_ |= h <= 0 ? 3 : eyeAt_.TopLeftY >= h * .5f ? 2 : 1;
    panel_ = nullptr;
    if (drawn_ == 3 || !to) drawn_ = 0, pass(c);
  }

  // The panel's surface may be typeless or shown through an sRGB view. The pass works on the numbers as they go to the
  // panel, so it uses plain views of the same kind.
  static DXGI_FORMAT plain(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_B8G8R8X8_TYPELESS:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
    case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
  }

  void fail(const char *what) {
    if (!broken_.exchange(true)) say("picture adjustments switched off: %s", what);
  }

  PictureShare share_;

  void reload() { // what the driver hands over; the settings file, looked at once a second, only until then
    PictureValues s;
    if (share_.read(s)) set(s, window_);
    ULONGLONG t = GetTickCount64();
    if (t < next_) return;
    next_ = t + 1000;
    share_.open(false);
    if (share_.seen && !window_) return;
    std::error_code e;
    auto at = std::filesystem::last_write_time(ini_, e);
    if (e || at == at_) return;
    at_ = at;
    std::ifstream f(ini_, std::ios::binary);
    std::stringstream b;
    b << f.rdbuf();
    if (b.str().empty()) return;
    Config c;
    c.parse(b.str());
    set(share_.seen ? now_ : PictureValues::from(c), c.num("testWindow", 0) != 0);
  }

  bool prepare(ID3D11Device *d, const D3D11_TEXTURE2D_DESC &t, const PictureValues &v) {
    if (device_ && device_ != d) {
      fail("a second graphics device");
      return false;
    }
    if (!device_) {
      device_ = d;
      D3D11_RASTERIZER_DESC r{};
      r.FillMode = D3D11_FILL_SOLID;
      r.CullMode = D3D11_CULL_NONE;
      r.DepthClipEnable = TRUE;
      D3D11_DEPTH_STENCIL_DESC s{};
      if (FAILED(d->CreateVertexShader(kPicture_vs, sizeof kPicture_vs, nullptr, &vs_)) ||
          FAILED(d->CreatePixelShader(kPicture_ps, sizeof kPicture_ps, nullptr, &ps_)) ||
          FAILED(d->CreateRasterizerState(&r, &raster_)) || FAILED(d->CreateDepthStencilState(&s, &depth_))) {
        fail("shaders");
        return false;
      }
    }
    if (!copy_ || size_.Width != t.Width || size_.Height != t.Height || size_.Format != t.Format) {
      copy_.drop();
      view_.drop();
      size_ = t;
      D3D11_TEXTURE2D_DESC c = t;
      c.Format = plain(t.Format);
      c.ArraySize = c.MipLevels = 1;
      c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
      c.MiscFlags = 0;
      c.CPUAccessFlags = 0;
      c.Usage = D3D11_USAGE_DEFAULT;
      if (FAILED(d->CreateTexture2D(&c, nullptr, &copy_)) ||
          FAILED(d->CreateShaderResourceView(copy_.p, nullptr, &view_))) {
        fail("texture");
        return false;
      }
    }
    if (!values_ || memcmp(&made_, &v, sizeof v)) {
      values_.drop();
      made_ = v;
      D3D11_BUFFER_DESC b{sizeof v, D3D11_USAGE_IMMUTABLE, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
      D3D11_SUBRESOURCE_DATA i{&v, 0, 0};
      if (FAILED(d->CreateBuffer(&b, &i, &values_))) {
        fail("values");
        return false;
      }
    }
    return true;
  }

  void pass(Ctx *c) {
    reload();
    if (idle_) return;
    Ref<ID3D11RenderTargetView> target;
    Ref<ID3D11DepthStencilView> depthView;
    c->OMGetRenderTargets(1, &target, &depthView);
    if (!target) return;
    Ref<ID3D11Resource> r;
    target->GetResource(&r);
    Ref<ID3D11Texture2D> t;
    if (!r || FAILED(r->QueryInterface(&t))) return;
    D3D11_TEXTURE2D_DESC k;
    t->GetDesc(&k);
    D3D11_RENDER_TARGET_VIEW_DESC vd;
    target->GetDesc(&vd);
    if (!isPanel(k)) return;
    UINT mip = 0, slice = 0;
    if (vd.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D)
      mip = vd.Texture2D.MipSlice;
    else if (vd.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2DARRAY)
      mip = vd.Texture2DArray.MipSlice, slice = vd.Texture2DArray.FirstArraySlice;
    if (!told_)
      say("the panel's surface: %ux%u, format %d seen as %d, view %d, %u parts, %u sizes, %u samples, use %d, bind 0x%x, misc 0x%x",
          k.Width, k.Height, k.Format, vd.Format, vd.ViewDimension, k.ArraySize, k.MipLevels, k.SampleDesc.Count,
          k.Usage, k.BindFlags, k.MiscFlags);
    if (k.SampleDesc.Count != 1 || mip || plain(k.Format) == DXGI_FORMAT_UNKNOWN) {
      fail("unknown kind of surface");
      return;
    }
    const UINT part = D3D11CalcSubresource(mip, slice, k.MipLevels);
    D3D11_VIEWPORT port[16];
    UINT ports = 16;
    c->RSGetViewports(&ports, port);
    std::lock_guard l(lock_);
    PictureValues v = now_;
    v.width = (int)k.Width;
    v.eye = (int)(eyeAt_.Height > 0 && eyeAt_.Height * 2 <= k.Height ? eyeAt_.Height : k.Height / 2);
    Ref<ID3D11Device> d;
    c->GetDevice(&d);
    if (!prepare(d.p, k, v)) return;
    ID3D11RenderTargetView *one = target.p;
    // several surfaces take turns, each keeps its own picture, so ask again when it is another one
    if (vd.Format != plain(k.Format)) {
      if (!plain_ || plainOf_ != t.p || plainPart_ != part) {
        D3D11_RENDER_TARGET_VIEW_DESC w = vd;
        w.Format = plain(k.Format);
        plain_.drop();
        if (FAILED(d->CreateRenderTargetView(t.p, &w, &plain_))) {
          fail("no plain view of the surface");
          return;
        }
        plainOf_ = t.p;
        plainPart_ = part;
      }
      one = plain_.p;
    }
    if (!told_) {
      told_ = true;
      say("picture adjustments work on a %ux%u surface, %d per eye", k.Width, k.Height, v.eye);
    }
    if (!passes_++) firstAt_ = GetTickCount64();
    // should be the refresh rate
    else if (passes_ == 1001)
      say("picture adjustments: %.1f passes a second",
          1e6 / std::max<double>(1, (double)(GetTickCount64() - firstAt_)));
    // The compositor remembers what it has set, so everything touched here is put back.
    Ref<ID3D11InputLayout> layout;
    D3D11_PRIMITIVE_TOPOLOGY shape;
    Ref<ID3D11VertexShader> vs;
    Ref<ID3D11PixelShader> ps;
    Ref<ID3D11GeometryShader> gs;
    Ref<ID3D11HullShader> hs;
    Ref<ID3D11DomainShader> ds;
    Ref<ID3D11ShaderResourceView> view;
    Ref<ID3D11Buffer> values;
    Ref<ID3D11RasterizerState> raster;
    Ref<ID3D11BlendState> blend;
    float factor[4];
    UINT mask, stencil;
    Ref<ID3D11DepthStencilState> depth;
    c->IAGetInputLayout(&layout);
    c->IAGetPrimitiveTopology(&shape);
    c->VSGetShader(&vs, nullptr, nullptr);
    c->PSGetShader(&ps, nullptr, nullptr);
    c->GSGetShader(&gs, nullptr, nullptr);
    c->HSGetShader(&hs, nullptr, nullptr);
    c->DSGetShader(&ds, nullptr, nullptr);
    c->PSGetShaderResources(0, 1, &view);
    c->PSGetConstantBuffers(0, 1, &values);
    c->RSGetState(&raster);
    c->OMGetBlendState(&blend, factor, &mask);
    c->OMGetDepthStencilState(&depth, &stencil);
    D3D11_VIEWPORT all{0, 0, (float)k.Width, (float)k.Height, 0, 1};
    c->CopySubresourceRegion(copy_.p, 0, 0, 0, 0, t.p, part, nullptr);
    setTargets_(c, 1, &one, nullptr);
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vs_.p, nullptr, 0);
    c->PSSetShader(ps_.p, nullptr, 0);
    c->GSSetShader(nullptr, nullptr, 0);
    c->HSSetShader(nullptr, nullptr, 0);
    c->DSSetShader(nullptr, nullptr, 0);
    c->PSSetShaderResources(0, 1, &view_.p);
    c->PSSetConstantBuffers(0, 1, &values_.p);
    c->RSSetState(raster_.p);
    c->OMSetBlendState(nullptr, nullptr, ~0u);
    c->OMSetDepthStencilState(depth_.p, 0);
    c->RSSetViewports(1, &all);
    c->Draw(3, 0);
    c->PSSetShaderResources(0, 1, &view.p);
    c->PSSetConstantBuffers(0, 1, &values.p);
    c->IASetInputLayout(layout.p);
    c->IASetPrimitiveTopology(shape);
    c->VSSetShader(vs.p, nullptr, 0);
    c->PSSetShader(ps.p, nullptr, 0);
    c->GSSetShader(gs.p, nullptr, 0);
    c->HSSetShader(hs.p, nullptr, 0);
    c->DSSetShader(ds.p, nullptr, 0);
    c->RSSetState(raster.p);
    c->OMSetBlendState(blend.p, factor, mask);
    c->OMSetDepthStencilState(depth.p, stencil);
    if (ports) c->RSSetViewports(ports, port);
    setTargets_(c, 1, &target.p, depthView.p);
  }

public:
  void (*say)(const char *, ...) = [](const char *, ...) {};

  // never deleted: SteamVR may still draw while it closes
  static Picture &get() {
    static Picture *p = new Picture;
    return *p;
  }

  void set(const PictureValues &v, bool window) {
    std::lock_guard l(lock_);
    now_ = v;
    window_ = window;
    idle_ = v.neutral();
  }

  void watch(Ctx *c) {
    void **t = *(void ***)c;
    if (t[kSetTargets] != (void *)onSetTargets) {
      void *o = swap(t + kSetTargets, (void *)onSetTargets);
      if (o) setTargets_ = (SetTargets)o;
    }
  }

  bool start(const std::filesystem::path &ini) {
    HMODULE pin;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)&onSetTargets,
                       &pin);
    ini_ = ini;
    if (!ini.empty()) {
      next_ = 0;
      reload();
    }
    ID3D11Device *d;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &d,
                                 nullptr, nullptr))) {
      fail("Direct3D");
      return false;
    }
    if (!newContext_) newContext_ = (NewContext)swap(*(void ***)d + kNewContext, (void *)onNewContext);
    d->Release(); // every device shares this table; the compositor makes its own context a moment later
    if (!newContext_) fail("Direct3D's table");
    return newContext_ != nullptr;
  }

  bool working() const { return !broken_; }
};
} // namespace n3l
