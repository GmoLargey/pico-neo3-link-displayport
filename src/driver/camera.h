// A camera for SteamVR's camera view (Room View): a USB camera on this PC (usbCamera in n3ldp.ini) or a test picture
// (testCamera). It is on only while SteamVR shows the view.
#pragma once
#include "state.h"
#include "view.h"
#include "webcam.h"

namespace {
struct Camera : vr::IVRCameraComponent {
  static constexpr double kFps = 30;       // of the test picture
  uint32_t cameraW_ = 640, cameraH_ = 480; // the camera's picture
  uint32_t W = 640, H = 480;               // and what SteamVR gets of it, which cannot change while it runs
  float focal_ = 457;                      // pixels
  CameraLook look_;                        // under lock_
  CameraView view_;                        // of the thread
  uint32_t viewed_ = ~0u;                  // the look view_ is made for
  std::vector<uint8_t> before_;
  bool film_ = false; // a USB camera, not the test picture
  std::string usb_;   // part of its name, empty: switched off since SteamVR started. Under lock_

  ~Camera() { stop(); }

  // Since SteamVR 2 its compositor takes the pictures from a queue of this name; Valve's own driver makes the same one
  static constexpr const char *kQueue = "/lighthouse/camera/raw_frames";
  vr::IVRBlockQueue *queues_ = nullptr;
  vr::IVRPaths *paths_ = nullptr;
  uint64_t queue_ = 0, path_[9]{};

  enum { Width, Height, Format, Sequence, Size, Time, Ticks, Rate, Elapsed };

  bool open() {
    static const char *const names[] = {"/width",
                                        "/height",
                                        "/format",
                                        "/frame_sequence",
                                        "/frame_size",
                                        "/frame_time_monotonic",
                                        "/server_time_ticks",
                                        "/delivery_rate",
                                        "/elapsed_time"};
    if (queue_) return true;
    queues_ = (vr::IVRBlockQueue *)g_ctx->GetGenericInterface(vr::IVRBlockQueue::Version);
    paths_ = (vr::IVRPaths *)g_ctx->GetGenericInterface(vr::IVRPaths::Version);
    if (!queues_ || !paths_) return false;
    for (int i = 0; i < 9; i++)
      if (paths_->StringToHandle(&path_[i], names[i])) return false;
    if (int32_t e = queues_->Create(&queue_, kQueue, bytes(format), 0x200, 4, 0)) {
      logf("camera queue: error %d", e);
      queue_ = 0;
      return false;
    }
    return tell<int32_t>(queue_, Width, W, 2) && tell<int32_t>(queue_, Height, H, 2) &&
           tell<int32_t>(queue_, Format, format, 2);
  }

  template <class T> bool tell(uint64_t where, int what, T v, uint32_t tag) {
    vr::PathWrite_t w{};
    w.ulPath = path_[what];
    w.pvBuffer = &v;
    w.unBufferSize = sizeof v;
    w.unTag = tag;
    return paths_->WritePathBatch(where, &w, 1) == 0 && w.eError == 0;
  }

  // `age`: seconds since the picture was taken.
  template <class F> void push(uint32_t n, double age, double fps, F fill) {
    uint64_t b = 0;
    void *to = nullptr;
    if (queues_->AcquireWriteOnlyBlock(queue_, &b, &to) || !to) {
      said("no free block in the queue", 0);
      return;
    }
    if (format == vr::CameraFormat_NV12 && viewed_ != looks_) {
      std::lock_guard l(lock_);
      viewed_ = looks_;
      view_.set(look_, cameraW_, cameraH_, {W, H, focal_});
    }
    if (format == vr::CameraFormat_NV12 && !view_.plain()) {
      before_.resize(cameraW_ * cameraH_ * 3 / 2);
      fill(before_.data());
      view_.apply(before_.data(), (uint8_t *)to);
    } else
      fill((uint8_t *)to);
    const double at = nowSeconds() - age;
    bool ok = tell<uint64_t>(b, Sequence, n + 1, 3);
    ok &= tell<int32_t>(b, Size, bytes(format), 2);
    ok &= tell<double>(b, Time, at, 7);
    ok &= tell<uint64_t>(b, Ticks, ticks(age), 3);
    ok &= tell<double>(b, Rate, fps, 7);
    ok &= tell<double>(b, Elapsed, at - started_, 7);
    if (!ok) said("what belongs to a picture was refused", 0);
    if (int32_t e = queues_->ReleaseWriteOnlyBlock(queue_, b)) said("block not taken back", e);
  }

  int32_t format = 0; // vr::CameraFormat_..., 0: no camera

  uint32_t bytes(int32_t f) const {
    return f == vr::CameraFormat_NV12     ? W * H * 3 / 2
           : f == vr::CameraFormat_RGB24  ? W * H * 3
           : f == vr::CameraFormat_YUYV16 ? W * H * 2
           : f == vr::CameraFormat_RGBX32 ? W * H * 4
                                          : 0;
  }

  // while SteamVR runs: another camera, none at all, shown in another way
  void follow(const std::string &usbName, const CameraLook &look) {
    {
      std::lock_guard l(lock_);
      if (!(look_ == look)) look_ = look, looks_++;
      if (usb_ == usbName) return;
      usb_ = usbName;
      change_++;
    }
    wake_.notify_all();
  }

  // usbName: "" none
  void describe(uint64_t c, int32_t f, const std::string &usbName, const CameraLook &look) {
#ifdef _WIN32
    film_ = !usbName.empty();
    if (film_) f = vr::CameraFormat_NV12, cameraW_ = 1280, cameraH_ = 720;
#endif
    const CameraFrame t =
        f == vr::CameraFormat_NV12 ? cameraFrame(look, cameraW_, cameraH_) : cameraFrame({}, cameraW_, cameraH_);
    W = t.w, H = t.h, focal_ = t.focal;
    follow(usbName, look);
    if (!bytes(f)) f = 0;
    format = f;
    setB(c, vr::Prop_HasCamera, f != 0);
    if (!f) return;
    setI(c, vr::Prop_NumCameras, 1);
    setI(c, vr::Prop_CameraFrameLayout, 1); // one picture
    setI(c, vr::Prop_CameraStreamFormat, f);
    setB(c, vr::Prop_AllowCameraToggle, true);
    const vr::HmdMatrix34_t m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -.06f}}}; // in front of the eyes, looking ahead
    setProp(c, vr::Prop_CameraToHeadTransform, m, 20);
    setProp(c, vr::Prop_CameraToHeadTransforms, m, 20); // SteamVR's compositor wants this one
    // Room View stays off below these: early HTC Vives had a faulty camera
    setU(c, vr::Prop_FPGAVersion, 0x104);
    setU(c, vr::Prop_FirmwareVersion, 0x56456BA0);
    setU(c, vr::Prop_CameraFirmwareVersion, 0x200040049);
    if (!open()) logf("SteamVR did not take the camera's pictures");
    logf("camera \"%s\" offered to SteamVR, %ux%u, format %d", film_ ? usbName.c_str() : "test picture", W, H, f);
  }

  bool GetCameraFrameDimensions(int32_t f, uint32_t *w, uint32_t *h) override {
    said("dimensions", f);
    if (w) *w = W;
    if (h) *h = H;
    return f == format;
  }

  bool GetCameraFrameBufferingRequirements(int *count, uint32_t *size) override {
    said("buffers wanted", 0);
    if (count) *count = 4;
    if (size) *size = bytes(format);
    return true;
  }

  // SteamVR still hands these over, but takes the pictures from the queue
  bool SetCameraFrameBuffering(int, void **, uint32_t) override { return true; }

  bool SetCameraVideoStreamFormat(int32_t f) override {
    said("format", f);
    return f == format;
  }

  int32_t GetCameraVideoStreamFormat() override { return format; }

  bool StartVideoStream() override {
    logf("camera: start");
    stop();
    sequence_ = 0;
    paused_ = false;
    started_ = nowSeconds();
    run_ = queue_ != 0;
    if (run_) thread_ = std::thread([this] { work(); });
    return run_;
  }

  void StopVideoStream() override { stop(); }

  bool IsVideoStreamActive(bool *paused, float *elapsed) override {
    if (paused) *paused = paused_;
    if (elapsed) *elapsed = run_ ? (float)(nowSeconds() - started_) : 0;
    return run_;
  }

  const vr::CameraVideoStreamFrame_t *GetVideoStreamFrame() override { return nullptr; }

  void ReleaseVideoStreamFrame(const vr::CameraVideoStreamFrame_t *) override {}

  bool SetAutoExposure(bool) override { return true; }

  bool PauseVideoStream() override {
    pause(true);
    return true;
  }

  bool ResumeVideoStream() override {
    pause(false);
    return true;
  }

  bool GetCameraDistortion(uint32_t, float u, float v, float *x, float *y) override {
    if (x) *x = u;
    if (y) *y = v;
    return true;
  }

  bool GetCameraProjection(uint32_t, int32_t, float n, float f, vr::HmdMatrix44_t *p) override {
    said("projection", 0);
    if (!p || f <= n) return false;
    *p = {};
    p->m[0][0] = 2 * focal_ / W;
    p->m[1][1] = 2 * focal_ / H;
    p->m[2][2] = -f / (f - n);
    p->m[2][3] = -n * f / (f - n);
    p->m[3][2] = -1;
    return true;
  }

  bool SetFrameRate(int, int) override { return true; }

  bool SetCameraVideoSinkCallback(vr::ICameraVideoSinkCallback *) override { return true; }

  bool GetCameraCompatibilityMode(int32_t *m) override {
    if (m) *m = 0;
    return true;
  }

  bool SetCameraCompatibilityMode(int32_t) override { return true; }

  bool GetCameraFrameBounds(int32_t type, uint32_t *l, uint32_t *t, uint32_t *w, uint32_t *h) override {
    said("bounds", type);
    if (l) *l = 0;
    if (t) *t = 0;
    if (w) *w = W;
    if (h) *h = H;
    return true;
  }

  bool GetCameraIntrinsics(uint32_t, int32_t type, vr::HmdVector2_t *focal, vr::HmdVector2_t *centre, int32_t *kind,
                           double *k) override {
    said("intrinsics", type);
    if (focal) *focal = {{focal_, focal_}};
    if (centre) *centre = {{W / 2.f, H / 2.f}};
    if (kind) *kind = 0; // no distortion
    if (k) std::fill(k, k + 8, 0.0);
    return true;
  }

  void stop() {
    {
      std::lock_guard l(lock_);
      run_ = false;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
  }

private:
  std::mutex lock_, saidLock_;
  std::condition_variable wake_;
  std::thread thread_;
  std::atomic<bool> run_{false}, paused_{false};
  std::atomic<uint32_t> sequence_{0}, change_{0}, looks_{0};
  double started_ = 0;
  std::vector<std::string> said_;

  void pause(bool p) {
    logf("camera: %s after %u pictures", p ? "pause" : "goes on", sequence_.load());
    {
      std::lock_guard l(lock_);
      paused_ = p;
    }
    wake_.notify_all();
  }

  void said(const char *what, int n) { // each question of SteamVR's once
    const std::string t = std::string(what) + " " + std::to_string(n);
    std::lock_guard l(saidLock_);
    if (std::find(said_.begin(), said_.end(), t) != said_.end()) return;
    said_.push_back(t);
    logf("camera: %s", t.c_str());
  }

  // sleeps; sooner awake if the view is closed
  void rest(double s) {
    std::unique_lock l(lock_);
    const uint32_t mine = change_;
    wake_.wait_for(l, std::chrono::duration<double>(s), [&] { return !run_ || paused_ || change_ != mine; });
  }

  void work() {
    while (run_) {
      if (paused_) {
        std::unique_lock l(lock_);
        wake_.wait(l, [&] { return !run_ || !paused_; });
      } else if (film_)
        film();
      else
        test();
    }
  }

  void test() {
    double next = nowSeconds();
    while (run_ && !paused_) {
      next = std::max(next + 1 / kFps, nowSeconds());
      rest(next - nowSeconds());
      const uint32_t n = sequence_++;
      push(n, 0, kFps, [&](uint8_t *to) { paint(to, format, n); });
    }
  }

  // the USB camera from when SteamVR shows the view until it no longer does
  void film() {
#ifdef _WIN32
    const uint32_t mine = change_;
    std::string name;
    {
      std::unique_lock l(lock_);
      wake_.wait(l, [&] { return !run_ || paused_ || !usb_.empty(); });
      name = usb_;
    }
    if (!run_ || paused_) return;
    Webcam cam;
    const double t0 = nowSeconds();
    if (!cam.open(name, cameraW_, cameraH_)) {
      cam.close();
      rest(3); // not plugged in, or another program has it: try again
      return;
    }
    double first = 0, late = 0;
    uint32_t n = 0;
    for (int r = 0; run_ && !paused_ && change_ == mine && (r = cam.next()) >= 0;) {
      if (!r) continue;
      const double age = cam.age();
      push(sequence_++, age, cam.fps, [&](uint8_t *to) {
        if (!cam.take(to, cameraW_ * cameraH_ * 3 / 2)) said("a picture of the wrong size", 0);
      });
      if (!n++) first = nowSeconds();
      late += cam.age();
    }
    if (n > 1)
      logf(
          "webcam: \"%s\", first picture after %.1f s, %.1f pictures a second, passed on %.0f ms after they were taken",
          cam.name.c_str(), first - t0, (n - 1) / (nowSeconds() - first), 1000 * late / n);
    else
      rest(1);
#endif
  }

  static uint64_t ticks(double age) {
#ifdef _WIN32
    LARGE_INTEGER t;
    LARGE_INTEGER f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return t.QuadPart - (int64_t)(age * f.QuadPart);
#else
    return 0;
#endif
  }

  // Eight colour bars, a red box at the top left and a white bar that moves 4 pixels a picture: shows at a glance
  // whether colours, direction and movement are right.
  void colour(uint32_t x, uint32_t y, uint32_t n, uint8_t *c) const {
    static const uint8_t bars[8][3] = {{200, 200, 200}, {200, 200, 0}, {0, 200, 200}, {0, 200, 0},
                                       {200, 0, 200},   {200, 0, 0},   {0, 0, 200},   {30, 30, 30}};
    const uint32_t at = n * 4 % cameraW_;
    if (x < 80 && y < 80)
      c[0] = 255, c[1] = c[2] = 0;
    else if (x >= at && x < at + 16)
      c[0] = c[1] = c[2] = 255;
    else
      memcpy(c, bars[x * 8 / cameraW_], 3);
  }

  static void yuv(const uint8_t *c, uint8_t *o) {
    o[0] = (uint8_t)((66 * c[0] + 129 * c[1] + 25 * c[2] + 4224) >> 8);
    o[1] = (uint8_t)((-38 * c[0] - 74 * c[1] + 112 * c[2] + 32896) >> 8);
    o[2] = (uint8_t)((112 * c[0] - 94 * c[1] - 18 * c[2] + 32896) >> 8);
  }

  void paint(uint8_t *to, int32_t f, uint32_t n) const {
    const uint32_t W = cameraW_, H = cameraH_;
    for (uint32_t y = 0; y < H; y++)
      for (uint32_t x = 0; x < W; x++) {
        uint8_t c[3], v[3];
        colour(x, y, n, c);
        const uint32_t i = y * W + x;
        if (f == vr::CameraFormat_RGB24)
          memcpy(to + 3 * i, c, 3);
        else if (f == vr::CameraFormat_RGBX32)
          memcpy(to + 4 * i, c, 3), to[4 * i + 3] = 255;
        else {
          yuv(c, v);
          if (f == vr::CameraFormat_YUYV16)
            to[2 * i] = v[0], to[2 * i + 1] = v[1 + (x & 1)];
          else {
            to[i] = v[0];
            if (!(x & 1) && !(y & 1)) memcpy(to + W * H + y / 2 * W + x, v + 1, 2);
          }
        }
      }
  }
};
} // namespace
