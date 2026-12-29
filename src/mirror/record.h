// Writes the mirror's picture and the PC's sound into an MP4, with the graphics card's own video encoder where there is
// one.
#pragma once
#include <windows.h>
#include <audioclient.h>
#include <codecapi.h>
#include <d3d11.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmdeviceapi.h>
#include "mix.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib, "mfplat")
#pragma comment(lib, "mfreadwrite")
#pragma comment(lib, "mfuuid")
#pragma comment(lib, "ole32")

struct Recorder {
  static constexpr int kPool = 24, kRate = 48000;
  IMFSinkWriter *w = 0;
  IMFDXGIDeviceManager *man = 0;
  DWORD vs = 0, as = 0;
  UINT W = 0, H = 0;
  LONGLONG last = -1;
  std::wstring file;
  bool sound = false;
  std::string why;

  struct Tex {
    ID3D11Texture2D *t = 0;
    ID3D11RenderTargetView *y = 0, *c = 0;
  } pool[kPool];

  int at = 0;
  std::mutex mu;
  std::thread th;
  std::atomic<bool> run{false};
  std::atomic<int> lost{0};
  double zero = 0;

  static HRESULT format(IMFMediaType *t, const GUID &sub, UINT W, UINT H) {
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    t->SetGUID(MF_MT_SUBTYPE, sub);
    t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(t, MF_MT_FRAME_SIZE, W, H);
    MFSetAttributeRatio(t, MF_MT_FRAME_RATE, 60, 1);
    MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
    t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
    t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    return t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
  }

  // takes a third of a second, so not on the thread that draws
  bool prepare(ID3D11Device *d, const std::wstring &path, UINT w_, UINT h_, bool withSound) {
    static HRESULT mf = MFStartup(MF_VERSION);
    if (FAILED(mf)) {
      why = "Windows has no media features";
      return false;
    }
    W = w_;
    H = h_;
    file = path;
    last = -1;
    sound = withSound;
    lost = 0;
    UINT token;
    IMFAttributes *a = 0;
    IMFMediaType *o = 0, *i = 0;
    HRESULT r = MFCreateDXGIDeviceManager(&token, &man);
    if (SUCCEEDED(r)) r = man->ResetDevice(d, token);
    if (SUCCEEDED(r)) r = MFCreateAttributes(&a, 4);
    if (SUCCEEDED(r)) {
      a->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, man);
      a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
      a->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
      r = MFCreateSinkWriterFromURL(path.c_str(), 0, a, &w);
    }
    if (a) a->Release();
    if (SUCCEEDED(r)) {
      MFCreateMediaType(&o);
      format(o, MFVideoFormat_H264, W, H);
      o->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)(W * (double)H * 60 * .16));
      o->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
      r = w->AddStream(o, &vs);
      o->Release();
    }
    if (SUCCEEDED(r)) {
      MFCreateMediaType(&i);
      format(i, MFVideoFormat_NV12, W, H);
      r = w->SetInputMediaType(vs, i, 0);
      i->Release();
    }
    if (SUCCEEDED(r) && sound) {
      MFCreateMediaType(&o);
      audio(o, MFAudioFormat_AAC);
      o->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
      r = w->AddStream(o, &as);
      o->Release();
      if (SUCCEEDED(r)) {
        MFCreateMediaType(&i);
        audio(i, MFAudioFormat_PCM);
        i->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        i->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kRate * 4);
        r = w->SetInputMediaType(as, i, 0);
        i->Release();
      }
    }
    if (SUCCEEDED(r)) r = w->BeginWriting();
    for (auto &p : pool)
      if (SUCCEEDED(r)) {
        D3D11_TEXTURE2D_DESC t{W,
                               H,
                               1,
                               1,
                               DXGI_FORMAT_NV12,
                               {1, 0},
                               D3D11_USAGE_DEFAULT,
                               D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
                               0,
                               0};
        r = d->CreateTexture2D(&t, 0, &p.t);
        if (FAILED(r)) break;
        D3D11_RENDER_TARGET_VIEW_DESC v{DXGI_FORMAT_R8_UNORM, D3D11_RTV_DIMENSION_TEXTURE2D};
        r = d->CreateRenderTargetView(p.t, &v, &p.y);
        v.Format = DXGI_FORMAT_R8G8_UNORM;
        if (SUCCEEDED(r)) r = d->CreateRenderTargetView(p.t, &v, &p.c);
      }
    if (FAILED(r)) {
      char z[60];
      sprintf_s(z, "the video encoder refused (%08lX)", (unsigned long)r);
      why = z;
      free();
      DeleteFileW(path.c_str());
      return false;
    }
    return true;
  }

  // zero_: the moment, in seconds of the performance counter, that is 0:00 in the video
  void begin(double zero_) {
    zero = zero_;
    if (sound) {
      run = true;
      th = std::thread([this] { hear(); });
    }
  }

  static void audio(IMFMediaType *t, const GUID &sub) {
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    t->SetGUID(MF_MT_SUBTYPE, sub);
    t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kRate);
    t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
    t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
  }

  Tex *next() { // a picture the encoder has let go of: then only our own three references are left
    for (int i = 0; i < kPool; i++) {
      auto &p = pool[(at + i) % kPool];
      p.t->AddRef();
      if (p.t->Release() <= 3) {
        at = (at + i + 1) % kPool;
        return &p;
      }
    }
    lost++;
    return 0;
  }

  void picture(Tex *p, LONGLONG number) { // number counts 1/60 s
    if (!w || number <= last) return;
    last = number;
    IMFMediaBuffer *b = 0;
    IMFSample *s = 0;
    if (FAILED(MFCreateDXGISurfaceBuffer(__uuidof(ID3D11Texture2D), p->t, 0, FALSE, &b))) {
      lost++;
      return;
    }
    DWORD n = 0;
    IMF2DBuffer *two = 0;
    if (SUCCEEDED(b->QueryInterface(&two))) two->GetContiguousLength(&n), two->Release();
    b->SetCurrentLength(n);
    MFCreateSample(&s);
    s->AddBuffer(b);
    s->SetSampleTime(number * 10000000 / 60);
    s->SetSampleDuration((number + 1) * 10000000 / 60 - number * 10000000 / 60);
    {
      std::lock_guard<std::mutex> l(mu);
      if (FAILED(w->WriteSample(vs, s))) lost++;
    }
    s->Release();
    b->Release();
  }

  void put(LONGLONG first, const BYTE *data, UINT32 n) { // sound, in samples since 0:00; no data means silence
    while (n) {
      UINT32 k = std::min<UINT32>(n, 4800);
      IMFMediaBuffer *b;
      IMFSample *s;
      BYTE *q;
      MFCreateMemoryBuffer(k * 4, &b);
      b->Lock(&q, 0, 0);
      if (data)
        memcpy(q, data, k * 4), data += k * 4;
      else
        memset(q, 0, k * 4);
      b->Unlock();
      b->SetCurrentLength(k * 4);
      MFCreateSample(&s);
      s->AddBuffer(b);
      s->SetSampleTime(first * 10000000 / kRate);
      s->SetSampleDuration((LONGLONG)k * 10000000 / kRate);
      {
        std::lock_guard<std::mutex> l(mu);
        w->WriteSample(as, s);
      }
      s->Release();
      b->Release();
      first += k;
      n -= k;
    }
  }

  static double now() {
    LARGE_INTEGER a, f;
    QueryPerformanceCounter(&a);
    QueryPerformanceFrequency(&f);
    return (double)a.QuadPart / f.QuadPart;
  }

  std::atomic<int> game{100}, mic{100};
  std::atomic<int> heard[2]{}; // volumes in percent, while recording too; heard: loudest of late, for the meter

  struct Ear { // one of Windows' two standard devices: 0 what is played, 1 the microphone
    bool isMic;
    IMMDevice *d = 0;
    IAudioClient *c = 0;
    IAudioCaptureClient *k = 0;
    double again = 0;
    LONGLONG have = 0;
    bool any = false;

    void shut() {
      if (c) c->Stop();
      if (k) k->Release();
      if (c) c->Release();
      if (d) d->Release();
      k = 0;
      c = 0;
      d = 0;
      any = false;
    }

    void open(IMMDeviceEnumerator *e) {
      if (k || now() < again) return;
      again = now() + 1;
      WAVEFORMATEX f{WAVE_FORMAT_PCM, 2, kRate, kRate * 4, 4, 16, 0};
      const DWORD how = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY |
                        (isMic ? 0 : AUDCLNT_STREAMFLAGS_LOOPBACK);
      if (FAILED(e->GetDefaultAudioEndpoint(isMic ? eCapture : eRender, eConsole, &d)) ||
          FAILED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, 0, (void **)&c)) ||
          FAILED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, how, 2000000, 0, &f, 0)) ||
          FAILED(c->GetService(IID_PPV_ARGS(&k))) || FAILED(c->Start()))
        shut();
    }

    void read(Mix &mix, double zero, float loud, std::atomic<int> &peak) { // adds what has come in to the mix,
      int most = 0;
      while (k) {
        UINT32 n = 0;
        if (FAILED(k->GetNextPacketSize(&n))) {
          shut();
          break;
        }
        if (!n) break;
        BYTE *p;
        DWORD fl;
        UINT64 pos, q;
        if (FAILED(k->GetBuffer(&p, &n, &fl, &pos, &q))) {
          shut();
          break;
        }
        LONGLONG first =
            fl & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR && any ? have : (LONGLONG)std::llround((q * 1e-7 - zero) * kRate);
        if (any && std::llabs(first - have) < kRate / 25) first = have;
        any = true;
        have = first + n; // its own clock is even enough; only a real gap is put right
        if (!(fl & AUDCLNT_BUFFERFLAGS_SILENT)) most = std::max(most, mix.add(first, (const short *)p, n, loud));
        k->ReleaseBuffer(n);
      }
      peak = std::max(most, peak * 9 / 10);
    }
  };

  // what Windows plays on its standard output, the headset's included, and its standard microphone. While nothing plays
  // Windows sends nothing: that stays silence
  void hear() {
    CoInitializeEx(0, COINIT_MULTITHREADED);
    Mix mix;
    std::vector<short> out;
    IMMDeviceEnumerator *e = 0;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), 0, CLSCTX_ALL, IID_PPV_ARGS(&e));
    Ear ear[2]{{false}, {true}};
    heard[0] = heard[1] = 0;
    auto give = [&](LONGLONG upTo) {
      const LONGLONG first = mix.base;
      mix.take(upTo, out);
      if (!out.empty()) put(first, (const BYTE *)out.data(), (UINT32)(out.size() / 2));
    };
    while (run) {
      for (auto &a : ear) {
        const int v = a.isMic ? mic : game;
        if (e && v > 0) a.open(e);
        if (v <= 0 && a.k) a.shut();
        a.read(mix, zero, v / 100.f, heard[a.isMic]);
      }
      give((LONGLONG)((now() - zero - .35) * kRate));
      Sleep(10);
    }
    give(std::min<LONGLONG>(mix.base + kRate * 5, (last + 1) * (LONGLONG)kRate / 60));
    for (auto &a : ear) a.shut();
    if (e) e->Release();
    CoUninitialize();
  }

  void free() {
    for (auto &p : pool) {
      if (p.c) p.c->Release();
      if (p.y) p.y->Release();
      if (p.t) p.t->Release();
      p = {};
    }
    if (w) w->Release();
    if (man) man->Release();
    w = 0;
    man = 0;
  }

  bool stop() {
    if (!w) return false;
    run = false;
    if (th.joinable()) th.join();
    HRESULT r = last < 0 ? E_FAIL : w->Finalize();
    free();
    if (FAILED(r)) {
      char z[60];
      sprintf_s(z, "the video could not be finished (%08lX)", (unsigned long)r);
      why = z;
      if (last < 0) DeleteFileW(file.c_str());
      return false;
    }
    return true;
  }
};
