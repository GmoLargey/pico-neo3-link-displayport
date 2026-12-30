// What SteamVR loads: starts and stops everything, keeps n3ldp.ini, SteamVR's settings page and the devices in step.
#pragma once
#include "session.h"
#include "plugin.h"

namespace {
class Provider : public vr::IServerTrackedDeviceProvider {
  std::unique_ptr<Session> s_;
  std::filesystem::path ini_;
  std::filesystem::file_time_type iniTime_{};
  bool iniRead_ = false;
  double nextCheck_ = 0;
  bool added_[2]{}, addedBare_[2]{}, addedObject_[6]{}, addedBody_[kPartCount]{};
  int battery_[2]{-1, -1};
  double mask_ = 0, maskAt_ = 0;
  int objectBattery_[6]{-1, -1, -1, -1, -1, -1};

  bool loadIni() { // true if it changed
    std::error_code e;
    auto at = std::filesystem::last_write_time(ini_, e);
    if (iniRead_ && at == iniTime_) return false;
    iniRead_ = true;
    iniTime_ = at;
    std::ifstream f(ini_, std::ios::binary);
    std::stringstream t;
    t << f.rdbuf();
    raw_.parse(t.str());
    std::lock_guard l(g_cfgLock);
    g_cfg = Settings::from(raw_);
    g_floor = std::clamp(raw_.num("floorHeightCm", 0), -50.0, 50.0) / 100;
    return true;
  }

  std::string game_; // the running game's program, "" for none

  void applyFit(bool started = false) { // the running game's correction of the hands, and whether it is being made
    HandFit f;
    const bool any =
        !game_.empty() && (handFitFor(raw_.str("handFit", ""), game_, f) || handFitFor(kHandFits, game_, f));
    if (f.text() != s_->fit().text()) s_->setFit(f);
    if (started && any) logf("this game has a correction for the hands: %s", f.text().c_str());
    const bool on = raw_.num("fitHands", 0) != 0;
    if (s_->fitting.exchange(on) != on) logf(on ? "fitting the hands: hold grip, move, let go" : "hands fitted");
  }

  bool deskAsked_ = false; // once per start of SteamVR
#ifdef _WIN32
  HANDLE deskTool_ = nullptr;
#endif
  // n3ldp_hidden.exe asks for it as any program may (ShowDashboard) and ends. SteamVR's hidden setting for this loses
  // to Steam's own page when that loads later
  void showDesktop() {
    if (deskAsked_) return;
    deskAsked_ = true;
    if (!cfg().desktop) return;
#ifdef _WIN32
    if ((deskTool_ = runTool(L"--desktop"))) logf("SteamVR's menu opens with the desktop");
#endif
  }
#ifdef _WIN32
  HANDLE runTool(const wchar_t *what) {
    std::wstring exe = (home() / "bin" / "win64" / "n3ldp_hidden.exe").wstring(), line = L"\"" + exe + L"\" " + what;
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
      logf("n3ldp_hidden.exe did not start (%lu)", GetLastError());
      return nullptr;
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
  }
#endif
  Config raw_;
  double page_[kPageRows], moving_[kPageRows], startScale_ = 0, nextPage_ = 0;
  bool pageThere_ = false;
  std::string size_;
  vr::IVRPaths *paths_ = nullptr;
  int pathTries_ = 0; // what SteamVR's settings page shows

  bool put(const std::string &path, const void *v, uint32_t n, uint32_t tag) {
    vr::PathWrite_t w{};
    w.pvBuffer = (void *)v;
    w.unBufferSize = n;
    w.unTag = tag;
    w.pszPath = path.c_str();
    w.bPostEvents = true;
    return paths_->StringToHandle(&w.ulPath, path.c_str()) == 0 &&
           paths_->WritePathBatch(vr::IVRPaths::Root, &w, 1) == 0 && w.eError == 0;
  }

  // limits and snap points of the sliders, and the text about Auto. Not in Init: SteamVR refuses them that early
  void pagePaths() {
    if (pathTries_ < 0 || pathTries_ > 40) return;
    if (!paths_) paths_ = (vr::IVRPaths *)g_ctx->GetGenericInterface(vr::IVRPaths::Version);
    bool ok = paths_ != nullptr;
    if (ok)
      for (auto &r : kPage)
        if (!r.sw) {
          const std::string p = std::string("/driver_n3ldp/") + r.key;
          const int32_t lo = r.lo, hi = r.hi;
          const float snap = (float)pageShown(r, usual(r));
          ok &= put(p + "/min", &lo, 4, 2) && put(p + "/max", &hi, 4, 2) && put(p + "/snap", &snap, 4, 1);
        }
    static const char tip[] = "Under General, set Custom and 100 %, not Auto";
    ok = ok && put("/driver_n3ldp/resolutionTip", tip, sizeof tip, 5);
    if (ok) {
      pathTries_ = -1;
      size_.clear();
    } else if (++pathTries_ == 40)
      logf("SteamVR did not take the limits of the sliders on the settings page");
  }

  void showSize(double scale) { // the resolution the slider stands for, also while it is being moved
    if (pathTries_ >= 0) return;
    scale = std::clamp(scale, 0.5, 4.0);
    char b[96];
    snprintf(b, sizeof b, "%u \xC3\x97 %u%s", eyePixels(1832, scale), eyePixels(1920, scale),
             pageSame(scale, startScale_) ? "" : " after restart");
    if (size_ != b) {
      size_ = b;
      put("/driver_n3ldp/resolution", b, (uint32_t)size_.size() + 1, 5);
    }
  }

  static bool timing(const PageRow &r) { return !strcmp(r.ini, "vsyncToPhotonsMs"); }

  double usual(const PageRow &r) {
    return timing(r) ? timingFor(g_hz ? (double)g_hz : raw_.num("displayFrequency", 90)) : r.def;
  }

  double value(const PageRow &r) {
    const double d = usual(r), v = raw_.num(r.ini, d);
    return timing(r) && v <= 0 ? d : v;
  }

  bool pageRead(const PageRow &r, double &v) {
    int32_t e = 0;
    if (r.sw)
      v = g_settings->GetBool("driver_n3ldp", r.key, &e);
    else
      v = g_settings->GetFloat("driver_n3ldp", r.key, &e);
    if (e && !r.sw) {
      e = 0;
      v = g_settings->GetInt32("driver_n3ldp", r.key, &e);
    }
    return !e;
  }

  void pageWrite(const PageRow &r, double v) {
    int32_t e = 0;
    if (r.sw)
      g_settings->SetBool("driver_n3ldp", r.key, v != 0, &e);
    else
      g_settings->SetFloat("driver_n3ldp", r.key, (float)v, &e);
  }

  // a choice made on the page goes into n3ldp.ini once the slider rests, everything else goes from there to the page
  void syncPage() {
    if (!g_settings || raw_.kv.empty() || g_maskChanged)
      return; // the size of the hidden area is just being changed in VR
    bool changed = false;
    for (int i = 0; i < kPageRows; i++) {
      const PageRow &r = kPage[i];
      double ini = pageShown(r, value(r)), now = 0;
      const bool ok = pageRead(r, now), scale = !strcmp(r.ini, "renderScale");
      if (pageThere_ && ok && !pageSame(now, page_[i])) {
        if (scale) showSize(pageIni(r, now));
        // still being moved
        if (!pageSame(now, moving_[i])) {
          moving_[i] = now;
          continue;
        }
        if (const bool fits = timing(r) && (pageSame(now, kTimingReset) || pageSame(now, usual(r)));
            !pageSame(now, ini)) {
          save(r.ini, fits ? 0 : pageIni(r, now), "%.6g");
          changed = true;
          ini = pageShown(r, value(r));
        }
      }
      if (!ok || !pageSame(ini, now)) pageWrite(r, ini);
      page_[i] = moving_[i] = ini;
      if (scale) showSize(ini);
    }
    pageThere_ = true;
    if (changed) {
      iniRead_ = false;
      loadIni();
    }
  }

  void applyFringes() { // red and blue of the lens correction, also while a slider on SteamVR's page is still moving
    float want[2] = {0, 0};
    for (const PageRow &r : kPage)
      if (const int c = !strcmp(r.ini, "fringeRed") ? 0 : !strcmp(r.ini, "fringeBlue") ? 1 : -1; c >= 0) {
        double v = raw_.num(r.ini, r.def), p;
        if (g_settings && pageThere_ && pageRead(r, p) && !pageSame(p, page_[&r - kPage])) v = pageIni(r, p);
        want[c] = (float)std::clamp(v, (double)r.lo, (double)r.hi);
      }
    auto &o = s_->hmd.optics;
    std::lock_guard l(s_->hmd.lock);
    if (o.fringe[0] == want[0] && o.fringe[1] == want[1]) return;
    o.fringe[0] = want[0];
    o.fringe[1] = want[1];
    s_->fringeDirty = true;
  }

  // rewrites the one line, keeps the rest of the file
  void save(const std::string &key, double value, const char *format = "%.1f") {
    char n[32];
    snprintf(n, sizeof n, format, value);
    save(key, std::string(n));
  }

  void save(const std::string &key, const std::string &n) {
    std::string t;
    {
      std::ifstream f(ini_, std::ios::binary);
      std::stringstream b;
      b << f.rdbuf();
      t = b.str();
    }
    if (t.empty()) return;
    raw_.kv[key] = n;
    const std::string v = key + " = " + n;
    size_t a = t.rfind("\n" + key + " "), e;
    if (a == std::string::npos)
      t += std::string("\n") + v + "\n";
    else {
      a++;
      e = t.find_first_of("\r\n", a);
      t.replace(a, (e == std::string::npos ? t.size() : e) - a, v);
    }
    {
      std::ofstream f(ini_, std::ios::binary | std::ios::trunc);
      f << t;
    }
    std::error_code x;
    iniTime_ = std::filesystem::last_write_time(ini_, x); // not an edit: reloading it would undo pushes made since
    logf("saved %s", v.c_str());
  }
#ifdef _WIN32
  double ringSeen_ = -1, nextRing_ = 0;
  HANDLE ring_ = nullptr;

  // games read the size only when they start and the void never does, so while the slider in SteamVR's settings moves a
  // green ring shows it. n3ldp_hidden.exe draws it and ends 3 s later
  void sliderRing(double now) {
    static const PageRow &r =
        *std::find_if(kPage, kPage + kPageRows, [](const PageRow &x) { return !strcmp(x.key, "hiddenArea"); });
    double v;
    if (!g_settings || !pageThere_ || !pageRead(r, v)) return;
    const bool first = ringSeen_ < 0;
    if (pageSame(v, ringSeen_)) return;
    ringSeen_ = v;
    if (first || now - g_maskTool < 1) return; // the window has its own ring
    g_ring = pageIni(r, v) / 100;
    g_ringEnd = now + 3;
    if (ring_ && WaitForSingleObject(ring_, 0) == WAIT_TIMEOUT) return;
    if (ring_) CloseHandle(ring_), ring_ = nullptr;
    if (g_ring <= 0) return;
    ring_ = runTool(L"--ring");
  }

  PictureShare share_;
  PictureValues shared_;
  bool sharedOnce_ = false;
  double nextPicture_ = 0;

  void sharePicture() { // also while a slider is still moving
    if (!share_.open(true)) return;
    Config c;
    for (const char *k : {"pictureControls", "sharpness", "brightness", "contrast", "saturation", "vibrance"})
      if (auto i = raw_.kv.find(k); i != raw_.kv.end()) c.kv[k] = i->second;
    if (g_settings && pageThere_)
      for (int i = 0; i < kPageRows; i++)
        if (const PageRow &r = kPage[i]; c.kv.count(r.ini)) {
          double v;
          if (pageRead(r, v) && !pageSame(v, page_[i])) c.kv[r.ini] = std::to_string(pageIni(r, v));
        }
    const PictureValues p = PictureValues::from(c);
    if (sharedOnce_ && !memcmp(&p, &shared_, sizeof p)) return;
    sharedOnce_ = true;
    share_.write(shared_ = p);
  }
#endif
  // SteamVR's "Field of View" slider for a game does nothing until its "Default / Letterbox / Advanced" choice was made
  // once: SteamVR 2.19 ignores the size while "fovScaleFormat" is missing and its own page never writes the default. So
  // write the default the page shows. Needs a look at the file: drivers cannot ask which games there are.
  std::filesystem::path games_;
  std::filesystem::file_time_type gamesTime_{};
  bool gamesTried_ = false;

  void repairGames() {
    if (!g_settings) return;
    std::error_code e;
    if (!gamesTried_) {
      gamesTried_ = true;
      if (auto d = configDir(); !d.empty())
        games_ = d / "steamvr.vrsettings";
      else
        logf("its field of view slider may need Letterbox chosen once");
    }
    if (games_.empty()) return;
    const auto at = std::filesystem::last_write_time(games_, e);
    if (e || at == gamesTime_) return;
    std::ifstream f(games_, std::ios::binary);
    std::stringstream b;
    b << f.rdbuf();
    const std::string t = b.str();
    if (t.empty()) return;
    gamesTime_ = at; // empty: just being written
    for (const std::string &app : fovWithoutFormat(t)) {
      int32_t x = 0;
      g_settings->SetInt32(app.c_str(), "fovScaleFormat", 0, &x);
      logf("field of view slider of %s switched on (%d)", app.c_str(), x);
    }
#ifdef _WIN32
    // "Use Legacy Reprojection Mode" stops SteamVR 2.19.7: a game hangs, and every later one, until SteamVR is started
    // again. Not ours: a headset that does nothing but send where it is hangs the same way (steamvr_test.py . extras
    // legacy night noguard). Off again at once: on the real headset it hangs all the same (0.3 s is enough), but the
    // switch is not left on for the next start. On Linux it is an advised setting, so it stays there.
    if (!raw_.num("allowLegacyReprojection", 0))
      for (const std::string &app : legacyReprojection(t)) {
        int32_t x = 0;
        g_settings->SetBool(app.c_str(), "disableAsync", false, &x);
        logf("legacy reprojection of %s switched off, SteamVR hangs with it (%d)", app.c_str(), x);
      }
#endif
  }

  int pads_ = 1;

  // PICO's controllers off: SteamVR should take other ones, which it only does next to our headset if several drivers
  // may run
  void applyPads() {
    if (const int on = cfg().pads; on != pads_) {
      pads_ = on;
      logf(on ? "the PICO controllers are used" : "the PICO controllers are switched off in the settings");
      int32_t e = 0;
      if (!on && g_settings && !g_settings->GetBool("steamvr", "activateMultipleDrivers", &e)) {
        g_settings->SetBool("steamvr", "activateMultipleDrivers", true, &e);
        logf("told SteamVR to load the drivers of other controllers too, from its next start");
      }
    }
  }

  int boundaryNo_ = 0;

  // where steamvr.vrsettings is; SteamVR names a folder of the driver's own in there
  static std::filesystem::path configDir() {
    char p[1024] = "";
    vr::PropertyRead_t q{vr::Prop_UserConfigPath, p, sizeof p - 1, 0, 0, 0};
    g_props->ReadPropertyBatch(g_ctx->GetDriverHandle(), &q, 1);
    std::error_code e;
    for (auto d = std::filesystem::path(std::u8string((const char8_t *)p)); !d.empty() && d != d.parent_path();
         d = d.parent_path())
      if (std::filesystem::exists(d / "steamvr.vrsettings", e)) return d;
    logf("SteamVR's settings folder was not found (%s, %d)", p, q.eError);
    return {};
  }

  // PICO's own boundary, drawn with its cameras on: its walls go into SteamVR when they are new. The floor is PICO's
  // too, with floorHeightCm on top (blankPose). walls.txt has the ones SteamVR got last. Without a new one the room
  // stays as it is, so other programs may change it.
  std::vector<std::pair<float, float>> walls_;
  bool wallsNew_ = false, light_ = false;
  double wallsAt_ = 0;
  int wallsTries_ = 0;
#ifdef _WIN32
  HANDLE wallsTool_ = nullptr;
#endif
  static bool sameWalls(const std::vector<std::pair<float, float>> &a, const std::vector<std::pair<float, float>> &b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
      if (std::fabs(a[i].first - b[i].first) > 0.01f || std::fabs(a[i].second - b[i].second) > 0.01f) return false;
    return true;
  }

  void newBoundary() {
    std::vector<std::pair<float, float>> p, old;
    {
      std::lock_guard l(s_->boundaryLock);
      p = s_->boundary;
    }
    logf("PICO's boundary arrived: %zu points", p.size());
    if (p.size() < 3) return;
    if (!cfg().boundary) {
      logf("not used, as set in n3ldp.ini");
      return;
    }
    for (auto &q : p)
      if (!(std::fabs(q.first) < 50 && std::fabs(q.second) < 50)) {
        logf("not used, it is not a room");
        return;
      }
    if (cfg().light) {
      p = fewerWalls(p, 48); // most of what the boundary costs goes with the number of walls
      logf("with %zu walls, as SteamVR's surroundings are set to light", p.size());
    }
    {
      std::ifstream f(home() / "walls.txt");
      float x, z;
      while (f >> x >> z) old.push_back({x, z});
    }
    walls_ = p;
    if (sameWalls(p, old) && savedRoom() == OwnRoom) {
      logf("SteamVR has these walls already");
      return;
    }
    wallsNew_ = true;
    wallsTries_ = 0;
    wallsAt_ = 0;
  }

  // n3ldp_hidden.exe hands them to SteamVR as any room setup program does, so SteamVR saves them itself
  void runWalls(double now) {
#ifdef _WIN32
    if (wallsTool_) {
      DWORD r = 0;
      if (!GetExitCodeProcess(wallsTool_, &r) || r == STILL_ACTIVE) return;
      CloseHandle(wallsTool_);
      wallsTool_ = nullptr;
      if (r == 0) {
        logf("SteamVR has PICO's boundary now");
        return;
      }
      logf("SteamVR did not take PICO's boundary (%lu)", r);
      if (wallsTries_ < 3)
        wallsNew_ = true, wallsAt_ = now + 5;
      else if (savedRoom() != OwnRoom)
        forSession();
      return;
    }
    if (!wallsNew_ || now < wallsAt_) return;
    // two at once: SteamVR lets one of them hang
    if (deskTool_) {
      if (WaitForSingleObject(deskTool_, 0) == WAIT_TIMEOUT) return;
      CloseHandle(deskTool_);
      deskTool_ = nullptr;
      wallsAt_ = now + 0.5;
      return;
    }
    wallsNew_ = false;
    wallsTries_++;
    {
      std::ofstream f(home() / "boundary.new", std::ios::binary);
      f.precision(4);
      f << std::fixed;
      for (auto &q : walls_) f << q.first << " " << q.second << "\n";
      if (!f.flush()) logf("boundary.new could not be written");
    }
    wallsTool_ = runTool(L"--walls");
    if (!wallsTool_ && savedRoom() != OwnRoom) forSession();
#else
    if (wallsNew_ && savedRoom() != OwnRoom) forSession();
    wallsNew_ = false;
#endif
  }

  void forSession() {
    float m = 9e9f;
    for (auto &q : walls_) m = std::min(m, std::max(std::fabs(q.first), std::fabs(q.second)));
    giveRoom(walls_, std::max(0.5f, 2 * m), true);
    logf("PICO's boundary is used until SteamVR closes");
  }

  // the time in an entry of ours that SteamVR has not saved over yet
  static constexpr const char *kFresh = "2026-01-01T00:00:00Z";

  enum { NoRoom, FreshRoom, OwnRoom };

  static std::string readAll(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream t;
    t << f.rdbuf();
    return t.str();
  }

  std::filesystem::path roomFile() {
    auto d = configDir();
    return d.empty() ? d : d / "chaperone_info.vrchap";
  }

  int savedRoom() { // what SteamVR has saved for our universe
    const std::string t = readAll(roomFile());
    size_t a = t.find("\"" + std::to_string(kUniverse) + "\""), k;
    if (a == std::string::npos) return NoRoom;
    return (k = t.rfind("\"time\"", a)) != std::string::npos &&
                   t.compare(std::min(t.size(), t.find('"', t.find(':', k)) + 1), strlen(kFresh), kFresh) == 0
               ? FreshRoom
               : OwnRoom;
  }

  static std::string roomEntry(const std::vector<std::pair<float, float>> &p, double play) {
    std::ostringstream j;
    j.precision(4);
    j << std::fixed << "{\"collision_bounds\":[";
#ifdef _WIN32
    const auto q = fewerWalls(p, 128);
#else
    const auto q = fewerWalls(p, 24); // SteamVR draws every wall's lines on their own, which a Steam Deck feels
#endif
    for (size_t i = 0; i < q.size(); i++) {
      auto &a = q[i], &b = q[(i + 1) % q.size()];
      j << (i ? "," : "") << "[[" << a.first << ",0," << a.second << "],[" << a.first << ",2.43," << a.second << "],["
        << b.first << ",2.43," << b.second << "],[" << b.first << ",0," << b.second << "]]";
    }
    j << "],\"play_area\":[" << play << "," << play
      << "],\"seated\":{\"translation\":[0,0,0],\"yaw\":0},\"standing\":{\"translation\":[0," << kZero
      << ",0],\"yaw\":0},\"time\":\"" << kFresh << "\",\"universeID\":\"" << kUniverse << "\"}";
    return j.str();
  }

  void giveRoom(const std::vector<std::pair<float, float>> &p, double play, bool active) { // for this session only
    std::error_code x;
    std::string f = (std::filesystem::temp_directory_path(x) / "n3ldp_boundary").string() +
                    (++boundaryNo_ & 1 ? "1" : "2") + ".vrchap";
    std::ofstream(f, std::ios::binary) << "{\"jsonid\":\"chaperone_info\",\"version\":5,\"universes\":["
                                       << roomEntry(p, play) << "]}";
    s_->hmd.boundaryFile = f;
    if (active) setS(s_->hmd.c, vr::Prop_DriverProvidedChaperonePath, f); // a new name makes SteamVR read it again
  }

  // SteamVR would start its room setup without one, and it saves a floor or play area set in VR only for a room in its
  // own file. So ours is added there once, the others stay as they are
  void firstRoom() {
    if (savedRoom() != NoRoom) return;
    const std::vector<std::pair<float, float>> walls{
        {-15.f, -15.f}, {-15.f, 15.f}, {15.f, 15.f}, {15.f, -15.f}}; // the floor PICO knows, walls out of sight
    const auto f = roomFile();
    std::error_code e;
    std::string t = readAll(f), n = roomEntry(walls, 1);
    bool ok = false;
    if (!f.empty() && t.empty()) { // no file yet: a new one. One that is there but can't be read stays as it is
      ok = !std::filesystem::exists(f, e) || !std::filesystem::file_size(f, e);
      t = "{\"jsonid\":\"chaperone_info\",\"universes\":[" + n + "],\"version\":5}";
    } else if (!f.empty()) { // as the first in its list
      size_t list = t.find("\"universes\"");
      if (list != std::string::npos) list = t.find('[', list);
      const size_t next = list == std::string::npos ? list : t.find_first_not_of(" \t\r\n", list + 1);
      if (next != std::string::npos) {
        t.insert(list + 1, n + (t[next] == ']' ? "" : ","));
        const auto kept = std::filesystem::path(f) += ".before-n3ldp";
        std::filesystem::copy_file(f, kept, std::filesystem::copy_options::skip_existing, e);
        ok = !e;
      }
    }
    if (ok) {
      auto tmp = std::filesystem::path(f) += ".n3ldp";
      {
        std::ofstream o(tmp, std::ios::binary);
        o << t;
        ok = !!o.flush();
      }
      if (ok) std::filesystem::rename(tmp, f, e), ok = !e;
    }
    logf(ok ? "added a room for this headset to SteamVR"
            : "SteamVR's room file could not be changed, a floor set in VR lasts until it closes");
    if (!ok) giveRoom(walls, 1, false);
  }

public:
  int32_t Init(vr::IVRDriverContext *ctx) override {
    g_ctx = ctx;
    g_log = (vr::IVRDriverLog *)ctx->GetGenericInterface(vr::IVRDriverLog::Version);
    g_host = (vr::IVRServerDriverHost *)ctx->GetGenericInterface(vr::IVRServerDriverHost::Version);
    g_props = (vr::IVRProperties *)ctx->GetGenericInterface(vr::IVRProperties::Version);
    g_input = (vr::IVRDriverInput *)ctx->GetGenericInterface(vr::IVRDriverInput::Version);
    g_input4 = (vr::IVRDriverInput4 *)ctx->GetGenericInterface(vr::IVRDriverInput4::Version);
    g_settings = (vr::IVRSettings *)ctx->GetGenericInterface(vr::IVRSettings::Version);
    if (!g_host || !g_props || !g_input) return vr::VRInitError_Init_InterfaceNotFound;
    ini_ = home() / "n3ldp.ini";
    loadIni();
    g_hz = cfg().window ? 0 : displayRate();
    iniRead_ = false;
    loadIni();
    Settings s = cfg();
    g_startLatency = s.vsyncToPhotons;
    startScale_ = s.renderScale;
    syncPage();
    applyPads();
    if (!s.udpPort && HidTransport::paths().empty()) {
      logf("no Neo 3 Link on USB");
      return vr::VRInitError_Init_HmdNotFound;
    }
    s_.reset(new Session);
    light_ = s.light;
    deskAsked_ = false;
    {
      std::ifstream f(home() / "distortion.ini", std::ios::binary);
      std::stringstream t;
      t << f.rdbuf();
      Config c;
      c.parse(t.str());
      s_->hmd.optics.lens = lensFrom(c);
      logf("version 1.0, lens profile: %s", c.kv.empty() ? "built in" : "distortion.ini");
    }
    game_.clear();
    if (raw_.num("fitHands", 0)) save("fitHands", 0, "%.0f"); // left over from the last time
    s_->start();
    for (int i = 0; i < 200 && !(s_->gotAxis && s_->gotIpd); i++)
      Sleep(10); // have lens calibration before SteamVR asks for them
    s_->opticsDirty = false;
    applyFringes();
    s_->fringeDirty = false;
    firstRoom();
    if (!g_host->TrackedDeviceAdded("PICO-N3L-DP", vr::TrackedDeviceClass_HMD, &s_->hmd)) {
      logf("SteamVR refused the headset");
      s_.reset();
      return vr::VRInitError_Init_HmdNotFound;
    }
#ifdef _WIN32
    if (s.picture &&
        !g_host->TrackedDeviceAdded("PICO-N3L-PICTURE", vr::TrackedDeviceClass_DisplayRedirect, &g_pictureDevice))
      logf("SteamVR refused the picture adjustments");
#endif
    return 0;
  }

  void Cleanup() override {
    if (s_) s_->stop();
    s_.reset();
  }

  const char *const *GetInterfaceVersions() override {
    static const char *const v[] = {"ITrackedDeviceServerDriver_005",
                                    "IServerTrackedDeviceProvider_004",
                                    "IVRDisplayComponent_002",
                                    "IVRCameraComponent_003",
                                    "IVRDriverInput_003",
                                    "IVRServerDriverHost_006",
                                    "IVRProperties_001",
                                    nullptr};
    return v;
  }

  void readEvents() {
    vr::VREvent_t e;
    while (g_host->PollNextEvent(&e, sizeof e)) {
      if (e.eventType == vr::VREvent_Input_HapticVibration) {
        for (int h = 0; h < 2; h++)
          if (s_->ctrl[h].c && e.data.haptic.containerHandle == s_->ctrl[h].c) s_->vibrate(h, e.data.haptic);
      } else if (e.eventType == vr::VREvent_SceneApplicationChanged) {
        // process 0: back in the void. SteamVR Home counts as a game, as in PICO's app_check.exe
        bool on = e.data.process.pid != 0;
        if (s_->game.exchange(on) != on)
          logf("%s", on ? "a game is running, controllers in the game grip"
                        : "no game, controllers in the grip for the void");
        const std::string path = on ? programPath(e.data.process.pid) : "";
        if (!on && raw_.num("fitHands", 0)) save("fitHands", 0, "%.0f"); // ends with the game
        game_ = path;
        applyFit(true);
        const bool oculus = namesProgram(raw_.str("oculusHoldGames", "Lucky's Tale VR/LT.exe"), path);
        if (s_->oculusHold.exchange(oculus) != oculus)
          logf("%s", oculus ? "this game counts hands from the handle, as Oculus' own software does: corrected"
                            : "hands as SteamVR counts them");
        const bool byA = namesProgram(raw_.str("recentreByAGames", "Win64/AirCar-Win64-Shipping.exe"), path);
        if (s_->recentreByA.exchange(byA) != byA && byA) logf("this game cannot recentre by itself: hold A for it");
      } else if (e.eventType == vr::VREvent_DashboardActivated || e.eventType == vr::VREvent_DashboardDeactivated) {
        s_->menu = e.eventType == vr::VREvent_DashboardActivated; // its laser starts from SteamVR's own point
      }
    }
  }

  // SteamVR hears of a device when its first packet has come
  void addControllers() {
    for (int h = 0; h < 2; h++) {
      if (s_->seen[h] && !added_[h]) {
        added_[h] = true;
        g_host->TrackedDeviceAdded(s_->ctrl[h].serial(), vr::TrackedDeviceClass_Controller, &s_->ctrl[h]);
      }
      if (s_->bareSeen[h] && !addedBare_[h]) {
        addedBare_[h] = true;
        if (!g_host->TrackedDeviceAdded(s_->bare[h].serial(), vr::TrackedDeviceClass_Controller, &s_->bare[h]))
          logf("SteamVR refused the hand");
      }
      int b = s_->battery[h];
      if (s_->ctrl[h].c && b >= 0 && b != battery_[h]) {
        battery_[h] = b;
        setF(s_->ctrl[h].c, vr::Prop_DeviceBatteryPercentage, b / 100.f);
      }
    }
  }

  void addBody() {
    for (int i = 0; i < kPartCount; i++)
      if (!addedBody_[i] && cfg().part[i]) {
        addedBody_[i] = true;
        const std::string serial = s_->body[i]->serial(), key = "/devices/n3ldp/" + serial;
        char r[64] = "";
        int32_t e = 0;
        // "Manage trackers" in SteamVR; a role chosen there is kept
        if (g_settings) {
          g_settings->GetString("trackers", key.c_str(), r, sizeof r, &e);
          if (!r[0])
            g_settings->SetString("trackers", key.c_str(), (std::string("TrackerRole_") + kParts[i].role).c_str(), &e);
        }
        if (!g_host->TrackedDeviceAdded(serial.c_str(), vr::TrackedDeviceClass_GenericTracker, s_->body[i].get()))
          logf("SteamVR refused the tracker %s", kParts[i].name);
      }
  }

  void addObjects() {
    for (int i = 0, n = s_->objects; i < n; i++) {
      auto &o = s_->object[i];
      if (!addedObject_[i]) {
        addedObject_[i] = true;
        if (!g_host->TrackedDeviceAdded(o.t->serial().c_str(), vr::TrackedDeviceClass_GenericTracker, o.t.get()))
          logf("SteamVR refused the tracker %s", o.t->name.c_str());
      }
      if (int b = o.battery; o.t->props && b != objectBattery_[i]) {
        objectBattery_[i] = b;
        setF(o.t->props, vr::Prop_DeviceBatteryPercentage, b / 100.f);
      }
    }
  }

  void RunFrame() override {
    if (!s_) return;
    readEvents();
    uint32_t hid = s_->hmd.id;
    if (hid == ~0u) return;
    if (s_->opticsDirty.exchange(false)) {
      s_->hmd.applyIpd();
      g_host->VendorSpecificEvent(hid, vr::VREvent_LensDistortionChanged, "", 0);
      logf("optics updated, ipd %.1f mm", s_->hmd.optics.ipd * 1000);
    }
    // SteamVR asks for the lens mesh again, a few ms of work
    if (s_->fringeDirty.exchange(false)) g_host->VendorSpecificEvent(hid, vr::VREvent_LensDistortionChanged, "", 0);
    if (cfg().eyeDepth != s_->hmd.depthShown) {
      s_->hmd.applyIpd();
      logf("eyes %.0f mm behind the tracked point", s_->hmd.depthShown * 1000);
    }
    const bool light = cfg().light;
    if (s_->boundaryDirty.exchange(false) || light != light_) light_ = light, newBoundary();
    runWalls(nowSeconds());
    addControllers();
    if (s_->bodySeen) addBody();
    addObjects();
    double now = nowSeconds();
    if (now > nextCheck_) {
      nextCheck_ = now + 1;
      if (s_->saveLatency.exchange(false)) save("vsyncToPhotonsMs", cfg().vsyncToPhotons * 1000);
      s_->hmd.applySound(now);
    }
    if (now > nextPage_) {
      nextPage_ = now + 0.25;
      repairGames();
      if (s_->fitDirty.exchange(false) && !game_.empty())
        save("handFit", withHandFit(raw_.str("handFit", ""), programName(game_), s_->fit()));
      if (loadIni()) {
        logf("settings reloaded, panel latency %.1f ms", cfg().vsyncToPhotons * 1000);
        if (s_->hmd.camera.format) s_->hmd.camera.follow(cfg().usbCamera, cfg().cameraLook);
        applyFit();
      }
      pagePaths();
      syncPage();
      applyFringes();
      applyPads();
      showDesktop();
    }
#ifdef _WIN32
    if (now > nextRing_) nextRing_ = now + 0.02, sliderRing(now);
    if (now > nextPicture_ && cfg().picture) nextPicture_ = now + 0.02, sharePicture();
#endif
    double m = cfg().mask;
    if (m != mask_) mask_ = m, maskAt_ = now; // SteamVR gets the mesh once the size has rested for a moment
    if (now - maskAt_ > 0.4) {
      s_->hmd.applyMask(m);
      if (g_maskChanged.exchange(false)) save("hiddenAreaSize", m * 100);
    }
  }

  bool ShouldBlockStandbyMode() override { return false; }

  void EnterStandby() override {}

  void LeaveStandby() override {}
} g_provider;
} // namespace
