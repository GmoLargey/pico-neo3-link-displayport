// Pictures of a USB camera on this PC, through Windows' Media Foundation. Its DLLs are loaded only when a camera is
// first switched on, and the camera is on only between open() and close().
#pragma once
#include "state.h"
#ifdef _WIN32
#include <initguid.h>
#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace {
template <class T> struct Com { // releases by itself
  T *p = nullptr;
  Com() = default;
  Com(const Com &) = delete;
  Com &operator=(const Com &) = delete;

  ~Com() { drop(); }

  void drop() {
    if (p) p->Release();
    p = nullptr;
  }

  T **out() {
    drop();
    return &p;
  }

  T *operator->() const { return p; }

  explicit operator bool() const { return p; }
};

struct Webcam { // one thread only
  uint32_t w = 0, h = 0;
  double fps = 0;
  std::string name;

  ~Webcam() { close(); }

  // the first camera whose name has `part` in it, giving NV12 pictures of w x h
  bool open(const std::string &part, uint32_t w_, uint32_t h_) {
    close();
    w = w_, h = h_;
    if (!load()) return fail("Media Foundation", GetLastError());
    HRESULT r = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    com_ = SUCCEEDED(r);
    if (FAILED(r = startup_(MF_VERSION, MFSTARTUP_LITE))) return fail("start", r);
    up_ = true;
    if (FAILED(r = find(part))) return fail("no camera of this name", r);
    steady(0);
    Com<IMFAttributes> a;
    attributes_(a.out(), 2);
    a->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING,
                 1); // MJPEG and other sizes become what is asked for
    if (FAILED(r = reader(source_.p, a.p, reader_.out()))) return fail("reader", r);
    if (FAILED(r = choose())) return fail("size", r);
    Com<IMFMediaType> t;
    type_(t.out());
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    t->SetUINT64(MF_MT_FRAME_SIZE, (uint64_t)w << 32 | h);
    t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (FAILED(r = reader_->SetCurrentMediaType(kVideo, nullptr, t.p))) return fail("picture format", r);
    return true;
  }

  // Waits for the next picture. 1: there is one, take() it; 0: none this time; -1: the camera is gone.
  int next() {
    DWORD flags = 0;
    LONGLONG at = 0;
    const HRESULT r = reader_->ReadSample(kVideo, 0, nullptr, &flags, &at, sample_.out());
    if (FAILED(r) || flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)) {
      fail("picture", r);
      return -1;
    }
    return sample_ ? 1 : 0;
  }

  bool take(uint8_t *to, uint32_t size) {
    Com<IMFMediaBuffer> b;
    Com<IMF2DBuffer> flat;
    if (FAILED(sample_->ConvertToContiguousBuffer(b.out()))) return false;
    if (SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(flat.out())))) return SUCCEEDED(flat->ContiguousCopyTo(to, size));
    BYTE *p = nullptr;
    DWORD n = 0;
    if (FAILED(b->Lock(&p, nullptr, &n))) return false;
    if (n >= size) memcpy(to, p, size);
    b->Unlock();
    return n >= size;
  }

  // seconds since the camera took the picture; 0 if it does not say
  double age() const {
    UINT64 at = 0;
    if (!sample_ || FAILED(sample_->GetUINT64(MFSampleExtension_DeviceTimestamp, &at))) return 0;
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    const double s = (double)t.QuadPart / f.QuadPart - at * 1e-7;
    return s > 0 && s < 2 ? s : 0;
  }

  void close() {
    if (slowed_) steady(1); // as it was, while the camera is still open
    slowed_ = false;
    sample_.drop();
    reader_.drop();
    if (source_) source_->Shutdown();
    source_.drop();
    if (up_) shutdown_();
    if (com_) CoUninitialize();
    up_ = com_ = false;
  }

private:
  static constexpr DWORD kVideo = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
  Com<IMFMediaSource> source_;
  Com<IMFSourceReader> reader_;
  Com<IMFSample> sample_;
  bool com_ = false, up_ = false, slowed_ = false;
  decltype(&MFStartup) startup_ = nullptr;
  decltype(&MFShutdown) shutdown_ = nullptr;
  decltype(&MFCreateAttributes) attributes_ = nullptr;
  decltype(&MFCreateMediaType) type_ = nullptr;
  decltype(&MFEnumDeviceSources) list_ = nullptr;
  decltype(&MFCreateSourceReaderFromMediaSource) reader = nullptr;

  bool fail(const char *what, HRESULT r) {
    static HRESULT last = S_OK; // it is tried every 3 seconds: say it once
    if (r != last) logf("webcam: %s (%08lx)", what, (unsigned long)r);
    last = r;
    return false;
  }

  bool load() {
    if (reader) return true;
    auto dll = [](const wchar_t *n) { return LoadLibraryExW(n, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); };
    const HMODULE plat = dll(L"mfplat.dll"), mf = dll(L"mf.dll"), rw = dll(L"mfreadwrite.dll");
    if (!plat || !mf || !rw) return false; // Windows N without the Media Feature Pack
    startup_ = (decltype(startup_))GetProcAddress(plat, "MFStartup");
    shutdown_ = (decltype(shutdown_))GetProcAddress(plat, "MFShutdown");
    attributes_ = (decltype(attributes_))GetProcAddress(plat, "MFCreateAttributes");
    type_ = (decltype(type_))GetProcAddress(plat, "MFCreateMediaType");
    list_ = (decltype(list_))GetProcAddress(mf, "MFEnumDeviceSources");
    if (!startup_ || !shutdown_ || !attributes_ || !type_ || !list_) return false;
    reader = (decltype(reader))GetProcAddress(rw, "MFCreateSourceReaderFromMediaSource");
    return reader != nullptr;
  }

  // In dim light webcams halve their pictures a second to get more light. 0: keep the speed, 1: allow that.
  void steady(LONG allow) {
    Com<IKsControl> k;
    if (FAILED(source_->QueryInterface(IID_PPV_ARGS(k.out())))) return;
    KSPROPERTY_CAMERACONTROL_S ask{}, v{}; // two of them: some cameras refuse one for both
    ask.Property.Set = PROPSETID_VIDCAP_CAMERACONTROL;
    ask.Property.Id = KSPROPERTY_CAMERACONTROL_AUTO_EXPOSURE_PRIORITY;
    ask.Property.Flags = KSPROPERTY_TYPE_GET;
    ULONG n = 0;
    if (FAILED(k->KsProperty(&ask.Property, sizeof ask, &v, sizeof v, &n)) || v.Value == allow) return;
    ask.Property.Flags = KSPROPERTY_TYPE_SET;
    ask.Value = allow;
    v = ask;
    if (SUCCEEDED(k->KsProperty(&ask.Property, sizeof ask, &v, sizeof v, &n))) slowed_ = !allow;
  }

  static std::string lower(std::string s) {
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
  }

  HRESULT find(const std::string &part) {
    Com<IMFAttributes> a;
    HRESULT r = attributes_(a.out(), 1);
    if (FAILED(r)) return r;
    a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    IMFActivate **all = nullptr;
    UINT32 n = 0;
    if (FAILED(r = list_(a.p, &all, &n))) return r;
    r = MF_E_NOT_FOUND;
    for (UINT32 i = 0; i < n; i++) {
      wchar_t *t = nullptr;
      UINT32 l = 0;
      char u[256] = "";
      if (r == MF_E_NOT_FOUND && SUCCEEDED(all[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &t, &l))) {
        WideCharToMultiByte(CP_UTF8, 0, t, -1, u, sizeof u - 1, nullptr, nullptr);
        CoTaskMemFree(t);
        if (lower(u).find(lower(part)) != std::string::npos) {
          name = u;
          r = all[i]->ActivateObject(IID_PPV_ARGS(source_.out()));
        }
      }
      all[i]->Release();
    }
    CoTaskMemFree(all);
    return r;
  }

  // the camera's own mode nearest to the wanted size, with 30 pictures a second or the next above
  HRESULT choose() {
    Com<IMFMediaType> best;
    double least = 1e30;
    for (DWORD i = 0;; i++) {
      Com<IMFMediaType> t;
      if (FAILED(reader_->GetNativeMediaType(kVideo, i, t.out()))) break;
      UINT64 size = 0, rate = 0;
      t->GetUINT64(MF_MT_FRAME_SIZE, &size);
      t->GetUINT64(MF_MT_FRAME_RATE, &rate);
      const double tw = (double)(size >> 32), th = (double)(uint32_t)size, d = (double)(uint32_t)rate;
      const double f = d ? (rate >> 32) / d : 0;
      if (!tw || !th) continue;
      const double cost =
          fabs(tw - w) + fabs(th - h) + 5000 * fabs(tw / th - (double)w / h) + (f < 29 ? 100 * (30 - f) : f - 29);
      if (cost >= least) continue;
      least = cost;
      fps = f;
      best.drop();
      std::swap(best.p, t.p);
    }
    return best ? reader_->SetCurrentMediaType(kVideo, nullptr, best.p) : MF_E_NOT_FOUND;
  }
};
} // namespace
#endif
