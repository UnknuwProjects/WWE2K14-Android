// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 - the in-game settings panel (v0.6.0).
//
// A Dear ImGui dialog on the game's own overlay (the perf overlay / check banner pattern: a rex::ui::ImGuiDialog
// installed from wwe2k14_app.h::OnCreateDialogs), opened by the gear button in the Java overlay layer
// (TouchOverlay.java's GearButton, top right). It looks like the game itself, not like a generic settings screen:
// near-black plates (#0D0D0D), WWE red rules (#EB0A05 top and bottom of the header, #CB0100 for the selected row),
// gold (#F0A100) for the render-scale fill, white bold all-caps headers with the game's 1 px black drop shadow,
// and nothing rounded, beveled, or elevated (work/ui-design-language.md).
//
// The panel writes through to the launcher's store, launcher_settings.json — the same file the phone launcher
// reads and writes (mobile_settings.h). The launcher's flags win at launch (--wwe2k14_use_launcher_settings=false),
// so writing to the game's own settings file instead would be silently discarded at the next launch. Every change
// is saved at once, the launcher's way (no Apply step); what the change needs is written next to it:
//
//   APPLIES AT ONCE     texture filtering (the SDK's anisotropic_override is read per draw) and the
//     performance overlay in GRAPHICS (the bar over the game: mode, meters, pin; read every present).
//   APPLIES AFTER RESTART  everything else, including the render-scale slider (which also triggers the
//     "Preparing shaders" precompile before the next PLAY, since the draw scale is in the precompile key).
//
// The RESTART button quits to the launcher with an extra asking it to come back; the launcher writes a one-shot
// restart_play.txt marker and auto-PLAYs once at its start (ResumeAfterRestart in mobile_main.cpp, deleted before
// it arms, so a refused PLAY can never loop) — see GameActivity.java / LauncherActivity.java.
//
// Touch, while the panel is open: the Java pad hides (TouchOverlay polls nativePanelOpen, the music-picker
// contract), the menu touch is switched off for the panel's lifetime (touch_state::Enabled) so a finger reaches
// the panel as the synthetic mouse instead of the guest menu behind it, and the pad gate (input_script.h's
// g_picker_pad_filter, the picker's slot) zeroes the controller for the game until the panel closes, with the
// held buttons latched until they are let go. The gear itself stays visible and tappable while the panel is open:
// it is the close control.
//
// Registration (one line, in wwe2k14_app.h::OnCreateDialogs, beside perf_overlay::Install):
//   wwe2k14::ingame_panel::Install(drawer,
//       [this](std::function<void()> f) { app_context().CallInUIThreadDeferred(std::move(f)); });
// The panel is always installed; when closed its OnDraw returns at once, so it costs nothing per present beyond
// the paint the inspector and the check banner already cause (HasDialogs is a plain "any dialog installed").
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <string>
#include <vector>

#include "../gfx_settings.h"  // the settings file's text reads/writes (GetInt / SetInt / WriteJson)
#include "../input_script.h"  // g_picker_pad_filter: the pad gate's slot (the music picker's, lane 291)
#include "../renderer_scene/sampler_table.h"  // g_aniso_override: the live texture-filter path
#include "../touch_state.h"  // MenuTouchLive's switch, flipped while the panel is open

#if defined(__ANDROID__)
#include <jni.h>
#endif

namespace wwe2k14::ingame_panel {

// The render-scale slider's mapping. Twin of mlauncher::RenderDrawHeight / RenderScaleForPercent /
// RenderPercentFromDrawHeight / ClampRenderPercent in launcher_mobile/mobile_settings.h; keep the two in step
// (the launcher worker mirrors this contract). 100% = 720 lines (the game's native 1280x720 render), 50% = 360
// lines (the host's floor), 400% = 2880 lines (the host's ceiling), steps of 5%. One step is 64x36 px at 16:9,
// 80x36 px on a 1080x2400 phone in fill mode.
inline int RenderDrawHeight(int percent) {
  const int p = std::clamp(percent, 50, 400);
  int h = (720 * p + 50) / 100;  // round(720 * pct / 100)
  if (h & 1) ++h;                // even: the half- / quarter-resolution passes never see an odd size
  return std::clamp(h, 360, 2880);
}
inline int RenderScaleForPercent(int percent) { return std::clamp((std::clamp(percent, 50, 400) + 99) / 100, 1, 4); }
inline int RenderPercentFromDrawHeight(int draw_height) { return (100 * draw_height + 360) / 720; }
inline int ClampRenderPercent(int v) {
  if (v <= 0) return 0;
  if (v < 50) return 50;
  if (v > 400) return 400;
  return ((v + 2) / 5) * 5;
}

// The gear button (TouchOverlay.java) and the restart poll (GameActivity.java) talk to the panel through these.
inline std::atomic<bool> g_open{false};
inline std::atomic<bool> g_restart_requested{false};
inline bool PanelIsOpen() { return g_open.load(std::memory_order_acquire); }
inline void RequestToggle() {
  g_open.store(!g_open.load(std::memory_order_relaxed), std::memory_order_release);
}

// Every setting the panel can change, in the launcher's terms (mobile_settings.h's Settings, same defaults).
// quality_tier is the AUTO / LOW / STANDARD tier, not a preset bundle; logo_slots has no row by design.
struct Values {
  int quality_tier = 0;
  int resolution = 3;  // index into kPanelResolutions (720P)
  int render_percent = 0;  // 0 = follow the resolution row; else 50..400 in steps of 5
  int frame_rate = 1;
  int fps_lock = 0;  // 0 off, else 30 / 60 / 120
  int texture_filter = 0;  // 0 standard, 1 8x, 2 16x
  int aspect = 0;          // 0 16:9, 1 fill the screen
  bool sgsr = true;
  bool shadows = true;
  bool depth_of_field = true;
  bool film_grain = true;
  int crowd_density = 100;
  int language = 0;  // kPanelLanguages id; 0 = automatic
  std::string driver;  // "" = the phone's own driver, else a bundled file or "user:<folder>"
  int touch_mode = 0;  // 0 automatic, 1 always, 2 off
  int touch_size = 100;
  int touch_opacity = 70;
  bool touch_vibrate = false;
  bool menu_touch = true;
  int perf_overlay = 0;  // 0 off, 1 light, 2 verbose
  int perf_meters = 511;  // one bit per meter (gfx_settings.h kPerfMeter*); 511 = all nine on
  bool perf_pinned = true;  // the bar pinned (no touch at all) or draggable
  bool dlc = true;
  bool superstars = false;
  bool music = false;
  bool permanent_blood = false;
};

// The launcher's tables, mirrored (mobile_settings.h / presets.h). The panel keeps its own copies because the
// game cannot include the launcher's header (it pulls in the JSON library and the launcher's platform layer).
struct PanelResolution {
  const char* name;
  int resolution, draw_height;
};
inline constexpr PanelResolution kPanelResolutions[] = {
    {"360P", 0, 360}, {"480P", 0, 480}, {"540P", 0, 540}, {"720P", 0, 0}, {"1080P", 1, 1080}};
inline constexpr int kPanelResolutionCount = int(std::size(kPanelResolutions));
inline constexpr int kPanelDefaultResolution = 3;  // 720P

struct PanelPreset {
  const char* name;
  const char* note;
  int resolution, draw_height, texture_filter;
  bool shadows, depth_of_field, film_grain;
  int crowd_density, frame_rate, fps_lock;
  bool sgsr;
};
inline constexpr PanelPreset kPanelPresets[] = {
    {"LOW", "For weaker phones: the lightest settings, locked to 30 FPS.", 0, 480, 0, false, false, false, 50, 3, 30, true},
    {"MEDIUM", "The usual look: 720p, all effects on, locked to 60 FPS.", 0, 0, 0, true, true, true, 100, 1, 60, true},
    {"HIGH", "For stronger phones: 1080p, 8x filtering, locked to 60 FPS.", 1, 1080, 1, true, true, true, 100, 1, 60, true},
};
inline constexpr int kPanelPresetCount = int(std::size(kPanelPresets));

struct PanelLanguage {
  const char* name;
  int id;
};
inline constexpr PanelLanguage kPanelLanguages[] = {{"AUTOMATIC", 0}, {"ENGLISH", 1}, {"GERMAN", 3},
                                                    {"FRENCH", 4},    {"SPANISH", 5}, {"ITALIAN", 6},
                                                    {"INDONESIAN", 16}};

struct PanelFrameRate {
  const char* name;
  const char* note;
  int value;
};
inline constexpr PanelFrameRate kPanelFrameRates[] = {
    {"STANDARD", "60 fps matches, 30 fps entrances", 0},
    {"60FPS ENTRANCES", "60 fps everywhere", 1},
    {"120FPS", "For stronger phones: the game runs at 120 fps while keeping real-time speed", 2},
    {"30FPS (EXPERIMENTAL)", "For weaker phones: 30 fps everywhere, matches included", 3}};

struct PanelFpsLock {
  const char* name;
  const char* note;
  int value;
};
inline constexpr PanelFpsLock kPanelFpsLocks[] = {
    {"OFF", "No lock: FRAME RATE decides.", 0},
    {"30 FPS", "Steadiest on a weak phone: 30 pictures a second.", 30},
    {"60 FPS", "The usual 60.", 60},
    {"120 FPS", "For 120 Hz screens: 120 pictures a second.", 120},
};

// The bundled drivers the launcher offers (mobile_settings.h kDrivers). Imported (user:) drivers are shown, not
// switched, here: their folders live in the app's internal storage and are picked in the launcher.
struct PanelDriver {
  const char* file;
  const char* name;
  const char* note;
};
inline constexpr PanelDriver kPanelDrivers[] = {
    {"libvulkan_freedreno.so", "TURNIP (Mesa 26.2.5)",
     "Snapdragon phones: Adreno 6xx, 7xx and 8xx."},
    {"libvulkan_panfrost.so", "PANVK (Mesa 27, experimental)",
     "Exynos, MediaTek and Tensor phones with a Mali GPU (G52 to G720), Android 12 or newer."},
};

inline int PanelResolutionIndex(int resolution, int draw_height) {
  for (int i = 0; i < kPanelResolutionCount; ++i)
    if (kPanelResolutions[i].resolution == resolution && kPanelResolutions[i].draw_height == draw_height) return i;
  return kPanelDefaultResolution;
}

// What the scene is drawn at for these values (0 = the copies' whole size): the slider's override wins over the
// resolution row, the same rule as mlauncher::EffectiveDrawHeight.
inline int EffectiveDrawHeight(const Values& v) {
  if (v.render_percent != 0) return RenderDrawHeight(v.render_percent);
  return kPanelResolutions[std::clamp(v.resolution, 0, kPanelResolutionCount - 1)].draw_height;
}

// The preset these values match, or -1 (tweaked: the row shows CUSTOM). A slider override never matches.
inline int PresetMatch(const Values& v) {
  for (int i = 0; i < kPanelPresetCount; ++i) {
    const PanelPreset& p = kPanelPresets[i];
    if (v.resolution == PanelResolutionIndex(p.resolution, p.draw_height) && v.render_percent == 0 &&
        v.texture_filter == p.texture_filter && v.shadows == p.shadows && v.depth_of_field == p.depth_of_field &&
        v.film_grain == p.film_grain && v.crowd_density == p.crowd_density && v.frame_rate == p.frame_rate &&
        v.fps_lock == p.fps_lock && v.sgsr == p.sgsr)
      return i;
  }
  return -1;
}

// LOW shows 30 and 60 only (presets.h FpsLockShown); the other presets, and CUSTOM, show all four.
inline bool FpsLockShown(int preset_index, int lock_value) {
  if (preset_index == 0) return lock_value == 30 || lock_value == 60;
  return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The launcher's store, from the game process.
//
// launcher_settings.json lives in the WWE 2K14 folder (GameActivity sets WWE2K14_FILES_DIR to it before SDL
// starts; the launcher's FilesDir is the same folder since the storage move). A --wwe2k14_settings_file flag
// (tests, dev builds) wins when set. The file is edited by text splice (gfxs::SetInt / SetString, the game's own
// menu's way), so a save keeps every key the panel does not own — including keys the launcher adds later.
inline std::filesystem::path LauncherSettingsPath() {
  // One shared helper (gfx_settings.h): the flag wins, then WWE2K14_FILES_DIR, then the default path.
  return gfxs::LauncherSettingsPath(rex::cvar::GetFlagByName("wwe2k14_settings_file"));
}

// Sets (or adds) a boolean key in the JSON text, leaving the rest as it was (gfxs::SetInt's shape; the launcher
// reads booleans as true/false, never 0/1, so an integer write would read back as the default).
inline std::string SetBoolJson(std::string json, const char* key, bool value) {
  const std::regex re(std::string("(\"") + key + "\"\\s*:\\s*)(true|false)");
  std::smatch m;
  if (std::regex_search(json, m, re))
    return json.substr(0, size_t(m.position(2))) + (value ? "true" : "false") + json.substr(size_t(m.position(2) + m.length(2)));
  const size_t brace = json.find('{');
  const std::string entry = std::string("\"") + key + "\": " + (value ? "true" : "false");
  if (brace == std::string::npos) return "{\n  " + entry + "\n}\n";
  const size_t next = json.find_first_not_of(" \t\r\n", brace + 1);
  const bool empty_object = next == std::string::npos || json[next] == '}';
  return json.substr(0, brace + 1) + "\n  " + entry + (empty_object ? "" : ",") + json.substr(brace + 1);
}

inline bool SaveInt(const char* key, int value) {
  const std::filesystem::path path = LauncherSettingsPath();
  return gfxs::WriteJson(path, gfxs::SetInt(gfxs::ReadFile(path), key, value));
}
inline bool SaveBool(const char* key, bool value) {
  const std::filesystem::path path = LauncherSettingsPath();
  return gfxs::WriteJson(path, SetBoolJson(gfxs::ReadFile(path), key, value));
}
inline bool SaveString(const char* key, const std::string& value) {
  const std::filesystem::path path = LauncherSettingsPath();
  return gfxs::WriteJson(path, gfxs::SetString(gfxs::ReadFile(path), key, value));
}

// Reads the launcher's file into the values (a missing key keeps the default). The resolution row is the stored
// (resolution, draw_height) pair, the way the launcher saves it; render_percent is the slider's own key.
inline void Load(Values& v) {
  const std::string json = gfxs::ReadFile(LauncherSettingsPath());
  int resolution = 0, draw_height = 0, n = 0;
  bool b = false;
  std::string s;
  if (gfxs::GetInt(json, "resolution", resolution) && gfxs::GetInt(json, "draw_height", draw_height))
    v.resolution = PanelResolutionIndex(resolution, draw_height);
  if (gfxs::GetInt(json, "render_percent", n)) v.render_percent = ClampRenderPercent(n);
  if (gfxs::GetInt(json, "quality_tier", n)) v.quality_tier = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "frame_rate", n)) v.frame_rate = std::clamp(n, 0, 3);
  if (gfxs::GetInt(json, "fps_lock", n)) v.fps_lock = (n == 30 || n == 60 || n == 120) ? n : 0;
  if (gfxs::GetInt(json, "texture_filter", n)) v.texture_filter = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "aspect", n)) v.aspect = std::clamp(n, 0, 1);
  if (gfxs::GetBool(json, "sgsr", b)) v.sgsr = b;
  if (gfxs::GetBool(json, "shadows", b)) v.shadows = b;
  if (gfxs::GetBool(json, "depth_of_field", b)) v.depth_of_field = b;
  if (gfxs::GetBool(json, "film_grain", b)) v.film_grain = b;
  if (gfxs::GetInt(json, "crowd_density", n)) v.crowd_density = (std::clamp(n, 0, 100) + 5) / 10 * 10;
  if (gfxs::GetInt(json, "language", n)) v.language = n;
  if (gfxs::GetString(json, "driver", s)) v.driver = s;
  if (gfxs::GetInt(json, "touch_mode", n)) v.touch_mode = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "touch_size", n)) v.touch_size = std::clamp(n, 60, 150);
  if (gfxs::GetInt(json, "touch_opacity", n)) v.touch_opacity = std::clamp(n, 20, 100);
  if (gfxs::GetBool(json, "touch_vibrate", b)) v.touch_vibrate = b;
  if (gfxs::GetBool(json, "menu_touch", b)) v.menu_touch = b;
  if (gfxs::GetInt(json, "perf_overlay", n)) v.perf_overlay = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "perf_meters", n)) v.perf_meters = std::clamp(n, 0, gfxs::kPerfMetersAll);
  if (gfxs::GetBool(json, "perf_pinned", b)) v.perf_pinned = b;
  if (gfxs::GetBool(json, "dlc", b)) v.dlc = b;
  if (gfxs::GetBool(json, "superstars", b)) v.superstars = b;
  if (gfxs::GetBool(json, "music", b)) v.music = b;
  if (gfxs::GetBool(json, "permanent_blood", b)) v.permanent_blood = b;
}

// The keys one preset writes (the resolution pair, the slider cleared, the tier, the rest of the bundle).
// The tier is part of the pick, the launcher's way (mobile_main.cpp's preset rows): LOW is tier 1, MEDIUM and
// HIGH are tier 2. Without it, a HIGH picked here would still read as AUTO (tier 0) at the next launch, and the
// launcher's start would write LOW's starting crowd (70%) over HIGH's 100% (ApplyLowStart, mobile_main.cpp:224).
inline void SavePreset(const Values& v) {
  const PanelResolution& r = kPanelResolutions[std::clamp(v.resolution, 0, kPanelResolutionCount - 1)];
  SaveInt("resolution", r.resolution);
  SaveInt("draw_height", r.draw_height);
  SaveInt("render_percent", 0);
  SaveInt("quality_tier", v.quality_tier);
  SaveInt("texture_filter", v.texture_filter);
  SaveBool("shadows", v.shadows);
  SaveBool("depth_of_field", v.depth_of_field);
  SaveBool("film_grain", v.film_grain);
  SaveInt("crowd_density", v.crowd_density);
  SaveInt("frame_rate", v.frame_rate);
  SaveInt("fps_lock", v.fps_lock);
  SaveBool("sgsr", v.sgsr);
}
inline void ApplyPreset(Values& v, int preset) {
  const PanelPreset& p = kPanelPresets[std::clamp(preset, 0, kPanelPresetCount - 1)];
  v.resolution = PanelResolutionIndex(p.resolution, p.draw_height);
  v.render_percent = 0;
  v.quality_tier = preset == 0 ? 1 : 2;  // LOW is tier 1, MEDIUM / HIGH are tier 2 (the launcher's rows)
  v.texture_filter = p.texture_filter;
  v.shadows = p.shadows;
  v.depth_of_field = p.depth_of_field;
  v.film_grain = p.film_grain;
  v.crowd_density = p.crowd_density;
  v.frame_rate = p.frame_rate;
  v.fps_lock = p.fps_lock;
  v.sgsr = p.sgsr;
}

// True when a setting that needs a restart differs from what this run started with. Texture filtering
// and the performance overlay are the live ones, so they are the fields left out here.
inline bool RestartDirty(const Values& cur, const Values& opened) {
  return cur.quality_tier != opened.quality_tier || cur.resolution != opened.resolution ||
         cur.render_percent != opened.render_percent || cur.frame_rate != opened.frame_rate ||
         cur.fps_lock != opened.fps_lock || cur.aspect != opened.aspect || cur.sgsr != opened.sgsr ||
         cur.shadows != opened.shadows || cur.depth_of_field != opened.depth_of_field ||
         cur.film_grain != opened.film_grain || cur.crowd_density != opened.crowd_density ||
         cur.language != opened.language || cur.driver != opened.driver || cur.touch_mode != opened.touch_mode ||
         cur.touch_size != opened.touch_size || cur.touch_opacity != opened.touch_opacity ||
         cur.touch_vibrate != opened.touch_vibrate || cur.menu_touch != opened.menu_touch ||
         cur.dlc != opened.dlc || cur.superstars != opened.superstars ||
         cur.music != opened.music || cur.permanent_blood != opened.permanent_blood;
}

// Texture filtering applies at once, the way the game's own GRAPHICS menu does it (gfx_menu.h
// CommitScreenValues): the flag, the SDK's anisotropic_override, and the per-draw atomic that reads it.
inline const char* AnisoForFilter(int f) { return f >= 16 ? "5" : f >= 8 ? "4" : "-1"; }
inline void ApplyTextureFilterLive(int filter) {
  const int x = filter == 2 ? 16 : filter == 1 ? 8 : 0;
  rex::cvar::SetFlagByName("wwe2k14_texture_filter", std::to_string(x));
  rex::cvar::SetFlagByName("anisotropic_override", AnisoForFilter(x));
  rdr_scene::sampler_table::g_aniso_override.store(
      std::atoi(rex::cvar::GetFlagByName("anisotropic_override").c_str()), std::memory_order_relaxed);
}

// The performance overlay applies at once, the way texture filtering does: the flags, read by the
// overlay every present (src\perf_overlay.h), so the bar switches on/off/verbose live.
inline void ApplyOverlayLive(int overlay, int meters, bool pinned) {
  rex::cvar::SetFlagByName("wwe2k14_perf_overlay", std::to_string(overlay));
  rex::cvar::SetFlagByName("wwe2k14_perf_meters", std::to_string(meters));
  rex::cvar::SetFlagByName("wwe2k14_perf_pinned", pinned ? "1" : "0");
}

// The driver this run is using, for the "NOW RUNNING" line (the --wwe2k14_android_driver flag; the file's value
// is what the next run will use, and the two agree unless the launcher changed the file mid-run, which it cannot).
inline std::string RunningDriverName() {
  const std::string file = rex::cvar::GetFlagByName("wwe2k14_android_driver");
  if (file.empty()) return "Your phone's own driver";
  for (const PanelDriver& d : kPanelDrivers)
    if (file == d.file) return d.name;
  const std::string dir = rex::cvar::GetFlagByName("wwe2k14_android_driver_dir");
  if (!dir.empty()) return "Imported driver (" + file + ")";
  return file;
}

// ---------------------------------------------------------------------------------------------------------------
// The panel itself (UI thread only, except the atomics the Java side reads).
// ---------------------------------------------------------------------------------------------------------------
struct State {
  Values cur, opened;  // the draft, and what this run started with (the restart comparison)
  bool was_open = false;
  bool menu_touch_was_on = true;
  bool confirming_restart = false;
  bool gate_installed = false;
  bool gate_draining = false;  // closed, but the gate stays in until what was held is let go (see OnClosed)
  void (*prev_pad_filter)(rex::input::X_INPUT_STATE*) = nullptr;
  int slider_percent = 100;  // the slider's draft: the override, or the row's height as a percent
  // The crowd LOW moved, given back on the way out if untouched (the launcher's low_prev_crowd_, per panel
  // session: the launcher's own copy is also fresh per process, so a restart loses it either way).
  int low_prev_crowd = -1;
  // The pad gate's latches (game thread writes, UI thread reads at the close).
  std::atomic<uint16_t> last_pad_buttons{0};
  std::atomic<bool> stick_held{false};
  std::atomic<uint16_t> close_latch{0};
  std::atomic<bool> close_stick_latch{false};
  // The storage lines, read once per open (cheap reads; the folder does not move mid-run).
  std::string storage_root;
  long long storage_free_mb = -1;
  int storage_saves = -1;
};

inline State& S() {
  static State s;
  return s;
}

inline bool StickDeflected(const rex::input::X_INPUT_STATE* s) {
  auto big = [](int16_t v) { return v > 12000 || v < -12000; };
  return big(int16_t(s->gamepad.thumb_lx)) || big(int16_t(s->gamepad.thumb_ly)) ||
         big(int16_t(s->gamepad.thumb_rx)) || big(int16_t(s->gamepad.thumb_ry));
}

// The pad gate, in the music picker's slot (input_script.h g_picker_pad_filter, run after every other pad
// filter on player 1's reads). While the panel is open the game gets an idle pad: a button pressed to work the
// panel must not also act in the match or the menu behind it. On close, what was held at the close stays hidden
// until it is let go (the picker's release latch, S1), sticks included. The previous filter — the picker's, when
// the panel opened over it — is given back at the close.
inline void PanelPadGate(rex::input::X_INPUT_STATE* s) {
  if (!s) return;
  if (PanelIsOpen()) {
    State& st = S();
    st.last_pad_buttons.store(uint16_t(s->gamepad.buttons), std::memory_order_relaxed);
    st.stick_held.store(StickDeflected(s), std::memory_order_relaxed);
    s->gamepad.buttons = 0;
    s->gamepad.left_trigger = 0;
    s->gamepad.right_trigger = 0;
    s->gamepad.thumb_lx = s->gamepad.thumb_ly = s->gamepad.thumb_rx = s->gamepad.thumb_ry = 0;
    return;
  }
  State& st = S();
  uint16_t latch = st.close_latch.load(std::memory_order_relaxed);
  if (latch) {
    const uint16_t b = uint16_t(s->gamepad.buttons);
    latch = uint16_t(latch & b);
    st.close_latch.store(latch, std::memory_order_relaxed);
    s->gamepad.buttons = uint16_t(b & ~latch);
  }
  if (st.close_stick_latch.load(std::memory_order_relaxed)) {
    if (StickDeflected(s)) {
      s->gamepad.thumb_lx = s->gamepad.thumb_ly = s->gamepad.thumb_rx = s->gamepad.thumb_ry = 0;
    } else {
      st.close_stick_latch.store(false, std::memory_order_relaxed);
    }
  }
}

// Leaving LOW the launcher's way (mobile_main.cpp LeaveLow): the crowd LOW moved is given back if it is
// still LOW's own value (70% start or 50% preset), then the tier changes. Picking LOW itself remembers
// nothing — the remember happens in the preset row, before ApplyPreset overwrites the crowd.
inline void LeaveLow(State& s, int tier) {
  Values& v = s.cur;
  if (v.quality_tier == 1 && s.low_prev_crowd >= 0 && (v.crowd_density == 70 || v.crowd_density == 50)) {
    v.crowd_density = s.low_prev_crowd;
    SaveInt("crowd_density", v.crowd_density);
  }
  s.low_prev_crowd = -1;
  v.quality_tier = tier;
  SaveInt("quality_tier", tier);
}

class Panel final : public rex::ui::ImGuiDialog { public:
  explicit Panel(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    State& s = S();
    const bool open = PanelIsOpen();
    if (open && !s.was_open) OnOpened();
    if (!open && s.was_open) OnClosed();
    s.was_open = open;
    if (!open) {
      // The close latch drained (the game thread emptied it through the gate): hand the pad-gate slot back.
      if (s.gate_draining && s.close_latch.load(std::memory_order_relaxed) == 0 &&
          !s.close_stick_latch.load(std::memory_order_relaxed)) {
        g_picker_pad_filter = s.prev_pad_filter;
        s.gate_installed = false;
        s.gate_draining = false;
      }
      return;
    }
    Draw(io, s);
  }

 private:
  void OnOpened() {
    State& s = S();
    Load(s.cur);
    s.opened = s.cur;
    s.slider_percent = s.cur.render_percent != 0 ? s.cur.render_percent
                                                 : RenderPercentFromDrawHeight(EffectiveDrawHeight(s.cur));
    s.low_prev_crowd = -1;
    s.confirming_restart = false;
    // The touches must reach the panel, not the guest menu behind it: the menu touch is off while the panel is
    // open, so SDL's synthetic mouse copy of a finger is no longer dropped by touch_menu's filter and the finger
    // gesture path (touch_menu_core::Down, live = MenuTouchLive) ignores the gesture. Restored at the close.
    s.menu_touch_was_on = touch_state::Enabled();
    touch_state::SetEnabled(false);
    if (!s.gate_installed) {  // a reopen while the close latch is still draining keeps the installed gate
      s.prev_pad_filter = g_picker_pad_filter;
      g_picker_pad_filter = PanelPadGate;
      s.gate_installed = true;
    }
    s.gate_draining = false;
    // The storage lines for this open.
    const std::filesystem::path root = LauncherSettingsPath().parent_path();
    // u8string() is a std::u8string (char8_t), not a std::string: assigning it
    // to storage_root does not compile on the NDK's libc++ (run #16). Convert
    // the UTF-8 bytes explicitly, the same way render_job.cpp's U8() does.
    const auto u8root = root.u8string();
    s.storage_root = std::string(u8root.begin(), u8root.end());
    std::error_code ec;
    const auto space = std::filesystem::space(root, ec);
    s.storage_free_mb = ec ? -1 : int64_t(space.available / (1024 * 1024));
    s.storage_saves = -1;
    const std::filesystem::path saves = root / "saves";
    if (std::filesystem::is_directory(saves, ec)) {
      int n = 0;
      for (const auto& e : std::filesystem::directory_iterator(saves, ec)) {
        if (e.is_regular_file(ec) && ++n >= 10000) break;
      }
      if (!ec) s.storage_saves = n;
    }
    REXLOG_INFO("[wwe2k14][panel] settings opened (storage %s)", s.storage_root.c_str());
  }

  void OnClosed() {
    State& s = S();
    touch_state::SetEnabled(s.menu_touch_was_on);
    // The slider values are saved when the finger lets go; a close mid-drag would skip that save, so the draft's
    // values go to the file here too (one write per close, and the same values the release save would write).
    SaveInt("render_percent", s.cur.render_percent);
    SaveInt("crowd_density", s.cur.crowd_density);
    SaveInt("touch_size", s.cur.touch_size);
    SaveInt("touch_opacity", s.cur.touch_opacity);
    if (s.gate_installed) {
      // What was held at the close stays hidden until it is let go (the picker's release latch, S1). The gate
      // stays installed while the latch drains: handing the slot back now would leave the latch with no reader,
      // and a button held while the panel closed would act in the game on the next read. The UI thread hands the
      // slot back in OnDraw once the latch is empty (the gate runs on the game thread, the slot is the UI's).
      s.close_latch.store(s.last_pad_buttons.load(std::memory_order_relaxed), std::memory_order_relaxed);
      s.close_stick_latch.store(s.stick_held.load(std::memory_order_relaxed), std::memory_order_relaxed);
      s.gate_draining = true;
    }
    s.confirming_restart = false;
  }

  // The game's own chrome, in ImGui: near-black plate, red rules, white caps, gold fill, no rounded corners.
  static void PushPanelStyle() {
    ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(13, 13, 13, 245));       // #0D0D0D, alpha 0.96
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(255, 255, 255, 153));  // dimmed by alpha, not gray
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(23, 23, 25, 255));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(123, 12, 16, 255));  // tab dark red #7B0C10
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(240, 161, 0, 255));     // gold #F0A100
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(255, 190, 40, 255));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(198, 0, 24, 255));  // check red #C60018
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(23, 23, 25, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(203, 1, 0, 255));  // menu red #CB0100
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(123, 12, 16, 255));
    ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(203, 1, 0, 255));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(160, 10, 10, 255));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(123, 12, 16, 255));
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 255, 255, 90));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 10.0f));
  }
  static void PopPanelStyle() {
    ImGui::PopStyleVar(6);
    ImGui::PopStyleColor(16);
  }

  // A section title in all caps, with the tab dark-red rule under it.
  static void SectionTitle(const char* text, float scale) {
    ImGui::Spacing();
    ImGui::Text("%s", text);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    dl->AddLine(ImVec2(a.x, b.y + 3.0f * scale), ImVec2(b.x, b.y + 3.0f * scale), IM_COL32(123, 12, 16, 255),
                2.0f * scale);
    ImGui::Spacing();
  }

  // Dim helper text (white at low alpha, the game's way of dimming).
  static void Note(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.6f), "%s", buf);
  }

  // One choice row: the selected row is the red parallelogram treatment (red fill + red triangle cursor).
  // The label is indented two spaces so the cursor never sits on the first letter.
  static bool ChoiceRow(const char* label, bool selected, float scale) {
    char indented[256];
    std::snprintf(indented, sizeof(indented), "  %s", label);
    const bool picked = ImGui::Selectable(indented, selected);
    if (selected) {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
      const float cy = (mn.y + mx.y) * 0.5f, x = mn.x + 1.5f * scale, h = 3.5f * scale;
      dl->AddTriangleFilled(ImVec2(x, cy - h), ImVec2(x, cy + h), ImVec2(x + h * 1.4f, cy), IM_COL32(203, 1, 0, 255));
    }
    return picked;
  }

  // One toggle row. Returns true when the player flipped it.
  static bool ToggleRow(const char* label, bool* value) { return ImGui::Checkbox(label, value); }

  void Draw(ImGuiIO& io, State& s) {
    Values& cur = s.cur;
    const float scale = std::max(1.0f, io.DisplaySize.y / 720.0f);
    const float w = std::min(io.DisplaySize.x * 0.86f, 680.0f * scale);
    const float h = std::min(io.DisplaySize.y * 0.92f, 620.0f * scale);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.96f);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                   ImGuiWindowFlags_NoMove;
    PushPanelStyle();
    if (!ImGui::Begin("##wwe2k14_settings", nullptr, flags)) {
      ImGui::End();
      PopPanelStyle();
      return;
    }
    ImGui::SetWindowFontScale(1.0f * scale);
    DrawHeader(scale);
    const float footer_h = 92.0f * scale;
    if (ImGui::BeginChild("##wwe2k14_settings_body", ImVec2(0, -footer_h), false)) DrawBody(s, scale);
    ImGui::EndChild();
    DrawFooter(s, scale);
    ImGui::End();
    PopPanelStyle();
  }

  // The header: a black plate with a red rule top and bottom and the title in white caps with the game's 1 px
  // black drop shadow. No logo: the WWE 2K14 lockup is the game's title art, not launcher chrome.
  static void DrawHeader(float scale) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mn = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowWidth();
    const float rule = 4.0f * scale;
    dl->AddLine(ImVec2(mn.x, mn.y + 1.0f), ImVec2(mn.x + width, mn.y + 1.0f), IM_COL32(235, 10, 5, 255), rule);
    ImGui::SetWindowFontScale(1.35f * scale);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const char* title = "SETTINGS";
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 255),
                title);
    ImGui::Text("%s", title);
    ImGui::SetWindowFontScale(1.0f * scale);
    const ImVec2 after = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(mn.x, after.y - 2.0f * scale), ImVec2(mn.x + width, after.y - 2.0f * scale),
                IM_COL32(235, 10, 5, 255), rule);
  }

  void DrawBody(State& s, float scale) {
    Values& cur = s.cur;
    const int preset = PresetMatch(cur);

    // The one live setting, first and on its own: texture filtering changes at once, no restart.
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "APPLIES AT ONCE");
    Note("Texture filtering changes right away — no restart.");
    SectionTitle("TEXTURE FILTERING", scale);
    static const char* kFilterNames[] = {"STANDARD", "8X", "16X"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(kFilterNames[i], cur.texture_filter == i, scale) && cur.texture_filter != i) {
        cur.texture_filter = i;
        ApplyTextureFilterLive(i);
        SaveInt("texture_filter", i);
        REXLOG_INFO("[wwe2k14][panel] texture filtering %s (live)", kFilterNames[i]);
      }
    }

    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "APPLIES AFTER RESTART");
    Note("Everything below takes effect when the game restarts.");
    if (cur.render_percent != s.opened.render_percent || EffectiveDrawHeight(cur) != EffectiveDrawHeight(s.opened))
      Note("The render scale changed: shaders prepare once before the game starts.");
    DrawGraphics(s, scale, preset);
    DrawDriver(s, scale);
    DrawLanguage(s, scale);
    DrawTouch(s, scale);
    DrawMods(s, scale);
    DrawStorage(s, scale);
  }

  // One per-meter toggle row: the bit in the saved selection, applied live (the overlay reads the
  // flags every present) and saved at once.
  void MeterRow(Values& cur, const char* label, int bit) {
    bool on = (cur.perf_meters & bit) != 0;
    if (ToggleRow(label, &on)) {
      cur.perf_meters = on ? (cur.perf_meters | bit) : (cur.perf_meters & ~bit);
      ApplyOverlayLive(cur.perf_overlay, cur.perf_meters, cur.perf_pinned);
      SaveInt("perf_meters", cur.perf_meters);
    }
  }

  void DrawGraphics(State& s, float scale, int preset) {
    Values& cur = s.cur;
    SectionTitle("GRAPHICS", scale);

    ImGui::Text("PRESET");
    for (int i = 0; i < kPanelPresetCount; ++i) {
      // The launcher highlights a preset only when a tier is chosen (AUTO shows instead); the match is the
      // same PresetMatch.
      if (ChoiceRow(kPanelPresets[i].name, preset == i && cur.quality_tier != 0, scale)) {
        if (i == 0) {  // LOW: the crowd it moves is given back on the way out if untouched
          if (cur.quality_tier != 1) s.low_prev_crowd = cur.crowd_density;
        } else {
          s.low_prev_crowd = -1;  // the preset's crowd wins; nothing to give back
        }
        ApplyPreset(cur, i);
        s.slider_percent = RenderPercentFromDrawHeight(EffectiveDrawHeight(cur));
        SavePreset(cur);
        REXLOG_INFO("[wwe2k14][panel] preset %s applied", kPanelPresets[i].name);
      }
    }
    if (preset < 0 && cur.quality_tier != 0)
      Note("CUSTOM: your settings don't match a preset. Pick one to apply it.");
    else if (preset >= 0)
      Note("%s", kPanelPresets[preset].note);

    ImGui::Text("QUALITY");
    static const char* kTierNames[] = {"AUTO", "LOW", "STANDARD"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(kTierNames[i], cur.quality_tier == i, scale) && cur.quality_tier != i) LeaveLow(s, i);
    }
    Note("AUTO is LOW on this phone for now.");

    ImGui::Text("RESOLUTION");
    for (int i = 0; i < kPanelResolutionCount; ++i) {
      if (ChoiceRow(kPanelResolutions[i].name, cur.resolution == i, scale) && cur.resolution != i) {
        cur.resolution = i;
        cur.render_percent = 0;
        s.slider_percent = RenderPercentFromDrawHeight(EffectiveDrawHeight(cur));
        const PanelResolution& r = kPanelResolutions[i];
        SaveInt("resolution", r.resolution);
        SaveInt("draw_height", r.draw_height);
        SaveInt("render_percent", 0);
      }
    }
    if (cur.render_percent != 0)
      Note("The render scale below overrides this row until a preset or a resolution is picked.");

    // The render-scale slider (work/graphics-slider-spec.md): 50-400%, 5% steps, 100% = 720 lines. Dragging it
    // writes the override, so the preset row above shows CUSTOM.
    ImGui::Text("RENDER SCALE");
    {
      int pct = s.slider_percent;
      char label[64];
      std::snprintf(label, sizeof(label), "%d%% (%s)", pct, RenderSizeText(s).c_str());
      ImGui::Text("%s", label);
      // The draft follows the finger live (so the preset row shows CUSTOM while dragging), but the file is
      // written once when the finger lets go: a drag is dozens of frames, and a JSON splice per frame is a
      // disk write per frame. OnClosed saves the draft too, for a close mid-drag.
      if (ImGui::SliderInt("##render_scale", &pct, 50, 400, "%d%%")) {
        pct = std::clamp(((pct + 2) / 5) * 5, 50, 400);
        if (pct != s.slider_percent) {
          s.slider_percent = pct;
          cur.render_percent = pct;
        }
      }
      if (ImGui::IsItemDeactivatedAfterEdit()) SaveInt("render_percent", cur.render_percent);
      Note("One step is 64x36 px at 16:9 (80x36 on a 1080x2400 phone in fill).");
      Note("Applies on restart; shaders prepare once before the game starts.");
    }

    ImGui::Text("FRAME RATE");
    for (const PanelFrameRate& f : kPanelFrameRates) {
      if (ChoiceRow(f.name, cur.frame_rate == f.value, scale) && cur.frame_rate != f.value) {
        cur.frame_rate = f.value;
        SaveInt("frame_rate", f.value);
      }
    }
    for (const PanelFrameRate& f : kPanelFrameRates)
      if (cur.frame_rate == f.value) Note("%s", f.note);

    ImGui::Text("FPS LOCK");
    for (const PanelFpsLock& l : kPanelFpsLocks) {
      if (!FpsLockShown(preset, l.value)) continue;
      if (ChoiceRow(l.name, cur.fps_lock == l.value, scale) && cur.fps_lock != l.value) {
        cur.fps_lock = l.value;
        SaveInt("fps_lock", l.value);
      }
    }
    if (preset == 0 && !FpsLockShown(preset, cur.fps_lock))
      Note("LOW offers 30 and 60 only: the lock stays %d until another preset is picked.", cur.fps_lock);
    else
      for (const PanelFpsLock& l : kPanelFpsLocks)
        if (cur.fps_lock == l.value) Note("%s", l.note);
    Note("Caps the frame rate so it holds steady instead of swinging. Takes effect when the game starts.");

    if (ToggleRow("SGSR UPSCALING", &cur.sgsr)) SaveBool("sgsr", cur.sgsr);
    Note("Upscales the rendered picture to the screen.");

    ImGui::Text("SCREEN SHAPE");
    if (ChoiceRow("16:9", cur.aspect == 0, scale) && cur.aspect != 0) {
      cur.aspect = 0;
      SaveInt("aspect", 0);
    }
    if (ChoiceRow("FILL THE SCREEN", cur.aspect == 1, scale) && cur.aspect != 1) {
      cur.aspect = 1;
      SaveInt("aspect", 1);
    }
    Note("Fill widens the view without stretching it. Still new: watch the far edges for anything popping in and out. Menus stay 16:9.");

    ImGui::Text("EFFECTS");
    if (ToggleRow("SHADOWS", &cur.shadows)) SaveBool("shadows", cur.shadows);
    if (ToggleRow("DEPTH OF FIELD", &cur.depth_of_field)) SaveBool("depth_of_field", cur.depth_of_field);
    if (ToggleRow("VINTAGE LOOK (RETRO ARENAS)", &cur.film_grain)) SaveBool("film_grain", cur.film_grain);
    ImGui::Text("CROWD DENSITY");
    {
      int crowd = cur.crowd_density;
      if (ImGui::SliderInt("##crowd", &crowd, 0, 100, "%d%%")) {
        crowd = (std::clamp(crowd, 0, 100) + 5) / 10 * 10;
        if (crowd != cur.crowd_density) cur.crowd_density = crowd;
      }
      if (ImGui::IsItemDeactivatedAfterEdit()) SaveInt("crowd_density", cur.crowd_density);
    }
    Note("100% is the normal look; 0% is an empty arena.");

    // The performance overlay, here with the graphics settings (next to the frame rate and the lock):
    // it applies at once, not on restart, so the rows say so. The mode is the master switch (OFF =
    // all off, LIGHT/VERBOSE = the saved meter selection); VERBOSE adds the frame-time graph.
    ImGui::Text("PERFORMANCE OVERLAY");
    Note("Applies at once — no restart. The bar sits over the game while you play.");
    static const char* kOverlayNames[] = {"OFF", "LIGHT", "VERBOSE"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(kOverlayNames[i], cur.perf_overlay == i, scale) && cur.perf_overlay != i) {
        cur.perf_overlay = i;
        ApplyOverlayLive(cur.perf_overlay, cur.perf_meters, cur.perf_pinned);
        SaveInt("perf_overlay", i);
      }
    }
    MeterRow(cur, "FPS", gfxs::kPerfMeterFps);
    MeterRow(cur, "FRAME TIME", gfxs::kPerfMeterFrameMs);
    MeterRow(cur, "GPU / DRIVER", gfxs::kPerfMeterGpuDriver);
    MeterRow(cur, "GPU TIME", gfxs::kPerfMeterGpuMs);
    MeterRow(cur, "CPU", gfxs::kPerfMeterCpu);
    MeterRow(cur, "RAM", gfxs::kPerfMeterRam);
    MeterRow(cur, "POWER", gfxs::kPerfMeterPower);
    MeterRow(cur, "CPU TEMPERATURE", gfxs::kPerfMeterCpuTemp);
    MeterRow(cur, "BATTERY TEMPERATURE", gfxs::kPerfMeterBatteryTemp);
    Note("A meter the phone will not report shows \"--\" instead of a made-up number.");
    if (ToggleRow("PIN THE BAR", &cur.perf_pinned)) {
      ApplyOverlayLive(cur.perf_overlay, cur.perf_meters, cur.perf_pinned);
      SaveBool("perf_pinned", cur.perf_pinned);
    }
    Note("Pinned: the bar stays put and never takes a touch. Unpinned: drag it anywhere.");
  }

  void DrawDriver(State& s, float scale) {
    Values& cur = s.cur;
    SectionTitle("GRAPHICS DRIVER", scale);
    Note("Now running: %s", RunningDriverName().c_str());
    if (ChoiceRow("YOUR PHONE'S OWN DRIVER", cur.driver.empty(), scale) && !cur.driver.empty()) {
      cur.driver.clear();
      SaveString("driver", "");
    }
    for (const PanelDriver& d : kPanelDrivers) {
      if (ChoiceRow(d.name, cur.driver == d.file, scale) && cur.driver != d.file) {
        cur.driver = d.file;
        SaveString("driver", d.file);
      }
      if (cur.driver == d.file) Note("%s", d.note);
    }
    if (cur.driver.rfind("user:", 0) == 0) {
      Note("Imported driver: %s (picked in the launcher).", cur.driver.c_str() + 5);
      Note("A game that does not start with a driver goes back to your phone's own driver next time.");
    }
    Note("Driver packs are checked in the launcher (GRAPHICS — MORE DRIVERS).");
    Note("Restart from below to go there, then press PLAY when you are done.");
  }

  void DrawLanguage(State& s, float scale) {
    Values& cur = s.cur;
    SectionTitle("LANGUAGE", scale);
    for (const PanelLanguage& l : kPanelLanguages) {
      if (ChoiceRow(l.name, cur.language == l.id, scale) && cur.language != l.id) {
        cur.language = l.id;
        SaveInt("language", l.id);
      }
    }
    if (cur.language == 16)
      Note("Bahasa Indonesia is installed into your game files when you press PLAY in the launcher.");
  }

  void DrawTouch(State& s, float scale) {
    Values& cur = s.cur;
    SectionTitle("TOUCH CONTROLS", scale);
    ImGui::Text("SHOW TOUCH CONTROLS");
    static const char* kTouchModes[] = {"AUTOMATIC", "ALWAYS", "OFF"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(kTouchModes[i], cur.touch_mode == i, scale) && cur.touch_mode != i) {
        cur.touch_mode = i;
        SaveInt("touch_mode", i);
      }
    }
    ImGui::Text("SIZE");
    {
      int v = cur.touch_size;
      if (ImGui::SliderInt("##touch_size", &v, 60, 150, "%d%%") && v != cur.touch_size) cur.touch_size = v;
      if (ImGui::IsItemDeactivatedAfterEdit()) SaveInt("touch_size", cur.touch_size);
    }
    ImGui::Text("OPACITY");
    {
      int v = cur.touch_opacity;
      if (ImGui::SliderInt("##touch_opacity", &v, 20, 100, "%d%%") && v != cur.touch_opacity)
        cur.touch_opacity = v;
      if (ImGui::IsItemDeactivatedAfterEdit()) SaveInt("touch_opacity", cur.touch_opacity);
    }
    if (ToggleRow("VIBRATE ON PRESS", &cur.touch_vibrate)) SaveBool("touch_vibrate", cur.touch_vibrate);
    if (ToggleRow("MENU TOUCH", &cur.menu_touch)) SaveBool("menu_touch", cur.menu_touch);
    Note("Tap a menu item to pick it, tap it again to go in. Off: the touch controls show on the menus too.");
  }

  void DrawMods(State& s, float scale) {
    Values& cur = s.cur;
    SectionTitle("MODS", scale);
    if (ToggleRow("USE DLC", &cur.dlc)) SaveBool("dlc", cur.dlc);
    if (ToggleRow("USE MY SUPERSTARS", &cur.superstars)) SaveBool("superstars", cur.superstars);
    if (ToggleRow("USE MY MUSIC", &cur.music)) SaveBool("music", cur.music);
    if (ToggleRow("PERMANENT BLOOD", &cur.permanent_blood)) SaveBool("permanent_blood", cur.permanent_blood);
    Note("Installing packs, songs and videos stays in the launcher (MODS).");
  }

  void DrawStorage(State& s, float scale) {
    SectionTitle("STORAGE", scale);
    Note("Your files live in: %s", s.storage_root.c_str());
    if (s.storage_free_mb >= 0) Note("Free space: %lld MB", s.storage_free_mb);
    if (s.storage_saves >= 0) Note("Saves: %d files", s.storage_saves);
    Note("Saves, mods, DLC and the game folder are all here. This page only shows them; it changes nothing.");
  }

  void DrawFooter(State& s, float scale) {
    Values& cur = s.cur;
    const bool dirty = RestartDirty(cur, s.opened);
    ImGui::Separator();
    if (s.confirming_restart) {
      ImGui::TextWrapped("Restarting exits the current match. Saves and mods are kept on disk — nothing is lost.");
      if (cur.render_percent != s.opened.render_percent || EffectiveDrawHeight(cur) != EffectiveDrawHeight(s.opened))
        ImGui::TextWrapped("The render scale changed: shaders prepare once before the game starts.");
      if (ImGui::Button("RESTART NOW", ImVec2(180.0f * scale, 44.0f * scale))) {
        g_restart_requested.store(true, std::memory_order_release);
        REXLOG_INFO("[wwe2k14][panel] restart asked for (settings saved)");
        g_open.store(false, std::memory_order_release);
      }
      ImGui::SameLine();
      if (ImGui::Button("KEEP PLAYING", ImVec2(180.0f * scale, 44.0f * scale))) s.confirming_restart = false;
      return;
    }
    if (dirty) {
      ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "CHANGES SAVED — RESTART TO APPLY THEM.");
      if (ImGui::Button("RESTART", ImVec2(180.0f * scale, 44.0f * scale))) s.confirming_restart = true;
    } else {
      Note("Nothing to apply: the game is running these settings already.");
      if (ImGui::Button("RESTART ANYWAY", ImVec2(180.0f * scale, 44.0f * scale))) s.confirming_restart = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("CLOSE", ImVec2(180.0f * scale, 44.0f * scale))) g_open.store(false, std::memory_order_release);
  }

  // "150% (1920x1080)": the percent plus the render size. In fill mode the fill size, since that is what is
  // actually rendered (the play scene widens with the display's aspect, wide_frame::Shape's rule: 1280 * aspect /
  // (16/9), rounded to the nearest even width).
  static std::string RenderSizeText(State& s) {
    const Values& cur = s.cur;
    const ImGuiIO& io = ImGui::GetIO();
    const int draw_h = cur.render_percent != 0 ? RenderDrawHeight(s.slider_percent) : EffectiveDrawHeight(cur);
    const double scale = double(draw_h) / 720.0;
    int play_w = 1280;
    const float aspect = io.DisplaySize.x / std::max(1.0f, io.DisplaySize.y);
    if (cur.aspect == 1 && aspect > 16.0f / 9.0f)
      play_w = 2 * int(std::lround(1280.0 * double(aspect / (16.0f / 9.0f)) / 2.0));
    const int rw = int(std::ceil(play_w * scale));
    const int rh = int(std::ceil(720.0 * scale));
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%dx%d", rw, rh);
    return buf;
  }
};

// The app's UI setup (OnCreateDialogs, beside perf_overlay::Install): the panel for the run. Always installed;
// when closed its OnDraw returns at once.
inline void Install(rex::ui::ImGuiDrawer* drawer, std::function<void(std::function<void()>)> post_ui) {
  if (!drawer || !post_ui) return;
  post_ui([drawer] {
    static Panel* panel = nullptr;  // for the whole run (the drawer outlives the game)
    if (!panel) panel = new Panel(drawer);
  });
}

}  // namespace wwe2k14::ingame_panel

#if defined(__ANDROID__)
// TouchOverlay.java: while the panel is open the on-screen buttons hide and touches reach the window; the gear
// button toggles it. GameActivity.java polls the restart ask four times a second (its exit-request poll).
extern "C" JNIEXPORT jboolean JNICALL Java_com_unknuw_wwe2k14_unofficial_TouchOverlay_nativePanelOpen(JNIEnv*,
                                                                                                       jclass) {
  return wwe2k14::ingame_panel::PanelIsOpen() ? JNI_TRUE : JNI_FALSE;
}
extern "C" JNIEXPORT void JNICALL Java_com_unknuw_wwe2k14_unofficial_TouchOverlay_nativePanelToggle(JNIEnv*,
                                                                                                     jclass) {
  wwe2k14::ingame_panel::RequestToggle();
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_unknuw_wwe2k14_unofficial_GameActivity_nativePanelRestartRequested(JNIEnv*, jclass) {
  return wwe2k14::ingame_panel::g_restart_requested.exchange(false, std::memory_order_acq_rel) ? JNI_TRUE
                                                                                                : JNI_FALSE;
}
#endif
