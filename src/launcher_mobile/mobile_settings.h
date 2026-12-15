// wwe2k14 phone launcher - its settings and the game's command line (Session 71, ANDROID_PLAN F4).
//
// The settings live in <app files>/launcher_settings.json (the WWE 2K14 folder; the PC launcher's file is
// %APPDATA%\wwe2k14-launcher\settings.json). Keys that mean the same as the PC's keep the PC's names (resolution,
// draw_height, frame_rate, texture_filter, aspect, language, dlc, dlc_off, check_updates).
//
// The flags follow the PC launcher's mapping (src\gfx_settings.h GraphicsFlags, src\launcher\launcher_core.h
// GameFlags) for the choices a phone gets. gfx_settings.h itself is not included: on Android it pulls in the game
// runtime's logging (src\platform\compat.h), which this library does not link. The Android game already applies the
// NATIVE renderer's list and 720p by itself (src\wwe2k14_app.h, Session 63), so nothing here repeats them.
#pragma once

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../stream_free_target.h"  // S105 A1b: kStreamFreeTarget
#include "../launcher/logo_slots_setting.h"  // S113 LOGOSLOTS-F: the Create-a-Logo slot setting and its flag (std only)
#include "presets.h"  // v0.6.0 (PRESETS / FPS LOCK): the preset table, the lock choices, the step mapping (pure, host-tested)
#include "../crowd_gpu_guard.h"  // S172: the weak-Mali crowd guard (pure, host-tested)
#include "resolution_choices.h"  // the five Android resolution rows and the nearest-row rule for a stored pair outside them (pure, host-tested)

namespace mlauncher {

using wwe2k14::kStreamFreeTarget;  // S105 A1b
namespace fs = std::filesystem;

// The phone's resolutions: the five rows in resolution_choices.h, shared with the in-game panel and the
// game's GRAPHICS menu on Android, so no screen can offer a row another one reads back as something else
// (1440P and 4K are PC rows; a stored pair outside the five reads as the nearest row, logged by the caller).
using Resolution = ResolutionChoice;
inline constexpr const Resolution* kResolutions = kAndroidResolutions;
inline constexpr int kResolutionCount = kAndroidResolutionCount;
inline constexpr int kDefaultResolution = kAndroidDefaultResolution;  // 720p (the Android build's default since Session 63)

// frame_rate values as in gfx_settings.h: 1 60 everywhere, 0 classic (30 fps entrances), 2 high refresh (120 steps a second),
// 3 30 everywhere (Session 94 removed it, players asked for it back the same day: Jarrod, "rightfully claimed experimental").
struct FrameRate {
  const char* name;
  int value;
};
struct FrameRateChoice {
  const char* name;
  const char* name_id;  // v0.6.2: the name in Indonesian (the launcher follows the language)
  const char* note;
  const char* note_id;  // v0.6.2: the note in Indonesian; the translations match the panel's (ingame_panel.h)
  int value;
};
inline constexpr FrameRateChoice kFrameRates[] = {
    {"STANDARD", "STANDAR", "60 fps matches, 30 fps entrances", "Match 60 fps, entrance 30 fps", 0},
    {"60FPS ENTRANCES", "60FPS ENTRANCES", "60 fps everywhere", "60 fps di mana-mana", 1},
    {"120FPS", "120FPS", "For stronger phones: the game runs at 120 fps while keeping real-time speed",
     "Untuk HP yang lebih kuat: game berjalan 120 fps dengan kecepatan tetap real-time", 2},
    {"30FPS", "30FPS", "For weaker phones: 30 fps everywhere, matches included",
     "Untuk HP yang lebih lemah: 30 fps di mana-mana, termasuk match", 3}};

// The game's languages (launcher_core.h AutoLanguage: the runtime's user_language ids that change its text).
// INDONESIAN (16) is the host-served sixth language: the game itself shows English for 16, and the GetString
// hook answers the Indonesian table (src\indonesian_strings.h).
struct Language {
  const char* name;
  const char* name_id;  // v0.6.2: the language's name in Indonesian (the launcher follows the language)
  int id;
};
inline constexpr Language kLanguages[] = {{"AUTOMATIC", "OTOMATIS", 0}, {"ENGLISH", "INGGRIS", 1}, {"GERMAN", "JERMAN", 3},
                                          {"FRENCH", "PRANCIS", 4},    {"SPANISH", "SPANYOL", 5}, {"ITALIAN", "ITALIA", 6},
                                          {"INDONESIAN", "BAHASA INDONESIA", 16}};

// The render-scale slider (v0.6.0, work/graphics-slider-spec.md): 100% = 720 lines of draw height (the game's native
// 1280x720 render), 50% = 360 lines (the host's floor), 400% = 2880 lines (the host's ceiling), steps of 5%.
// render_percent 0 = follow the resolution row (today's behaviour, the default); anything else is the slider's override.
// The percent is the stored value; the draw height is derived (even, 360..2880), never stored twice.
inline int RenderDrawHeight(int percent) {
  const int p = std::clamp(percent, 50, 400);
  int h = (720 * p + 50) / 100;  // round(720 * pct / 100)
  if (h & 1) ++h;                // even: the half- / quarter-resolution passes never see an odd size
  return std::clamp(h, 360, 2880);
}
// The smallest resolution scale that covers the percent (1..4): the game's own copies are made at the resolution's
// whole size, so a constant 4 would allocate 4K copies even at 50%.
inline int RenderScaleForPercent(int percent) { return std::clamp((std::clamp(percent, 50, 400) + 99) / 100, 1, 4); }
// The percent a draw height shows as (LOW 480 -> 67%, 600 -> 83%): rounded to the nearest whole percent.
inline int RenderPercentFromDrawHeight(int draw_height) { return (100 * draw_height + 360) / 720; }
// A hand-edited value that is not a slider stop reads as the nearest one; 0 (follow the row) and out-of-range
// small values read as 0 / the floor.
inline int ClampRenderPercent(int v) {
  if (v <= 0) return 0;
  if (v < 50) return 50;
  if (v > 400) return 400;
  return ((v + 2) / 5) * 5;
}

struct Settings {
  // The game files: Android - the content:// address the file picker gave (the app keeps read access to it); the PC
  // test build - a path. Empty = look in <files>/game (copied over USB).
  std::string game_uri;
  std::string game_name;  // what the picker called it (shown)
  int resolution = kDefaultResolution;  // index into kResolutions
  std::string resolution_note;  // set by LoadSettings when the stored pair was not an Android row and read as the nearest one; logged, never saved
  int render_percent = 0;  // v0.6.0 (RENDER SCALE): 0 = follow the resolution row; else 50..400 in steps of 5 (see above)
  int frame_rate = 1;
  int fps_lock = 0;  // v0.6.0 (FPS LOCK): the frame-rate cap, 0 = off (FRAME RATE decides), else 30 / 60 / 120. The cap is the
                     // game's step rate (presets.h ResolveStep), not a pump cap: the live game has no FramePump (rplay only).
  int texture_filter = 0;  // 0 standard, 1 8x, 2 16x
  int aspect = 0;          // 0 16:9 with bars (the game's own), 1 fill the screen (Hor+, src\ultrawide.h)
  int language = 0;        // kLanguages id; 0 = automatic
  bool dlc = true;
  bool superstars = false;  // Session 98: USE MY SUPERSTARS (the Superstar Importer's pack in <files>/mods/superstars; the PC launcher's key)
  bool music = false;       // Lane 286: USE MY MUSIC (songs and themes in <files>/mods/music; the PC launcher's USE MY VIDEOS switch also carries music)
  bool permanent_blood = false;  // S111: PERMANENT BLOOD, a mod (the PC launcher's key and flag, launcher_core.h): the floor splats stay all scene
  bool ramp_camera = false;      // S111: RAMP CAMERA (the PC launcher's key, launcher_core.h): no row here; the pause menu's
                                 // VISUAL PRESENTATION row writes it into this file, so it is kept and passed on, never dropped
  int logo_slots = launcher::kLogoSlotsMax;  // S113 LOGOSLOTS-F: the Create-a-Logo slot count every start takes (100, no choice shown; the PC's key and rule, launcher_core.h Settings)
  std::string dlc_off;     // switched-off pack ids, "3,5"
  // Session 85 (Jarrod: "same work let's get it into android"): as the PC launcher's SHADOWS, CROWD DENSITY and DEPTH OF
  // FIELD (gfx_settings.h): defaults = the normal look; the SDK cvars gpu_dynamic_shadows, gpu_scene_crowd_density (0-100,
  // 10% steps) and gpu_depth_of_field.
  bool shadows = true;
  bool depth_of_field = true;
  bool film_grain = true;  // Session 100 settings parity S3: the 30 Years mode's old-film filter (--wwe2k14_film_grain; the new renderer)
  int crowd_density = 100;
  // Session 93 (Jarrod: the low-end tier is chosen automatically from the GPU class, with a launcher override): 0 AUTO,
  // 1 LOW, 2 STANDARD (gfx_settings.h ResolveQualityTier). AUTO is LOW on every phone for now (refine later with the
  // SDK's `gpu_class` cvar, set from its quirks table at device creation). Session 95: LOW only supplies a STARTING value, the
  // crowd at 70% (ApplyLowStart, once); the sliders are what runs. A missing key = AUTO (no settings_version bump).
  int quality_tier = 0;
  // Session 95 (Jarrod, 2026-11-06: "The individual settings take priority but yes they start with our safe low defaults"):
  // LOW no longer lowers the crowd behind the slider. The first launch with this build (a first run, or a file from before the
  // key) writes LOW's starting crowd (70%) into the slider once (ApplyLowStart; mobile_main.cpp Start) and saves this flag.
  // After that the slider is the player's.
  bool tier_defaults_applied = false;
  // v0.6.8 (LOW 30 fps default): the one-time move to 30 fps for LOW files
  // has run (ApplyLow30; mobile_main.cpp Start). A missing key = not run.
  bool low30_applied = false;
  // Session 90 (Jarrod: "put the true native one on my phone"): the PC launcher's Advanced TRUE NATIVE
  // (--wwe2k14_d3d_owned, src\d3d_owned.h). Session 93 (Jarrod, 2026-11-06 01:1x: "True native should become the
  // default, even retroactively ... we'll still have the toggle"): on by default; a file from before settings_version 1
  // moves to it once (LoadSettings), so an OFF picked after that stays.
  bool true_native = true;
  // Session 95 after v0.3.0 (Jarrod: "We should disable it, and honestly remove that whole storage bit from the launcher settings
  // now that it doesn't matter"): the Session 93 tester options are gone - the storage test (real vertex buffers removed the
  // 128 MiB dependence) and reduced precision (never measured on its own, the lead for white arena surfaces on Adreno 720 / 830).
  // Old files keep their "storage_test" / "mediump" keys; nothing reads them.
  int settings_version = 1;  // Session 93: 1 = the file has had the one-time move to TRUE NATIVE
  // Touch controls (ANDROID_PLAN F1, Jarrod 2026-10-28): 0 automatic (hidden while a controller is connected),
  // 1 always, 2 off; size and opacity in percent; a short vibration on each press (off by default).
  int touch_mode = 0;
  int touch_size = 100;
  int touch_opacity = 70;
  bool touch_vibrate = false;
  int touch_button_style = 0;  // S141: 0 Xbox letters, 1 PlayStation shapes (the look only)
  // S114 PADVIS (Jarrod 2026-12-02: "This will also be a default, like it is on PC with mouse controls already"): MENU TOUCH, touch on the
  // menus with the touch controls hidden there (a corner icon brings them back); off = --wwe2k14_menu_touch=false (the controls show everywhere).
  bool menu_touch = true;
  bool check_updates = true;
  // Session 73: dynamic resolution (src\dynamic_res.h): a step smaller while the phone cannot keep up.
  bool dynamic_res = true;
  // Session 112: dynamic resolution's battery-temperature limit in degrees C (src\dynamic_res.h): at or
  // above it the picture steps down one level, and it probes back up once the battery cools 2 C below it.
  int battery_temp_limit_c = 42;
  // CHEATS tab (the in-game panel's CHEATS tab, src/cheats_tick.h): all off by default. The launcher passes
  // them as --wwe2k14_cheat_* flags and the panel's toggles write the same keys, so one side never drops the other's.
  bool cheat_inf_finisher = false;
  bool cheat_inf_signature = false;
  bool cheat_cpu_passive = false;
  bool cheat_omg_ring = false;
  bool cheat_auto_reverse = false;
  // Session 94 (Jarrod): PERFORMANCE MODE, SAFE SHADERS and BIG CORES are gone (old files still load; the keys are ignored).
  // Session 73 (Jarrod's ideas 1, 2, 4 of the fourth ten): Snapdragon Game Super Resolution 1 from the game's picture
  // to the screen (SDK present_effect=sgsr) instead of a plain stretch; PERFORMANCE MODE (the scene drawn at 540p at
  // most + SGSR + the crowd members out of view left out, gpu_scene_crowd_cull 2, exact); FAST SHADERS (the pixel
  // shaders' colour maths at half precision, gpu_native_ps_relaxed_precision; a test).
  bool sgsr = true;
  bool fast_shaders = false;
  // Session 80 (Jarrod: "a little fps/frametime/temperature graph ... the toggle in the logging settings"; then "maybe we
  // could have both as options, light and verbose"): the game's performance overlay (src\perf_overlay.h): 0 off,
  // 1 light (the numbers only), 2 verbose (a box with the numbers and a frame-time graph).
  int perf_overlay = 0;
  // The bar's meters (src\perf_overlay.h, one bit each; gfx_settings.h kPerfMeter*): 511 = all nine on.
  int perf_meters = 511;
  bool perf_pinned = true;  // the bar pinned (no touch at all) or draggable
  int perf_x = -1, perf_y = -1;  // the bar's top-left in display pixels; -1 = the top-left default
  // Session 72 (Android drivers, src\android_driver.h): a bundled custom Vulkan driver's file name, or (part 8) one the
  // player imported: kUserDriverPrefix + its folder under platform::DriversDir(); empty = the phone's own driver.
  std::string driver;
  // Session 73 (Jarrod's idea 10 of the fourth ten, a tester's Turnip 26.2.5 drew white surfaces and orange ropes): the
  // custom drivers the player said looked right / looked broken on this phone (comma-separated ids), asked once after
  // the first game that got going with one.
  std::string drivers_ok, drivers_bad;
};

inline bool IdListHas(const std::string& list, const std::string& id) {
  return !id.empty() && ("," + list + ",").find("," + id + ",") != std::string::npos;
}
inline void IdListAdd(std::string& list, const std::string& id) {
  if (id.empty() || IdListHas(list, id)) return;
  list += (list.empty() ? "" : ",") + id;
}

// Session 72 (Jarrod: "we should have many drivers for all the most common android devices"): the custom drivers
// the APK can carry, built from source by tools\android\drivers\build_drivers.ps1. The launcher offers the ones it
// finds in the app's library folder.
struct BundledDriver {
  const char* file;  // in the app's native library folder
  const char* name;  // shown
  const char* note;  // which phones
  const char* note_id;  // v0.6.2: the note in Indonesian; the translations match the panel's (ingame_panel.h)
};
inline constexpr BundledDriver kDrivers[] = {
    // Session 73: + upstream Mesa's Adreno 710 / 720 / 722 entries (tools\android\drivers\mesa_patches).
    {"libvulkan_freedreno.so", "TURNIP (Mesa 26.2.5)",
     "Snapdragon phones: Adreno 6xx, 7xx (now also 710, 720 and 722) and 8xx.",
     "HP Snapdragon: Adreno 6xx, 7xx (kini juga 710, 720 dan 722) dan 8xx."},
    {"libvulkan_panfrost.so", "PANVK (Mesa 27, experimental)",
     "Exynos, MediaTek and Tensor phones with a Mali GPU (G52 to G720), Android 12 or newer.",
     "HP Exynos, MediaTek dan Tensor dengan GPU Mali (G52 sampai G720), Android 12 atau lebih baru."},
};

inline constexpr const char* kUserDriverPrefix = "user:";

template <class T>
inline void Get(const nlohmann::json& j, const char* k, T& v) {
  if (j.contains(k)) try { v = j.at(k).get<T>(); } catch (...) {}
}

// The row a stored pair reads as (resolution_choices.h): itself when it is one of the five, else the nearest
// row, with `mapped` set so the caller can log it. A 1440P / 4K pair from the game's GRAPHICS menu used to
// fall through to the 720P default here without a word; it now reads as 1080P and LoadSettings says so.
inline int ResolutionIndex(int resolution, int draw_height, bool* mapped = nullptr) {
  return AndroidResolutionIndex(resolution, draw_height, mapped);
}

inline Settings LoadSettings(const fs::path& p) {
  Settings s;
  std::ifstream f(p, std::ios::binary);
  if (!f) return s;
  try {
    const nlohmann::json j = nlohmann::json::parse(f);
    int resolution = 0, draw_height = 0;
    Get(j, "game_uri", s.game_uri), Get(j, "game_name", s.game_name);
    Get(j, "resolution", resolution), Get(j, "draw_height", draw_height);
    bool mapped = false;
    s.resolution = ResolutionIndex(resolution, draw_height, &mapped);
    if (mapped && (j.contains("resolution") || j.contains("draw_height"))) {
      const Resolution& r = kResolutions[s.resolution];
      s.resolution_note = "stored resolution " + std::to_string(resolution) + " draw_height " +
                          std::to_string(draw_height) + " is not an Android choice; using " + r.name +
                          " (resolution " + std::to_string(r.resolution) + " draw_height " +
                          std::to_string(r.draw_height) + ")";
    }
    Get(j, "render_percent", s.render_percent);  // v0.6.0 (RENDER SCALE; a missing key = follow the row)
    Get(j, "frame_rate", s.frame_rate), Get(j, "texture_filter", s.texture_filter), Get(j, "aspect", s.aspect);
    Get(j, "fps_lock", s.fps_lock);  // v0.6.0 (FPS LOCK; a missing key = off)
    Get(j, "language", s.language), Get(j, "dlc", s.dlc), Get(j, "dlc_off", s.dlc_off);
    Get(j, "superstars", s.superstars);  // Session 98
    Get(j, "music", s.music);  // Lane 286
    Get(j, "permanent_blood", s.permanent_blood);  // S111 (the PC launcher's key)
    Get(j, "ramp_camera", s.ramp_camera);          // S111 (written by the pause menu's row; kept across saves)
    Get(j, "logo_slots", s.logo_slots);  // S113 LOGOSLOTS-F (a missing key = 100)
    Get(j, "touch_mode", s.touch_mode), Get(j, "touch_size", s.touch_size);
    Get(j, "touch_opacity", s.touch_opacity), Get(j, "touch_vibrate", s.touch_vibrate);
    Get(j, "touch_button_style", s.touch_button_style);  // S141 (a missing key = Xbox)
    Get(j, "menu_touch", s.menu_touch);  // S114 PADVIS (a missing key = on)
    Get(j, "check_updates", s.check_updates);
    Get(j, "driver", s.driver);
    Get(j, "drivers_ok", s.drivers_ok), Get(j, "drivers_bad", s.drivers_bad);
    Get(j, "dynamic_res", s.dynamic_res);
    Get(j, "battery_temp_limit_c", s.battery_temp_limit_c);
    Get(j, "cheat_inf_finisher", s.cheat_inf_finisher);  // CHEATS tab (a missing key = off)
    Get(j, "cheat_inf_signature", s.cheat_inf_signature);
    Get(j, "cheat_cpu_passive", s.cheat_cpu_passive);
    Get(j, "cheat_omg_ring", s.cheat_omg_ring);
    Get(j, "cheat_auto_reverse", s.cheat_auto_reverse);
    Get(j, "sgsr", s.sgsr), Get(j, "fast_shaders", s.fast_shaders);
    Get(j, "perf_overlay", s.perf_overlay);
    Get(j, "perf_meters", s.perf_meters);
    Get(j, "perf_pinned", s.perf_pinned);
    Get(j, "perf_x", s.perf_x), Get(j, "perf_y", s.perf_y);
    Get(j, "shadows", s.shadows), Get(j, "depth_of_field", s.depth_of_field), Get(j, "crowd_density", s.crowd_density);
    Get(j, "film_grain", s.film_grain);  // Session 100 (a missing key = on)
    Get(j, "true_native", s.true_native);  // Session 90
    Get(j, "quality_tier", s.quality_tier);  // Session 93
    Get(j, "tier_defaults_applied", s.tier_defaults_applied);
    Get(j, "low30_applied", s.low30_applied);  // v0.6.8 (LOW 30 fps default; a missing key = not run)
    int version = 0;  // Session 93: files from before it move to TRUE NATIVE once (the next save writes version 1)
    Get(j, "settings_version", version);
    s.true_native = true;  // S101 (Jarrod 2026-11-13: "hide true native"): always on; the toggle is hidden
  } catch (...) {
  }
  s.crowd_density = (std::clamp(s.crowd_density, 0, 100) + 5) / 10 * 10;  // Session 85
  s.battery_temp_limit_c = std::clamp(s.battery_temp_limit_c, 35, 50);  // Session 112
  if (s.frame_rate < 0 || s.frame_rate > 3) s.frame_rate = 1;
  s.render_percent = ClampRenderPercent(s.render_percent);  // v0.6.0 (RENDER SCALE)
  s.fps_lock = ClampFpsLock(s.fps_lock);  // v0.6.0 (FPS LOCK): a hand-edited value that is not a choice reads as off
  s.texture_filter = std::clamp(s.texture_filter, 0, 2);
  s.quality_tier = std::clamp(s.quality_tier, 0, 2);
  s.aspect = std::clamp(s.aspect, 0, 1);
  s.touch_mode = std::clamp(s.touch_mode, 0, 2);
  s.touch_size = std::clamp(s.touch_size, 60, 150);
  s.touch_opacity = std::clamp(s.touch_opacity, 20, 100);
  s.touch_button_style = std::clamp(s.touch_button_style, 0, 1);  // S141
  s.perf_overlay = std::clamp(s.perf_overlay, 0, 2);
  s.perf_meters = std::clamp(s.perf_meters, 0, 511);  // all nine bits (gfx_settings.h kPerfMetersAll)
  if (s.perf_x < -1) s.perf_x = -1;
  if (s.perf_y < -1) s.perf_y = -1;
  s.logo_slots = launcher::LogoSlotsSetting(s.logo_slots);
  return s;
}

// Session 95: LOW's player-visible starting value, written into the slider (first run on a phone, or the player picking LOW in
// GRAPHICS): the crowd 100% -> 70%. The resolution is left alone (the phone's default is already 720p; 1080P is a hand pick).
// Returns true when the crowd moved.
inline constexpr int kLowStartCrowd = 70;
inline bool ApplyLowStart(Settings& s) {
  if (s.crowd_density < 100) return false;
  s.crowd_density = kLowStartCrowd;
  return true;
}

// v0.6.8 (LOW 30 fps default): LOW (every phone's AUTO) starts at 30 fps.
// A file whose rate is still the untouched default (frame_rate 1, fps_lock 0)
// moves to frame_rate 3 + fps_lock 30 once (mobile_main.cpp Start, next to
// the tier-defaults block). A rate the player picked — a preset, a row, a hand
// edit — stays, and STANDARD never moves. Returns true when the default was
// written.
inline bool ApplyLow30(Settings& s) {
  if (!Low30Applies(s.quality_tier, s.frame_rate, s.fps_lock)) return false;
  s.frame_rate = 3;
  s.fps_lock = 30;
  return true;
}

// v0.6.0 (PRESETS): a preset writes the full graphics config at once (the sliders then show it; the player can still tweak
// after, and the row shows CUSTOM when the settings no longer match a preset).
inline void ApplyPreset(Settings& s, int preset) {
  const Preset& p = kPresets[std::clamp(preset, 0, kPresetCount - 1)];
  s.resolution = ResolutionIndex(p.resolution, p.draw_height);
  s.render_percent = 0;  // v0.6.0 (RENDER SCALE): a preset is the resolution row's value again, not a slider override
  s.texture_filter = p.texture_filter;
  s.shadows = p.shadows;
  s.depth_of_field = p.depth_of_field;
  s.film_grain = p.film_grain;
  s.crowd_density = p.crowd_density;
  s.frame_rate = p.frame_rate;
  s.fps_lock = p.fps_lock;
  s.sgsr = p.sgsr;
}

// The preset the current settings match, or -1 (tweaked). The row shows the match; AUTO is the tier, not a value bundle.
inline int PresetMatch(const Settings& s) {
  for (int i = 0; i < kPresetCount; ++i) {
    const Preset& p = kPresets[i];
    if (s.resolution == ResolutionIndex(p.resolution, p.draw_height) && s.render_percent == 0 &&  // v0.6.0: a slider override never matches a preset
        s.texture_filter == p.texture_filter &&
        s.shadows == p.shadows && s.depth_of_field == p.depth_of_field && s.film_grain == p.film_grain &&
        s.crowd_density == p.crowd_density && s.frame_rate == p.frame_rate && s.fps_lock == p.fps_lock && s.sgsr == p.sgsr)
      return i;
  }
  return -1;
}

inline bool SaveSettings(const fs::path& p, const Settings& s) {
  const Resolution& r = kResolutions[std::clamp(s.resolution, 0, kResolutionCount - 1)];
  const nlohmann::json j = {{"game_uri", s.game_uri},           {"game_name", s.game_name},
                            {"resolution", r.resolution},       {"draw_height", r.draw_height},
                            {"render_percent", s.render_percent},  // v0.6.0 (RENDER SCALE)
                            {"frame_rate", s.frame_rate},       {"fps_lock", s.fps_lock},
                            {"texture_filter", s.texture_filter},
                            {"aspect", s.aspect},               {"language", s.language},
                            {"dlc", s.dlc},                     {"dlc_off", s.dlc_off},
                            {"superstars", s.superstars},
                            {"music", s.music},
                            {"permanent_blood", s.permanent_blood},
                            {"ramp_camera", s.ramp_camera},
                            {"logo_slots", s.logo_slots},
                            {"touch_mode", s.touch_mode},       {"touch_size", s.touch_size},
                            {"touch_opacity", s.touch_opacity}, {"touch_vibrate", s.touch_vibrate},
                            {"touch_button_style", s.touch_button_style},
                           {"menu_touch", s.menu_touch},
                            {"check_updates", s.check_updates}, {"driver", s.driver},
                            {"dynamic_res", s.dynamic_res},     {"battery_temp_limit_c", s.battery_temp_limit_c},
                            {"sgsr", s.sgsr},
                            {"cheat_inf_finisher", s.cheat_inf_finisher},  // CHEATS tab (the launcher's save keeps the panel's keys)
                            {"cheat_inf_signature", s.cheat_inf_signature},
                            {"cheat_cpu_passive", s.cheat_cpu_passive},
                            {"cheat_omg_ring", s.cheat_omg_ring},
                            {"cheat_auto_reverse", s.cheat_auto_reverse},
                            {"fast_shaders", s.fast_shaders},
                            {"drivers_ok", s.drivers_ok},       {"drivers_bad", s.drivers_bad},
                            {"perf_overlay", s.perf_overlay},   {"perf_meters", s.perf_meters}, {"perf_pinned", s.perf_pinned},
                            {"perf_x", s.perf_x},                 {"perf_y", s.perf_y},
                            {"shadows", s.shadows},
                            {"depth_of_field", s.depth_of_field}, {"crowd_density", s.crowd_density}, {"film_grain", s.film_grain},
                            {"quality_tier", s.quality_tier},       {"tier_defaults_applied", s.tier_defaults_applied},
                            {"low30_applied", s.low30_applied},     {"true_native", s.true_native},     {"settings_version", s.settings_version}};
  std::error_code ec;
  fs::create_directories(p.parent_path(), ec);
  const fs::path tmp = p.string() + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << j.dump(2);
    if (!f) return false;
  }
  fs::rename(tmp, p, ec);
  return !ec;
}

// The ids in "3,5" (dlc_catalog.h ParseIdList does the same for the game; this copy keeps the header free of it).
inline std::vector<int> ParseIds(const std::string& list) {
  std::vector<int> ids;
  std::stringstream ss(list);
  for (std::string t; std::getline(ss, t, ',');)
    if (!t.empty() && t.find_first_not_of("0123456789") == std::string::npos && t.size() < 6) ids.push_back(std::stoi(t));
  return ids;
}
inline std::string JoinIds(const std::vector<int>& ids) {
  std::string out;
  for (int id : ids) out += (out.empty() ? "" : ",") + std::to_string(id);
  return out;
}

// What the game gets besides the settings.
struct LaunchContext {
  std::string game_path;  // --game_data_root: a path, or kGameFdToken (the game's activity opens game_uri itself)
  std::string dlc_dir;    // the DLC folder (<files>/dlc); empty = none
  std::string mods_dir;   // Session 98: <files>/mods (the Superstar Importer's pack); empty = none
  std::string music_dir;  // Lane 286: <files>/mods when USE MY MUSIC has something to play (a song or a theme); empty = none
  bool music_themes = false;  // Lane 286: at least one wrestler has a theme of his own (--wwe2k14_entrance_music)
  int screen_w = 0, screen_h = 0;  // the screen in landscape (for "fill the screen")
  int wm30 = -1;          // a 30 Years of WrestleMania match to jump into (this launch only)
  std::string driver_trial;  // Session 72: the trial file for a custom driver (the game deletes it once running)
  // Session 72 part 8: an imported driver - its library's file name and its folder (with a trailing /).
  std::string driver_library, driver_dir;
  // Session 95 (LADDER): the SAFE MODE step in force (<files>/rung.txt, ladder.h); 0 = normal. Steps 1-2 are arguments only (not in the precompile key).
  int rung = 0;
  std::string boot_trial;  // Session 95 (LADDER): a file the game removes after 600 frames (or on the player's quit); left behind = it never got going
  std::string indonesian_strings;  // the translation file (<files>/indonesian_strings.bin); empty = none
  // S172: this phone's GPU name (CHECK THIS PHONE's reading, cached by the
  // launcher; empty = not read yet) and its total RAM in MB (0 = unknown),
  // for the crowd guard in GameArgs. The game's renderer applies the same
  // guard on the device as it started, so an empty name here only misses
  // the early flag and the density cap, never the compute fallback.
  std::string gpu_name;
  uint64_t ram_mb = 0;
};
// Replaced by GameActivity with /proc/self/fd/N for the file it opened from game_uri (the open file stays with the
// game's process; the launcher's process cannot hand it over).
inline constexpr const char* kGameFdToken = "@GAME_FD@";

// What the scene is drawn at (0 = the copies' whole size). GameArgs and the precompile key both use it.
// v0.6.0 (RENDER SCALE): a slider override wins over the resolution row, so a slider change is in the precompile
// key too (it flows through here) and the next PLAY prepares shaders once.
inline int EffectiveDrawHeight(const Settings& s) {
  if (s.render_percent != 0) return RenderDrawHeight(s.render_percent);
  const Resolution& r = kResolutions[std::clamp(s.resolution, 0, kResolutionCount - 1)];
  return r.draw_height;
}

// Session 95 (LADDER): SAFE MODE steps 2 and up lower these settings for this launch only (the saved settings stay): shadows off, crowd 30%, 30 FPS.
// None of them is in PrecompileKey, so no step 1-2 launch starts a precompile. There is no step 3 since Session 95 (it only turned reduced precision off).
inline Settings ApplyRung(Settings s, int rung) {
  if (rung >= 2) {
    s.shadows = false;
    s.crowd_density = std::min(s.crowd_density, 30);
    s.frame_rate = 3;
    s.fps_lock = 30;  // v0.6.0 (FPS LOCK): SAFE MODE forces 30, as it already forced frame_rate 3 (ResolveStep does the same)
  }
  return s;
}

inline std::vector<std::string> GameArgs(const Settings& saved, const LaunchContext& c) {
  const Settings s = ApplyRung(saved, c.rung);
  std::vector<std::string> f;
  if (c.rung >= 1) {  // Session 95 (LADDER): the SDK's plain mode (gpu_quirks_apply.cpp) and one pipeline worker
    f.push_back("--gpu_plain_mode=on");
    f.push_back("--gpu_native_pipeline_workers=1");
  }
  if (!c.game_path.empty()) f.push_back("--game_data_root=" + c.game_path);
  // Graphics (gfx_settings.h GraphicsFlags with the NATIVE renderer, no upscaler, the phone's choices).
  const Resolution& r = kResolutions[std::clamp(s.resolution, 0, kResolutionCount - 1)];
  // Session 93: the quality tier (every phone is a phone: AUTO = LOW). Session 95: the tier changes no flag here; LOW's starting
  // crowd (70%) is written into the slider (ApplyLowStart), and the resolution is left alone (the default is 720p, 1080P a hand pick).
  // (gfx_settings.h ResolveQualityTier for a phone: LOW unless STANDARD is chosen; that header is not included here.)
  const bool low = s.quality_tier != 2;
  f.push_back(std::string("--wwe2k14_quality_note=") +
              (low ? (s.quality_tier == 1 ? "LOW_chosen" : "LOW_auto_phone") : "STANDARD_chosen"));
  if (s.render_percent != 0) {
    // v0.6.0 (RENDER SCALE): the slider's override. The scale is the smallest that covers the percent (1..4; 3 and 4
    // are new here: the launcher used to pass 1 or 2 only), and the draw height is the slider's even height.
    f.push_back("--resolution_scale=" + std::to_string(RenderScaleForPercent(s.render_percent)));
    f.push_back("--gpu_native_truth_draw_height=" + std::to_string(EffectiveDrawHeight(s)));
  } else {
    if (r.resolution == 1) f.push_back("--resolution_scale=2");  // the Android build defaults to 1 (720p)
    const int draw_height = EffectiveDrawHeight(s);
    if (draw_height) f.push_back("--gpu_native_truth_draw_height=" + std::to_string(draw_height));
  }
  if (s.sgsr) f.push_back("--present_effect=sgsr");
  // Session 85: the PC launcher's SHADOWS / CROWD DENSITY / DEPTH OF FIELD (flags only when not the default).
  if (!s.shadows) f.push_back("--gpu_dynamic_shadows=false");
  // Session 100 (Jarrod 2026-11-11 09:3x: "Half rate absolutely should be turned on by default for phones"): LOW (every phone's AUTO) draws
  // the dynamic shadow maps every other frame (the new renderer's binder, settings parity S12); STANDARD keeps them every frame.
  // Session 102 (Jarrod 2026-11-14 19:5x: "a default for everyone, not just LOW"): every tier with shadows on.
  else f.push_back("--gpu_shadow_half_rate=true");
  if (!s.depth_of_field) f.push_back("--gpu_depth_of_field=false");
  if (!s.film_grain) f.push_back("--wwe2k14_film_grain=false");  // Session 100 settings parity S3
  int crowd_pct = (std::clamp(s.crowd_density, 0, 100) + 5) / 10 * 10;  // (Session 95: the slider as it is; LOW's 70% is written into it, ApplyLowStart)
  // S172: the crowd guard (crowd_gpu_guard.h). Two separate levers: the
  // weak Mali class gets no crowd compute at all (the flag here, and the
  // renderer refuses again on the device as it started, driver or not),
  // and its launch crowd is capped - 30% for that class, 50% for the
  // 4 GB RAM class - because crowd size is load and memory on its own.
  // The cap is this launch's flag only: the saved slider is never
  // rewritten, and the in-game panel can still raise the density live.
  // The launcher does not know the driver's Vulkan version, so it passes
  // 0, 0 and the old-driver rule stays the renderer's.
  const wwe2k14::crowd_guard::Verdict guard =
      wwe2k14::crowd_guard::Decide(c.gpu_name, 0, 0, c.ram_mb);
  if (!guard.crowd_gpu_allowed) f.push_back("--wwe2k14_crowd_gpu=false");
  crowd_pct = wwe2k14::crowd_guard::EffectiveDensity(crowd_pct, guard);
  if (const int crowd = crowd_pct; crowd < 100)
    f.push_back("--gpu_scene_crowd_density=" + std::to_string(crowd));
  // Session 90: TRUE NATIVE (the PC launcher's Advanced toggle; off = no flag).
  if (s.true_native) f.push_back("--wwe2k14_d3d_owned=true");
  // Session 93 (Jarrod, 2026-11-06 07:xx, after testing on his phone: "tested well ... I did see performance increases ...
  // remove the toggle and keep these changes as just straight up the default"): the phone defaults - BC1 -> ASTC textures
  // (only on GPUs without BC), [mediump colour maths: removed after v0.3.0], display-timed presents, the thermal
  // step-down (with DYNAMIC RES), the TRUE NATIVE pace gate (only under TRUE NATIVE).
  f.push_back("--vulkan_texture_transcode=true");
  // Session 95 (PLAIN): present_display_timing and the pace gate are no longer passed here: a command-line value outranks the SDK's
  // plain mode (gpu_plain_mode), which has to be able to turn both off on an unknown GPU. They are Android defaults in
  // src/android_pace.h (Apply), same values as before.
  f.push_back("--wwe2k14_android_thermal=true");
  // Session 73: Fast shaders off for now (on Jarrod's Adreno 830 the title and the match went black, only the ring's
  // banner left: half precision breaks values the PC's driver never runs at 16 bits). The setting stays, unused.
  // Session 73 (static in the background with fill-the-screen, Jarrod's phone only): truth passes keep colour with
  // LOAD_OP_NONE (gpu_native_truth_color_none, part 3) were off on phones while it was the suspect - areas a frame does
  // not redraw (fill-the-screen's sides) showed noise. Session 80: its bug found and fixed (one-draw passes were given
  // LOAD_OP_NONE / STORE_OP_NONE); phone run 164 with it on showed no white patches or flashes (Jarrod: "you can rebuild
  // the APK safely with it on") - no longer passed here: the game's own Android default (on) applies.
  // Session 73 (a 221 ms frame between Jarrod's two entrances, during ~5,500 failed pool-size probes - 357 MB asked
  // for in a 3.5 MB range - each a search of the physical heap's 131,072 pages on a phone CPU): Session 15's fast-fail
  // for requests bigger than their whole range (the same result, no search; its checks passed then).
  f.push_back("--wwe2k14_phys_alloc_fast_fail=true");
  // Session 73, b77: GPU busy work through loads, so each entrance does not start at the lowest GPU clock.
  f.push_back("--wwe2k14_gpu_keep_warm=true");
  // Session 95 (Lane E): the character read-back window follows the load, with the 300 frames as a floor (it can only get longer; src/create_readback.h). Also widens load_pipeline_wait.h InCharacterWindow. Savage on a phone.
  f.push_back("--wwe2k14_readback_char_window_by_load=true");
  // v0.6.0 (FPS LOCK): the step rate comes from the lock when set, else from FRAME RATE (ResolveStep, presets.h). The lock is the
  // game's step rate, not a pump cap: the live game has no FramePump (rplay only) — the host paces the pictures from this flag
  // (host_start.cpp BuildOptions: at 30 the game keeps its 60 updates and the host draws one picture per two vblanks; at 120
  // it draws halfway pictures when the panel can show them). A 30 lock also keeps the 30 fps entrances and the direct texture
  // loads of the 30 mode, as frame_rate 3 did.
  const StepFlags step = ResolveStep(s.frame_rate, s.fps_lock, c.rung);
  if (!step.entrance_60fps) f.push_back("--wwe2k14_entrance_60fps=false");
  if (step.step_hz == 30) {  // gfx_settings.h GraphicsFlags frame_rate 3: the game's own 30 fps mode, entrances keep their stock 30
    f.push_back("--wwe2k14_step_hz=30");
    f.push_back("--wwe2k14_step_hz_entrance=" + std::to_string(step.step_hz_entrance));
    if (step.texture_direct_unscaled) f.push_back("--vulkan_texture_load_direct_unscaled=true");
  }
  // Session 95 (F6): the decoupled 120 (gpu_d3d_decouple=9, word 0) is NOT mapped here: on phones it needs F3 (one frame boundary a tick, the pace gate) and the Adreno 830 multiview
  // check, neither built yet. FRAME RATE 2 stays 120 game steps a second.
  if (step.step_hz == 120) {  // Session 94 (gfx_settings.h GraphicsFlags frame_rate 2 with 120 steps a second)
    f.push_back("--wwe2k14_step_hz=120");
    f.push_back("--wwe2k14_step_hz_entrance=" + std::to_string(step.step_hz_entrance));
    if (step.step_vblank) f.push_back("--wwe2k14_step_vblank=true");
    f.push_back("--vulkan_allow_present_mode_immediate=false");  // mailbox: every frame shown, no tearing
  }
  if (s.texture_filter == 1 || s.texture_filter == 2)
    f.push_back(std::string("--wwe2k14_texture_filter=") + (s.texture_filter == 2 ? "16" : "8"));
  // Fill the screen: the phone's own shape (src\ultrawide.h takes W:H).
  if (s.aspect == 1 && c.screen_w > 0 && c.screen_h > 0)
    f.push_back("--wwe2k14_aspect=" + std::to_string(std::max(c.screen_w, c.screen_h)) + ":" +
                std::to_string(std::min(c.screen_w, c.screen_h)));
  if (s.language > 0) f.push_back("--user_language=" + std::to_string(s.language));
  // The Indonesian translation file (IndonesianPayloadPath in mobile_main.cpp): the game reads its Indonesian
  // from this host path, so the game files stay untouched and a disc image works too.
  if (!c.indonesian_strings.empty()) f.push_back("--wwe2k14_indonesian_strings=" + c.indonesian_strings);
  // Session 73's dynamic resolution (src\dynamic_res.h): a step smaller while the phone cannot keep up.
  // Restored in v0.6.2 at the player's request: Session 100 removed it (Jarrod 2026-11-11: "should be removed"),
  // but the GPU stretches in the match logs get no relief without it. On = the flag, off = not sent (the game's default is off).
  if (s.dynamic_res) f.push_back("--wwe2k14_dynamic_res=true");
  // Session 112: the battery-temperature limit, only when it differs from the default (and only with
  // dynamic resolution on - without it the controller never runs, so the limit means nothing).
  if (s.dynamic_res && s.battery_temp_limit_c != 42)
    f.push_back("--wwe2k14_dynamic_res_battery_temp_c=" + std::to_string(s.battery_temp_limit_c));
  // CHEATS tab (src/cheats_tick.h): the toggles as flags, so a toggle picked last run is already on when the game starts.
  if (s.cheat_inf_finisher) f.push_back("--wwe2k14_cheat_inf_finisher=true");
  if (s.cheat_inf_signature) f.push_back("--wwe2k14_cheat_inf_signature=true");
  if (s.cheat_cpu_passive) f.push_back("--wwe2k14_cheat_cpu_passive=true");
  if (s.cheat_omg_ring) f.push_back("--wwe2k14_cheat_omg_ring=true");
  if (s.cheat_auto_reverse) f.push_back("--wwe2k14_cheat_auto_reverse=true");
  if (s.perf_overlay) f.push_back("--wwe2k14_perf_overlay=" + std::to_string(s.perf_overlay));  // Session 80
  // The bar's meters, pin and position (src\perf_overlay.h): only what differs from the defaults is sent.
  if (s.perf_meters != 511) f.push_back("--wwe2k14_perf_meters=" + std::to_string(s.perf_meters));
  if (!s.perf_pinned) f.push_back("--wwe2k14_perf_pinned=0");
  if (s.perf_x >= 0 && s.perf_y >= 0) {
    f.push_back("--wwe2k14_perf_x=" + std::to_string(s.perf_x));
    f.push_back("--wwe2k14_perf_y=" + std::to_string(s.perf_y));
  }
  // DLC (launcher_core.h DlcFlags).
  if (s.dlc && !c.dlc_dir.empty()) {
    f.push_back("--wwe2k14_dlc=true");
    f.push_back("--wwe2k14_dlc_dir=" + c.dlc_dir);
    const std::string off = JoinIds(ParseIds(s.dlc_off));
    if (!off.empty()) f.push_back("--wwe2k14_dlc_off=" + off);
  }
  // Session 98 (Superstar Importer): USE MY SUPERSTARS (the game side, the flag's cvar and reading <mods>/superstars, is the importer core's)
  if (s.superstars && !c.mods_dir.empty()) {
    f.push_back("--wwe2k14_mods_superstars=true");
    f.push_back("--wwe2k14_mods_dir=" + c.mods_dir);
  }
  // Lane 286 (custom music on the phone; the PC launcher's mapping, launcher_core.h): the mods device, the folder (once), and the
  // theme switch only when a wrestler has a theme of his own. The new songs need only the first two.
  if (s.music && !c.music_dir.empty()) {
    f.push_back("--wwe2k14_mods=true");
    if (!(s.superstars && !c.mods_dir.empty())) f.push_back("--wwe2k14_mods_dir=" + c.music_dir);
    // Lane 297 (B1): the phone plays custom songs through the lane 288 player (mixed into the game's audio); explicit even when its default flips.
    f.push_back("--wwe2k14_music_mix_into_game=true");
    if (c.music_themes) f.push_back("--wwe2k14_entrance_music=true");
  }
  if (s.permanent_blood) f.push_back("--wwe2k14_mods_permanent_blood=true");  // S111: a mod (off: not sent, the game's default is off), as launcher_core.h
  f.push_back(std::string("--wwe2k14_ramp_camera=") + (s.ramp_camera ? "true" : "false"));  // S111: explicit both ways, as launcher_core.h
  if (!s.menu_touch) f.push_back("--wwe2k14_menu_touch=false");  // S114 PADVIS: MENU TOUCH off (on: not sent, the game's default is on)
  f.push_back(launcher::LogoSlotsFlag(s.logo_slots));  // S113 LOGOSLOTS-F: always the explicit count (launcher_core.h DlcFlags)
  if (c.wm30 >= 0) {
    f.push_back("--wwe2k14_wm30=" + std::to_string(c.wm30));
    f.push_back("--wwe2k14_wm30_direct=true");  // Session 103 (Jarrod): the menu-free start is the launcher's route (src\wm30_boot.h)
  }
  // Session 72: a custom Vulkan driver (src\android_driver.h; GameActivity adds the library folder).
  // Part 8: an imported one from its own folder (the hooks stay in the library folder).
  if (!c.driver_dir.empty() && !c.driver_library.empty()) {
    f.push_back("--wwe2k14_android_driver=" + c.driver_library);
    f.push_back("--wwe2k14_android_driver_dir=" + c.driver_dir);
  } else if (!s.driver.empty() && s.driver.rfind(kUserDriverPrefix, 0) != 0) {
    f.push_back("--wwe2k14_android_driver=" + s.driver);
  }
  if (!s.driver.empty() && !c.driver_trial.empty()) f.push_back("--wwe2k14_android_driver_trial=" + c.driver_trial);
  if (!c.boot_trial.empty()) f.push_back("--wwe2k14_boot_trial=" + c.boot_trial);
  // The launcher's choices are the whole picture (launcher_core.h: the game must not apply a settings file on top).
  f.push_back("--wwe2k14_use_launcher_settings=false");
  return f;
}

// Session 93 (M6 step 2, the shader translation store; docs\native\d3d\S92_M6_DESIGN.md): the shader precompile only
// exists for TRUE NATIVE (the store is on under it, src\d3d_owned.h). The PC launcher's PrecompileKey, for the phone: the stamp
// (<files>/precompile_stamp.txt) holds this key after a precompile that finished, and the next PLAY runs the precompile again
// only when the key differs: a new app version (the GPU module's hash is the store's version and the shader list may have
// grown), another system build (the Vulkan driver), another GPU driver choice, and the settings that change the translator's
// configuration or the shaders' variants (the draw scale, TRUE NATIVE, FAST SHADERS,
// the texture filter). Everything else (touch, sound, crowd, shadows, ...) leaves the store valid.
inline bool WantsPrecompile(const Settings& s) { return s.true_native; }
inline std::string PrecompileKey(const Settings& s, const std::string& version, const std::string& device) {
  const Resolution& r = kResolutions[std::clamp(s.resolution, 0, kResolutionCount - 1)];
  return "app " + version + "; device " + device + "; driver " + s.driver + "; resolution " + std::to_string(r.resolution) +
         " draw_height " + std::to_string(EffectiveDrawHeight(s)) +
         " true_native " + std::to_string(int(s.true_native)) + " s93_phone_defaults 1 s95_phone_input 1" +  // (s95: the attribute forms join the store only in a precompile with vertex input on)
         " fast_shaders " + std::to_string(int(s.fast_shaders)) + " texture_filter " + std::to_string(s.texture_filter) +
         " mediump 0";  // (Session 95: full precision for every phone; was the default's empty suffix, so stores rebuild once)
}

}  // namespace mlauncher
