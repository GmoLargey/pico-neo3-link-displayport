// The driver's page in SteamVR's own settings (resources/settings/settingsschema.vrsettings). n3ldp.ini stays the one
// place where the settings live: the page shows its values, and what is changed on the page is written back into it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace n3l {
// A slider's limits and its snap point have to be SteamVR paths ("/driver_n3ldp/<key>/min") that the driver fills:
// SteamVR looks them up even if the page has plain numbers or nothing there, and its settings window then fails and
// turns black (seen with 2.19.7).
struct PageRow {
  const char *key, *ini; // name in SteamVR's section driver_n3ldp, and in n3ldp.ini
  bool sw;
  double def; // a switch or a slider; the value in n3ldp.ini if it says nothing, also where the slider snaps
  double mul;
  int lo, hi, decimals; // the slider goes from lo to hi, which is the value in n3ldp.ini * mul
  bool offAtEnd;        // the right end is off, 0 in n3ldp.ini
};
#ifdef _WIN32
constexpr double kPageScale = 1.5;
constexpr int kPageScaleMin = 1;
#else
constexpr double kPageScale = 0.8;
constexpr int kPageScaleMin = 0; // the Deck starts below 1, and the limit has to be a whole number
#endif
const PageRow kPage[] = {{"picoControllers", "picoControllers", true, 1},
                         {"bodyHips", "bodyHips", true, 1},
                         {"bodyFeet", "bodyFeet", true, 1},
                         {"bodyKnees", "bodyKnees", true, 1},
                         {"bodyChest", "bodyChest", true, 0},
                         {"bodyElbows", "bodyElbows", true, 0},
                         {"headsetSound", "headsetSound", true, 1},
                         {"desktopAtStart", "desktopAtStart", true, 0},
                         {"floorHeight", "floorHeightCm", false, 0, 1, -30, 30, 0},
                         {"ignoreStuckThumb", "stuckThumbrestMs", true, 500},
                         {"vibrationPercent", "hapticStrength", false, 1, 100, 0, 100, 0},
                         {"vibrationLength", "hapticMaxMs", false, 40, 1, 10, 100, 0, true},
                         {"stickDeadzonePercent", "stickDeadzone", false, 0.04, 100, 0, 20, 0},
                         {"handTracking", "handTracking", true, 0},
                         {"handsAsControllers", "handsAsControllers", true, 0},
                         {"controllerSmoothing", "controllerSmoothMs", false, 60, 1, 0, 200, 0},
                         {"controllerSensitivityPercent", "controllerSensitivity", false, 1, 100, 25, 300, 0},
                         {"controllerLead", "controllerExtraMs", false, 0, 1, 0, 40, 0},
                         {"sharpnessPercent", "sharpness", false, 0, 100, 0, 100, 0},
                         {"brightnessPercent", "brightness", false, 1, 100, 50, 150, 0},
                         {"contrastPercent", "contrast", false, 1, 100, 50, 150, 0},
                         {"saturationPercent", "saturation", false, 1, 100, 0, 200, 0},
                         {"vibrancePercent", "vibrance", false, 0, 100, -100, 100, 0},
                         {"fringeRed", "fringeRed", false, 0, 1, -40, 40, 0},
                         {"fringeBlue", "fringeBlue", false, 0, 1, -40, 40, 0},
                         {"hiddenArea", "hiddenAreaSize", false, 115, 1, 80, 141, 0, true},
#ifndef _WIN32 // on Windows it is in the PC window. tools/release_linux.sh adds it to the page
                         {"pictureTimingMs", "vsyncToPhotonsMs", false, 11.5, 1, 5, 30, 1},
#endif
                         {"eyeDepth", "eyeDepthMm", false, 38, 1, 0, 60, 0},
                         {"renderResolution", "renderScale", false, kPageScale, 1, kPageScaleMin, 4, 1}};
// SteamVR's own default for the picture timing (default.vrsettings). A slider never gives this value, so it means the
// page was reset
constexpr double kTimingReset = 11.501;

// ms from the vsync to the panel lighting up, if n3ldp.ini has 0
inline double timingFor(double hz) { return hz > 0 && hz < 81 ? 14 : 11.5; }

constexpr int kPageRows = sizeof kPage / sizeof kPage[0];

inline double pageShown(const PageRow &r, double ini) {
  return r.sw ? ini != 0 : r.offAtEnd && (ini <= 0 || ini * r.mul >= r.hi) ? r.hi : ini * r.mul;
}

inline double pageIni(const PageRow &r, double shown) {
  if (r.sw) return shown != 0 ? r.def > 1 ? r.def : 1 : 0;
  const double k = r.decimals ? 10 : 1, v = std::clamp(std::round(shown * k) / k, (double)r.lo, (double)r.hi);
  return r.offAtEnd && v >= r.hi ? 0 : !strcmp(r.key, "renderResolution") ? std::max(v, 0.5) : v / r.mul;
}

inline bool pageSame(double a, double b) { return std::fabs(a - b) < 0.0005; }

// what SteamVR is told for one eye, of the panel's 1832 x 1920
inline uint32_t eyePixels(int full, double scale) { return (uint32_t)(full * scale / 4 + 1e-6) * 4; }
} // namespace n3l
