// The connection to the headset: a thread reads its packets, from the cable and from the app, and moves the devices.
#pragma once
#include "hmd.h"
#include "controller.h"
#include "hand_device.h"
#include "tracker.h"

namespace {
class Session {
public:
  Hmd hmd;
  Controller ctrl[2]{Controller(0), Controller(1)};
  HandDevice bare[2]{HandDevice(0), HandDevice(1)};
  std::atomic<bool> bareSeen[2]{};
  std::unique_ptr<Tracker> body[kPartCount];

  struct Object {
    uint32_t id = 0;
    std::unique_ptr<Tracker> t;
    double at = -9;
    std::atomic<int> battery{-1};
  } object[6];

  std::atomic<int> objects{0}; // Motion Trackers on objects, each with its own number for as long as SteamVR runs
  std::atomic<bool> bodySeen{false};
  std::atomic<bool> fitting{false}, fitDirty{false}; // "Fit my hands" of the PC window; a new fit is to be saved
  std::atomic<bool> oculusHold{false}, menu{false};  // the game counts hands as Oculus does; SteamVR's menu is open
  std::atomic<bool> recentreByA{false};              // this game needs the driver's help to recentre
  std::atomic<bool> game{false}, seen[2]{}, opticsDirty{false}, fringeDirty{false}, boundaryDirty{false},
      gotAxis{false}, gotIpd{false}, saveLatency{false};
  std::atomic<int> battery[2]{-1, -1};
  std::vector<std::pair<float, float>> boundary;
  std::mutex boundaryLock;

  bool start() {
    Settings s = cfg();
    if (s.udpPort)
      tx_.reset(new UdpTransport(s.udpPort));
    else
      tx_.reset(new HidTransport);
    if (s.ipd > 0) hmd.optics.ipd = (float)s.ipd;
    for (int i = 0; i < kPartCount; i++) body[i].reset(new Tracker(kParts[i]));
    wifi_.wantHands = s.hands && s.pads;
    wifi_.hands = [this](const n3w_hands &d, double now) { fromHands(d, now); };
    wifi_.objects = [this](const n3w_objects &d, double now) { fromObjects(d, now); };
    if (s.wifi && !wifi_.start(
                      s.address, [this](const n3w_data &d, bool any, double now) { fromApp(d, any, now); },
                      [](int found, const char *a) {
                        logf(found ? "headset app found at %s" : "headset app at %s stopped answering", a);
                      }))
      logf("no network for the headset app");
    run_ = true;
    reader_ = std::thread([this] {
      urgentThread();
      readLoop();
    });
    writer_ = std::thread([this] { writeLoop(); });
    return true;
  }

  void stop() {
    wifi_.stop();
    if (!run_) return;
    run_ = false;
    { std::lock_guard l(hl_); }
    cv_.notify_all();
    reader_.join();
    writer_.join();
    tx_->close();
  }

  void vibrate(int hand, const vr::VREvent_HapticVibration_t &e) {
    if (hands_) return; // the controllers lie somewhere
    Settings s = cfg();
    std::lock_guard l(hl_);
    haptic_[hand].ask(nowSeconds(), std::max(e.fDurationSeconds, 0.f),
                      hapticAmp(e.fAmplitude, s.hapticGain, hapticWeakest(s.minStrength, s.minHaptic, s.maxHaptic)),
                      s.minHaptic, s.hapticGap, s.maxHaptic);
    asked_[hand] = e;
    asks_++;
    cv_.notify_all();
  }

  ~Session() { stop(); }

  HandFit fit() {
    std::lock_guard l(fitLock_);
    return fit_;
  }

  void setFit(const HandFit &f) {
    std::lock_guard l(fitLock_);
    fit_ = f;
  }

private:
  std::unique_ptr<Transport> tx_;
  std::thread reader_, writer_;
  std::atomic<bool> run_{false};
  std::mutex wl_, hl_;
  std::condition_variable cv_;
  HapticHand haptic_[2];
  std::mutex fitLock_;
  HandFit fit_; // of the running game
  bool fitGrip_[2]{}, fitHeld_[2]{};
  Pose fitDrawn_[2];
  int asks_ = 0;
  HeadPredictor predictor_;
  CalmSpeed calm_;
  FineTurn fine_;
  ControllerPredictor ctrlPredictor_[2];
  FrozenSpeed frozen_[2];
  std::atomic<double> buzzUntil_[2]{-9, -9};
  LinkClock clock_;
  double xHead_ = -1, xCtrl_ = -1, headAt_ = 0, ctrlAt_[2] = {0, 0};
  double openedAt_ = 0;
  std::vector<std::pair<float, float>> pts_;
  std::vector<bool> have_;
  size_t left_ = 0;
  bool emptyKnown_ = false;

  bool send(const uint8_t *p, size_t n) {
    std::lock_guard l(wl_);
    return tx_->write(p, n);
  }

  // See n3l_buzz for why requests go out twice and pulses until they are confirmed.
  void request(uint8_t what) {
    uint8_t b[2] = {N3L_CMD_REQUEST, what};
    bool a = send(b, 2);
    Sleep(2);
    if (!send(b, 2) && !a) logf("request %d not delivered", what);
  }

  std::atomic<int> buzzMode_{0}, buzzAck_{0}, buzzTries_{0};

  void buzz(int hand, const HapticHand::Out &h) {
    if (!++buzzNo_) buzzNo_ = 1;
    if (h.strength > 0) buzzUntil_[hand] = nowSeconds() + h.seconds + 0.1;
    n3l_buzz z{buzzNo_, (uint8_t)hand, h.seconds, 160.f, h.strength};
    uint8_t b[20];
    n3l_pack_buzz(b, &z);
    buzzSent_++;
    // PICO's service plays it, or an older helper
    if (buzzMode_ < 2) {
      send(b, sizeof b);
      Sleep(2);
      send(b, sizeof b);
      return;
    }
    // 0.16 s at most. A confirmation takes about 5 ms, so there is usually one repeat too many, which is ignored
    for (int i = 0; i < 40 && run_; i++) {
      if (!send(b, sizeof b)) return;
      buzzTries_++;
      for (int k = 0; k < 4; k++) {
        Sleep(1);
        if (buzzAck_ == z.no) return;
      }
    }
  }

  vr::VREvent_HapticVibration_t asked_[2]{}; // what SteamVR asked for last, for the log
  uint8_t buzzNo_ = 0;
  std::atomic<int> buzzSent_{0};
  int buzzLogged_ = 0, buzzPlayed_ = -1, buzzTotal_ = 0;
  double buzzAt_ = 0;
  bool buzzKnown_ = false;

  void buzzReport(const n3l_xinfo &x, double now) { // how many pulses the controllers really got
    buzzMode_ = x.buzz;
    if (!buzzKnown_) {
      buzzKnown_ = true;
      logf(x.buzz ? "headset helper plays vibration" : "this headset helper is too old to play vibration");
    }
    if (buzzPlayed_ >= 0) buzzTotal_ += (uint16_t)(x.buzzed - (uint16_t)buzzPlayed_);
    buzzPlayed_ = x.buzzed;
    int n = buzzSent_;
    if (n != buzzLogged_ && now - buzzAt_ > 5) {
      buzzLogged_ = n;
      buzzAt_ = now;
      std::lock_guard l(hl_);
      logf("vibration pulses: %d sent, %d played, %d packets, %d requests", n, buzzTotal_, buzzTries_.load(), asks_);
      for (int h = 0; h < 2; h++)
        if (asked_[h].fAmplitude > 0) {
          logf("  last asked for, %s: %.1f ms, %.0f Hz, strength %.3f", h ? "right" : "left",
               asked_[h].fDurationSeconds * 1000, asked_[h].fFrequency, asked_[h].fAmplitude);
          asked_[h] = {};
        }
    }
  }

  void writeLoop() {
    while (run_) {
      HapticHand::Out h[2];
      bool set[2];
      {
        std::unique_lock l(hl_);
        for (double d; run_ && (d = std::min(haptic_[0].due(), haptic_[1].due()) - nowSeconds()) > 0;)
          if (d > 1)
            cv_.wait(l);
          else
            cv_.wait_for(l, std::chrono::duration<double>(d));
        if (!run_) return;
        for (int i = 0; i < 2; i++) set[i] = haptic_[i].next(nowSeconds(), h[i]);
      }
      for (int i = 0; i < 2; i++)
        if (set[i]) buzz(i, h[i]);
    }
  }

  // ---- the headset app: touch when there is no helper, and body tracking
  WifiLink wifi_;
  LinkClock appClock_;
  RoomMatch room_;
  std::atomic<int> appTouch_[2]{0, 0};
  std::atomic<double> appAt_{-9}, bodyAt_{-9};
  int appPackets_ = 0, appLost_ = 0, appCal_ = -1;
  uint16_t appSeq_ = 0;
  double appLog_ = 0, appGap_ = 0;

  struct HeadAt {
    double t = -9;
    Pose s;
  } heads_[64];

  int headNo_ = 0;
  std::mutex headLock_; // the last heads from the cable
  std::atomic<int> appKeys_{0};
  int helperKeys_ = 0; // the headset's own buttons

  uint8_t touchFromApp(int h, double now) const { return now - appAt_ < 0.3 ? (uint8_t)appTouch_[h].load() : 0; }

  // Wi-Fi pauses for 0.1 s now and then: stay there, SteamVR would let a moving foot fly on
  static void hold(Tracker &b) {
    b.held = true;
    Pose h = b.point.s;
    h.p = h.p + h.v * 0.05;
    h.v = h.w = {};
    b.submit(makePose(h, 0, 1, 10, 30));
  }

  uint16_t objectSeq_ = 0;
  double objectsAt_ = -9;

  void fromObjects(const n3w_objects &d, double now) { // Motion Trackers on objects, also from the network thread
    if (now - objectsAt_ < 0.5 && (int16_t)(d.seq - objectSeq_) <= 0) return; // overtaken on the way
    objectSeq_ = d.seq;
    objectsAt_ = now;
    if (!room_.ready) return;
    const double t = appClock_.add(2, d.t_us * 1e-6, now);
    for (const n3w_object &x : d.o) {
      if (!x.id || !x.seen) continue;
      int n = objects, k = 0;
      while (k < n && object[k].id != x.id) k++;
      if (k == n) {
        if (n == (int)std::size(object)) continue;
        object[k].id = x.id;
        object[k].t.reset(new Tracker(x.id));
        objects = n + 1;
        logf("object tracker %s arrives", object[k].t->name.c_str());
      }
      Object &o = object[k];
      Tracker &b = *o.t;
      o.at = now;
      o.battery = x.battery;
      Pose p;
      p.p = {x.pose.p[0], x.pose.p[1], x.pose.p[2]};
      p.q = normalized({x.pose.q[0], x.pose.q[1], x.pose.q[2], x.pose.q[3]});
      p = room_.apply(p);
      vr::DriverPose_t v = makePose(
          b.point.push(t, p.p, p.q /* PICO's axes are those of SteamVR's tracker model: face -z, lower edge +y */),
          t - now, 1, 10, 30);
      // the cameras do not see it: SteamVR shows it greyed at its last place
      if (x.seen == 2) v.result = vr::TrackingResult_Running_OutOfRange;
      b.submit(v);
      b.shown = true;
      b.held = false;
    }
  }

  void restObjects(double now) {
    for (int k = 0, n = objects; k < n; k++) {
      Object &o = object[k];
      Tracker &b = *o.t;
      if (!b.shown) continue;
      if (now - o.at > 0.5) {
        b.shown = false;
        b.submit(blankPose(false));
        logf("object tracker %s is gone", b.name.c_str());
      } else if (now - o.at > 0.045 && !b.held)
        hold(b);
    }
  }

  static Pose appPose(const n3w_pose &p) {
    Pose o;
    o.p = {p.p[0], p.p[1], p.p[2]};
    o.q = normalized({p.q[0], p.q[1], p.q[2], p.q[3]});
    return o;
  }

  // touch sensors, the headset's buttons, and what the log tells about the app
  void appState(const n3w_data &d, double now) {
    for (int h = 0; h < 2; h++) appTouch_[h] = d.flags & (h ? N3W_F_RIGHT : N3W_F_LEFT) ? d.keys[h].touch & 31 : 0;
    appKeys_ = (d.flags & N3W_F_SYSTEM ? 1 : 0) | (d.flags & N3W_F_SELECT ? 2 : 0);
    if (appAt_ < 0) logf("touch sensors come from the headset app");
    if (now - appAt_ < 1)
      appGap_ = std::max(appGap_, now - appAt_), appLost_ += std::clamp((int)(uint16_t)(d.seq - appSeq_) - 1, 0, 200);
    appSeq_ = d.seq;
    appPackets_++;
    appAt_ = now;
    int cal = d.trackers * 2 + !!(d.flags & N3W_F_CALIBRATED) + (d.h.zero << 8);
    if (cal != appCal_) {
      appCal_ = cal;
      logf("motion trackers: %d connected%s (PICO's state: calibration %d, reason %d, body %d, reason %d)", d.trackers,
           !d.trackers ? ""
           : cal & 1   ? ", calibrated"
                       : ", not calibrated",
           d.h.zero & 15, d.h.zero >> 4 & 15, d.h.zero >> 8 & 15, d.h.zero >> 12);
    }
  }

  // The app and the cable measure in rooms of their own: the head is in both, so they can be laid over each other.
  void matchRooms(const n3w_data &d, double t, double now) {
    HeadAt best;
    {
      std::lock_guard l(headLock_);
      for (auto &x : heads_)
        if (std::fabs(x.t - t) < std::fabs(best.t - t)) best = x;
    }
    if (std::fabs(best.t - t) < 0.03 && (!room_.ready || (len(best.s.v) < 0.25 && len(best.s.w) < 0.5)) &&
        room_.add(appPose(d.head), best.s, now))
      logf("app and cable rooms matched: shift %.3f %.3f %.3f m, turn %.1f degrees", room_.shift.x, room_.shift.y,
           room_.shift.z, room_.yaw * 57.29578);
  }

  void bodyParts(const n3w_data &d, double t, double now) {
    if (!bodySeen.exchange(true)) logf("body tracking arrives");
    bodyAt_ = now;
    Settings s = cfg();
    for (int i = 0; i < kPartCount; i++) {
      Tracker &b = *body[i];
      if (!s.part[i]) {
        if (b.shown) b.shown = false, b.submit(blankPose(false));
        continue;
      }
      Pose q = room_.apply(appPose(d.joint[kParts[i].joint]));
      b.submit(makePose(b.point.push(t, q.p, q.q), t - now, 1, 10, 30));
      b.shown = true;
      b.held = false;
    }
  }

  void appReport(double now) {
    if (appLog_)
      logf("headset app: %d packets in a minute, %d lost, longest wait %.0f ms", appPackets_, appLost_, appGap_ * 1000);
    appLog_ = now;
    appPackets_ = appLost_ = 0;
    appGap_ = 0;
  }

  // news: a packet has just come. Without one the body stands still for a moment and then goes
  void restBody(bool news, double now) {
    if (!news && bodyAt_ > 0 && now - bodyAt_ > 0.045)
      for (auto &b : body)
        if (b->shown && !b->held) hold(*b);
    if (bodyAt_ > 0 && now - bodyAt_ > 0.5) {
      bodyAt_ = -9;
      logf("no body tracking for half a second");
      for (auto &b : body)
        if (b->shown) b->shown = false, b->submit(blankPose(false));
    }
  }

  void fromApp(const n3w_data &d, bool any, double now) { // from the network thread
    restObjects(now);
    if (any) {
      double t = appClock_.add(0, d.t_us * 1e-6, now);
      appState(d, now);
      if (d.flags & N3W_F_HEAD) matchRooms(d, t, now);
      if ((d.flags & N3W_F_BODY) && room_.ready) bodyParts(d, t, now);
      if (now - appLog_ > 60) appReport(now);
    }
    restBody(any, now);
  }

  // ---- bare hands, from the app. Read in the network thread, handed to SteamVR by the link thread like the
  // controllers.
  HandReader hand_[2]{HandReader(0), HandReader(1)};

  struct HandNow {
    bool fresh = false;
    double at = -9, t = 0;
    HandReader::Out o;
  } handNow_[2];

  std::mutex handLock_;
  std::atomic<double> handsAt_{-9};
  bool handOn_[2]{}, handPads_ = false;
  std::atomic<bool> hands_{false};
  uint16_t handSeq_ = 0;

  void fromHands(const n3w_hands &d, double now) {
    if (now - handsAt_ < 0.5 && (int16_t)(d.seq - handSeq_) <= 0) return;
    handSeq_ = d.seq;
    if (!room_.ready || !cfg().hands || !cfg().pads) return;
    double t = appClock_.add(1, d.t_us * 1e-6, now) + d.ahead_us * 1e-6;
    const Settings s = cfg();
    std::lock_guard l(handLock_);
    handsAt_ = now;
    for (int h = 0; h < 2; h++)
      for (int f = 0; f < 2; f++) hand_[h].act[f] = s.palm[h][f];
    for (int h = 0; h < 2; h++) {
      const n3w_hand &k = d.hand[h];
      if (!k.seen) {
        if (now - handNow_[h].at > 0.25) hand_[h].forget();
        continue;
      }
      V3 j[26];
      Q w[26];
      for (int i = 0; i < 26; i++) {
        Pose p;
        p.p = {k.wrist[0] + k.joint[i][0] * 1e-4, k.wrist[1] + k.joint[i][1] * 1e-4, k.wrist[2] + k.joint[i][2] * 1e-4};
        p.q = normalized({k.turn[i][3] / 32767., k.turn[i][0] / 32767., k.turn[i][1] / 32767., k.turn[i][2] / 32767.});
        p = room_.apply(p);
        j[i] = p.p;
        w[i] = p.q;
      }
      Pose a;
      const bool aim = k.aim_turn[0] || k.aim_turn[1] || k.aim_turn[2] || k.aim_turn[3];
      if (aim) {
        a.p = {k.wrist[0] + k.aim[0] * 1e-4, k.wrist[1] + k.aim[1] * 1e-4, k.wrist[2] + k.aim[2] * 1e-4};
        a.q = normalized(
            {k.aim_turn[3] / 32767., k.aim_turn[0] / 32767., k.aim_turn[1] / 32767., k.aim_turn[2] / 32767.});
        a = room_.apply(a);
      }
      Pose e;
      e.p = {d.head.p[0], d.head.p[1], d.head.p[2]};
      HandNow n;
      if (hand_[h].read(j, w, room_.apply(e).p, t, n.o, aim ? &a : nullptr)) {
        n.fresh = true;
        n.at = now;
        n.t = t;
        handNow_[h] = n;
      }
    }
  }

  // PICO tracks hands, so the controllers lie somewhere
  bool handsLive(double now) const { return now - handsAt_ < 0.4; }

  int handKeys_[2]{}; // bits for hmd.buttons()

  void letGo(int h, bool live) {
    handOn_[h] = false;
    handKeys_[h] = 0;
    if (handPads_)
      ctrl[h].submit(blankPose(false)), ctrl[h].keys({}, 0, nowSeconds());
    else
      bare[h].submit(blankPose(live)), bare[h].show(nullptr);
  }

  void hands(double now) { // from idle(), at least 50 times a second
    const Settings s = cfg();
    wifi_.wantHands = s.hands && s.pads;
    const bool live = handsLive(now) && s.hands && s.pads;
    if (live && s.handPads != handPads_)
      for (int h = 0; h < 2; h++) letGo(h, false); // the other way chosen while hands are up
    handPads_ = s.handPads;
    // idle() tells SteamVR they are gone
    if (live != hands_) {
      hands_ = live;
      logf(live ? handPads_ ? "bare hands take over from the controllers" : "bare hands, the controllers rest"
                : "no hand tracking any more, back to the controllers");
      if (live)
        for (int h = 0; h < 2; h++)
          if (ctrlAt_[h]) ctrlAt_[h] = 1e-9;
    }
    for (int h = 0; h < 2; h++) {
      HandNow n;
      {
        std::lock_guard l(handLock_);
        n = handNow_[h];
        handNow_[h].fresh = false;
      }
      if (live && n.fresh) {
        handOn_[h] = true;
        handKeys_[h] =
            n.o.act > HandReader::Menu ? 1 << n.o.act
            : n.o.act && handPads_
                ? 1 << 5
                : 0; /* not as a button of the controllers: in PICO's layout only the left one opens the menu */
        Q rot;
        V3 off{};
        if (oculusHold && !menu) holdLikeOculus(rot, off, h ? -1 : 1); // hands pass for Touch controllers too
        if (game && !menu) fit().forHand(h).apply(rot, off);
        const vr::DriverPose_t p = makePose(attach(n.o.pose, rot, off), n.t - now, 1, 10, 30);
        if (handPads_) {
          ctrlAt_[h] = 0;
          ctrl[h].submit(p);
          ctrl[h].keys(n.o.keys, 0, now, n.o.curl);
          seen[h] = true;
        } else {
          bareSeen[h] = true;
          bare[h].submit(p);
          bare[h].show(&n.o);
        }
      } else if (handOn_[h] && (!live || now - n.at > 0.4))
        letGo(h, live); // out of sight: nothing may stay pressed
      else if (!live && !handPads_ && bare[h].last.deviceIsConnected)
        letGo(h, false);
    }
  }

  bool helperFresh(double now) const { return xHead_ > 0 && now - xHead_ < 0.5; }

  void readLoop() {
    const double born = nowSeconds();
    bool open = false, told = false;
    int stage = 0, asked = 0;
    double at = 0, lastData = 0;
    bool haveHead = false;
    uint8_t p[N3L_PAYLOAD];
    while (run_) {
      if (!open) {
        {
          std::lock_guard l(wl_);
          open = tx_->open();
        }
        if (!open && !told)
          if (auto *h = dynamic_cast<HidTransport *>(tx_.get()); h && h->denied)
            told = true,
            logf(
                "the headset is there but may not be opened: the rule for /dev/hidraw is missing, run the installer again");
        if (!open) {
          idle(nowSeconds());
          Sleep(250);
          continue;
        }
        logf("headset link opened");
        openedAt_ = nowSeconds();
        stage = asked = 0;
        buzzKnown_ = false;
        buzzPlayed_ = -1;
        emptyKnown_ = false;
        pts_.clear();
        have_.clear();
        left_ = 0;
        haveHead = false;
        at = lastData = nowSeconds();
        request(0); // ask for lens calibration and boundary, as PICO's driver does
      }
      int r = tx_->read(p, 20);
      double now = nowSeconds();
      if (r < 0) {
        logf("headset link lost");
        hmd.worn(true);
        std::lock_guard l(wl_);
        tx_->close();
        open = false;
        continue;
      }
      if (r > 0) {
        int type = p[1] >> 5;
        if (packet(p, type, now)) haveHead = true, lastData = now;
        if (type == N3L_T_BOUNDARY && stage == 0 && left_ == 0 && !have_.empty()) at = -1e9;
      }
      // start PICO's own stream: right after the boundary, or after 2 s without one. Not while the helper delivers:
      // both together fill the USB link and controller poses arrive up to 0.2 s late
      if (stage == 0 && now - at > 2.0 && !helperFresh(now)) {
        request(1);
        stage = 1;
        at = lastData = now;
      }
      // The helper may have caught the request for the boundary, or PICO's service was not ready: ask again a few
      // times.
      if (stage == 0 && helperFresh(now) && !have_.empty() && left_ == 0) asked = 99;
      if (stage == 0 && helperFresh(now) && asked < 35 && now - at > (asked < 5 ? 2.0 : 10.0)) {
        asked++;
        at = now;
        request(0);
      }
      if (stage == 1 && now - lastData > 3.0) {
        if (haveHead) logf("no tracking data, asking again");
        haveHead = false;
        request(0);
        stage = 0;
        at = now;
        pts_.clear();
        have_.clear();
        left_ = 0;
      }
      idle(now);
    }
    logf("link thread used %.2f s of CPU in %.0f s", threadCpuSeconds(), nowSeconds() - born);
  }

  // tuneWithControllers = 1: hold both grips and push the right stick up or down to change the panel latency by 1 ms.
  // A pulse on the right hand means raised, on the left lowered. Letting go of the grips saves it.
  bool tuning_ = false, pushed_ = false, changed_ = false;
  // While the "adjust hidden area" window is open the same grip and stick change the hidden area instead, smoothly.
  double maskAt_ = 0, gripAt_[2]{-9, -9}; // gripAt_: when each grip was last held, for a headset without root

  void tune(bool both, const Keys &right) {
    double now = nowSeconds();
    if (now - g_maskTool < 1) {
      double dt = std::min(now - maskAt_, 0.05), m = cfg().mask;
      maskAt_ = now;
      tuning_ = changed_ = pushed_ = false;
      if (both && std::fabs(right.y) > 0.25) setMask((m > 0 ? m : kMaskOff) + right.y * 0.12 * dt);
      return;
    }
    both = both && cfg().tune;
    if (!both) {
      if (tuning_ && changed_) saveLatency = true;
      tuning_ = changed_ = pushed_ = false;
      return;
    }
    tuning_ = true;
    double y = right.y;
    if (std::fabs(y) < 0.3) pushed_ = false;
    if (std::fabs(y) < 0.7 || pushed_) return;
    pushed_ = changed_ = true;
    double v;
    {
      std::lock_guard l(g_cfgLock);
      g_cfg.vsyncToPhotons = std::clamp(g_cfg.vsyncToPhotons + (y > 0 ? 0.001 : -0.001), 0.001, 0.08);
      v = g_cfg.vsyncToPhotons;
    }
    {
      std::lock_guard l(hl_);
      haptic_[y > 0 ? 1 : 0].ask(nowSeconds(), 0.12, 1.f, 0.12, 0.03);
    }
    cv_.notify_all();
    logf("panel latency %.0f ms", v * 1000);
  }

  void idle(double now) { // tell SteamVR when tracking data stops
    hands(now);
    if (headAt_ && now - headAt_ > 0.3) {
      headAt_ = 0;
      hmd.submit(blankPose(true));
    }
    for (int h = 0; h < 2; h++)
      if (ctrlAt_[h] && now - ctrlAt_[h] > 0.5) {
        ctrlAt_[h] = 0;
        ctrl[h].submit(blankPose(false));
        ctrl[h].keys({}, 0, now);
      }
    hmd.buttons((helperFresh(now) ? helperKeys_ : 0) | (now - appAt_ < 0.3 ? appKeys_.load() : 0) | handKeys_[0] |
                handKeys_[1] | (now - recentreAt_ < 0.3 ? recentreKey_ : 0));
  }

  void head(Pose q, double t, double now) {
    Settings s = cfg();
    q.v = velocityAtHead(q, s.sensor);
    {
      std::lock_guard l(headLock_);
      heads_[headNo_++ & 63] = {t, q};
    }
    predictor_.push(t, q.w, q.v);
    double ahead = 0;
    if (s.predictor && s.headPrediction > 0 && len(q.v) < 10 &&
        len(q.w) < 35) { // up to about the middle between what the compositor (20 ms) and a game (30 ms) ask for
      ahead = HeadPredictor::reach(s.predictAhead > 0 ? s.predictAhead : s.vsyncToPhotons + 0.015);
      q = s.gentle ? predictor_.gentle(q, ahead) : predictor_.ahead(q, ahead);
      if (s.calmRecordings) calm_.push(t, q);
    }
    vr::DriverPose_t p = makePose(q, t - s.poseLatency - now, s.headPrediction, 10, 35);
    p.poseTimeOffset += ahead;
    hmd.submit(p);
    headAt_ = now;
  }

  bool fits() const { return fitting && game && !menu; }

  // While fitting, holding grip stops the drawn hand where it is. The real one is moved into it, and letting go makes
  // that the game's correction. True: the hand is held, `p` is where.
  bool fitHand(int h, const Pose &q, const Q &rot, const V3 &off, Pose &p) {
    const bool hold = fits() && fitGrip_[h];
    if (!hold && !fitHeld_[h]) return false;
    if (hold != fitHeld_[h]) {
      if (hold) {
        fitDrawn_[h] = p;
        fitDrawn_[h].v = fitDrawn_[h].w = {};
      } else if (fits()) {
        setFit(HandFit::between(attach(q, rot, off), fitDrawn_[h]).forHand(h));
        fitDirty = true;
      }
      fitHeld_[h] = hold;
      vr::VREvent_HapticVibration_t e{};
      e.fDurationSeconds = 0.03f;
      e.fAmplitude = 1;
      vibrate(h, e);
    }
    p = hold ? fitDrawn_[h] : attach(q, rot, off);
    return hold;
  }

  RecentreButton recentre_;
  bool menuButton_[2]{};
  int recentreKey_ = 0; // for hmd.buttons()
  double recentreAt_ = -9;

  Keys fitKeys(int h, Keys k) { // the game gets none of the buttons meanwhile, only PICO's button goes through
    fitGrip_[h] = k.grip > 0.8f || ((k.buttons & N3L_BTN_GRIP) && k.grip <= 0);
    menuButton_[h] = k.buttons & N3L_BTN_APP;
    if (h) {
      recentreAt_ = nowSeconds();
      const bool a = (k.buttons & N3L_BTN_AX) && !menu && !fits();
      recentreKey_ = recentre_.step(recentreByA, a, menuButton_[0] || menuButton_[1], recentreAt_) ? 4 : 0;
    }
    if (!fits()) return k;
    Keys r;
    r.buttons = k.buttons & N3L_BTN_HOME;
    return r;
  }

  void controller(int h, Pose q, double t, double now) {
    Settings s = cfg();
    if (!s.pads) {
      if (ctrlAt_[h]) ctrlAt_[h] = 1e-9;
      return;
    }
    if (hands_) return; // switched off: idle() tells SteamVR they are gone
    double m = h ? -1 : 1;
    if (s.buzzFix) frozen_[h].fix(h, t, now < buzzUntil_[h], q);
    ctrlPredictor_[h].push(t, q.p, q.v, q.w);
    ctrlPredictor_[h].calm(q, t, s.ctrlCalm, s.ctrlSense);
    q.w = worldToBody(q.q, q.w);
    // looking further ahead shows more of the tracking's noise, which the eye sees in slow movement
    double ahead = 0, extra = s.ctrlExtra * ctrlPredictor_[h].quick();
    if (s.ctrlPredictor && s.ctrlPrediction > 0 && len(q.v) < 25 && len(q.w) < 60) {
      ahead = ControllerPredictor::reach((s.predictAhead > 0 ? s.predictAhead : s.vsyncToPhotons + 0.015) + extra);
      q = ctrlPredictor_[h].ahead(q, ahead);
    }
    constexpr double d = 3.14159265358979 / 360;
    V3 r = s.ctrlRot[s.gameGrip && game], o = s.ctrlOff[s.gameGrip && game], e{r.x * d, r.y * m * d, r.z * m * d};
    Q rot = Q{std::cos(e.z), 0, 0, std::sin(e.z)} * Q{std::cos(e.y), 0, std::sin(e.y), 0} *
            Q{std::cos(e.x), std::sin(e.x), 0, 0};
    V3 off{o.x * m, o.y, o.z};
    if (!(s.gameGrip && game)) holdLikeTouch(rot, off, m); // PICO's own placement is for its own zero point
    if (oculusHold && !menu) holdLikeOculus(rot, off, m);
    const Q rot0 = rot;
    const V3 off0 = off;
    if (game && !menu) fit().forHand(h).apply(rot, off);
    Pose at = attach(q, rot, off);
    if (!fitHand(h, q, rot0, off0, at) && game && !menu) { // a fit just made counts from here on
      rot = rot0, off = off0;
      fit().forHand(h).apply(rot, off);
      at = attach(q, rot, off);
    }
    vr::DriverPose_t p = makePose(at, t - s.poseLatency - now, s.ctrlPrediction, 25, 60);
    // PICO's headset service sends the pose of 20 ms later and its driver calls that the present one
    p.poseTimeOffset += ahead - extra;
    ctrl[h].submit(p);
    ctrlAt_[h] = now;
    seen[h] = true;
  }

  // Every lens update stops the picture for half a second, so once running only a real change counts
  // (over 0.4 mm), and only when the slider has rested for a second.
  float ipdSeen_ = 0;
  double ipdAt_ = 0;

  void setIpd(float ipd, bool fromHelper = false) {
    if (cfg().ipd > 0) {
      gotIpd = true;
      return;
    }
    if (!(ipd > 0.05f && ipd < 0.08f)) return;
    std::lock_guard l(hmd.lock);
    double now = nowSeconds();
    if (!gotIpd) {
      if (!fromHelper && nowSeconds() - openedAt_ < 1.5) return;
      logf("lens spacing %.2f mm (%s)", ipd * 1000, fromHelper ? "helper" : "PICO packet");
      hmd.optics.ipd = ipd;
      hmd.selectAxis();
      opticsDirty = true;
      gotIpd = true;
      return;
    }
    if (std::fabs(ipd - ipdSeen_) > 0.0003f) ipdSeen_ = ipd, ipdAt_ = now;
    if (std::fabs(ipd - hmd.optics.ipd) < 0.0004f || now - ipdAt_ < 1) return;
    logf("lens spacing changed from %.2f to %.2f mm", hmd.optics.ipd * 1000, ipd * 1000);
    hmd.optics.ipd = ipd;
    hmd.selectAxis();
    opticsDirty = true;
  }

  // PICO's own packet of the head or of one controller
  void stock(const uint8_t *p, int type, double now) {
    Stock s = decodeStock(p);
    double t = clock_.add(type, s.t, now);
    if (type == N3L_T_HEAD) {
      setIpd((p[62] + 578) / 10000.f);
      s.pose.w = fine_.push(s.t, s.pose.q, s.pose.w);
      head(s.pose, t, now);
      return;
    }
    if (s.state != 2) return;
    int h = type - 1;
    controller(h, s.pose, t, now);
    s.keys.touch |= touchFromApp(h, now);
    gripAt_[h] = s.keys.grip > 200 ? now : -9;
    if (h)
      tune(!fits() && now - gripAt_[0] < 0.25 && now - gripAt_[1] < 0.25,
           decodeKeys(s.keys, (float)cfg().stickDeadzone)); // one packet per hand here, so the left grip is remembered
    if (cfg().pads && !hands_) ctrl[h].keys(fitKeys(h, decodeKeys(s.keys, (float)cfg().stickDeadzone)), t - now, now);
    if (s.battery) battery[h] = s.battery <= 5 ? s.battery * 20 : std::min<int>(s.battery, 100);
  }

  // where the lenses' centres lie, measured in the factory
  void lensAxis(const uint8_t *p) {
    float g[12];
    memcpy(g, p + 4, 48);
    bool rest = false;
    for (int i = 4; i < 12; i++)
      if (std::fabs(g[i]) > 1e-6f) rest = true;
    for (int i = 0; i < 12; i++)
      if (!(std::fabs(g[i]) < 5)) return; // millimetres; anything larger is not a calibration
    if (!rest) memcpy(g + 4, g, 16), memcpy(g + 8, g, 16);
    std::lock_guard l(hmd.lock);
    if (!hmd.haveGroups || memcmp(g, hmd.groups, 48)) {
      float was[4];
      memcpy(was, hmd.optics.axis, 16);
      memcpy(hmd.groups, g, 48);
      hmd.haveGroups = true;
      hmd.selectAxis();
      // The helper has usually sent nearly the same values already. A lens update stops the picture for half a
      // second, so not for less than 0.1 mm.
      bool moved = false;
      for (int i = 0; i < 4; i++)
        if (std::fabs(was[i] - hmd.optics.axis[i]) > 0.1f) moved = true;
      if (moved) opticsDirty = true;
      logf("lens calibration from the headset: left %.3f %.3f right %.3f %.3f mm", hmd.optics.axis[0],
           hmd.optics.axis[1], hmd.optics.axis[2], hmd.optics.axis[3]);
    }
    gotAxis = true;
  }

  // PICO's boundary, seven points per packet
  void boundaryPart(const uint8_t *p) {
    size_t n = p[2] << 8 | p[3], at = p[4] << 8 | p[5];
    if (n == 0 && !emptyKnown_) emptyKnown_ = true, logf("PICO's service has no boundary to send");
    if (n == 0 || n > 4096) return;
    if (have_.size() != n || (left_ == 0 && at == 0)) {
      have_.assign(n, false);
      pts_.assign(n, {});
      left_ = n;
    }
    for (size_t i = 0; i < 7 && at + i < n; i++)
      if (!have_[at + i]) {
        memcpy(&pts_[at + i].first, p + 6 + 8 * i, 4);
        memcpy(&pts_[at + i].second, p + 10 + 8 * i, 4);
        have_[at + i] = true;
        left_--;
      }
    if (!left_) {
      std::lock_guard l(boundaryLock);
      if (boundary != pts_) {
        boundary = pts_;
        boundaryDirty = true;
      }
    }
  }

  bool packet(const uint8_t *p, int type, double now) { // true if it carried tracking data
    bool helper = xHead_ > 0 && now - xHead_ < 0.25;
    if (type >= N3L_T_X_HEAD && p[0] != N3L_MAGIC) return false;
    switch (type) {
    case N3L_T_X_HEAD: {
      n3l_xhead x;
      n3l_unpack_xhead(p, &x);
      double t = clock_.add(type, x.t_us * 1e-6, now);
      if (xHead_ < 0) logf("headset helper active: touch sensors and timestamped poses available");
      xHead_ = now;
      if (x.flags & N3L_F_HEAD_VALID) head(fromWire(x.head), t, now);
      helperKeys_ = (x.flags & N3L_F_SYSTEM ? 1 : 0) | (x.flags & N3L_F_SELECT ? 2 : 0);
      buzzAck_ = x.buzz_no;
      double dz = cfg().stickDeadzone;
      tune(!fits() && x.keys[0].grip > 200 && x.keys[1].grip > 200, decodeKeys(x.keys[1], (float)dz));
      for (int h = 0; h < 2; h++)
        if (x.flags & (h ? N3L_F_RIGHT : N3L_F_LEFT)) {
          if (cfg().pads && !hands_) ctrl[h].keys(fitKeys(h, decodeKeys(x.keys[h], (float)dz)), t - now, now);
          if (x.battery[h]) battery[h] = x.battery[h] * 20;
        }
      return true;
    }
    case N3L_T_X_CTRL: {
      n3l_xctrl x;
      n3l_unpack_xctrl(p, &x);
      double t = clock_.add(type, x.t_us * 1e-6, now);
      xCtrl_ = now;
      for (int h = 0; h < 2; h++)
        if (x.flags & (h ? N3L_F_RIGHT : N3L_F_LEFT)) controller(h, fromWire(x.c[h]), t, now);
      return true;
    }
    case N3L_T_X_INFO: {
      n3l_xinfo x;
      n3l_unpack_xinfo(p, &x);
      {
        std::lock_guard l(hmd.lock);
        if (!hmd.haveGroups && memcmp(hmd.optics.axis, x.axis_mm, 16)) {
          memcpy(hmd.optics.axis, x.axis_mm, 16);
          opticsDirty = true;
        }
      }
      setIpd(x.ipd_m, true);
      buzzReport(x, now);
      hmd.worn(x.worn != 1);
      return false;
    }
    case N3L_T_HEAD:
    case N3L_T_LEFT:
    case N3L_T_RIGHT:
      if (!helper) stock(p, type, now);
      return true;
    case N3L_T_AXIS: lensAxis(p); return false;
    case N3L_T_BOUNDARY: boundaryPart(p); return false;
    }
    return false;
  }
};
} // namespace
