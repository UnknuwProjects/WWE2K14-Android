// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 - the in-game settings panel (v0.6.0).
//
// A Dear ImGui dialog on the game's own overlay (the perf overlay / check banner pattern: a rex::ui::ImGuiDialog
// installed from wwe2k14_app.h::OnCreateDialogs), opened by the gear button in the Java overlay layer
// (TouchOverlay.java's GearButton, top right). It looks like the game itself, not like a generic settings screen:
// near-black plates (#0D0D0D), WWE red rules (#EB0A05 top and bottom of the header, #CB0100 for the selected row
// and the open tab), gold (#F0A100) for the render-scale fill, white bold all-caps headers with the game's 1 px
// black drop shadow, and nothing rounded, beveled, or elevated (work/ui-design-language.md).
//
// Seven tabs across the top (GRAPHICS, CONTROLS, CHEATS, MODS, DRIVER, LANGUAGE, STORAGE), one scrolling page each:
// the most-used in a match first, the set-once pages (driver, language) and the read-only one (storage) last.
// open tab is solid WWE red, the rest near-black, with thin dark-red rules between them. Every section title is
// the same construction - a full-width black plate with red rules top and bottom (the launcher's GroupTitle) -
// and every group label is the same construction too - dim white text with a full-width dark-red rule under it.
// One function, one colour, one spacing, applied to every heading without exception: that is what makes the
// panel read as one system instead of a list of rows.
//
// The page scrolls two ways: drag the content itself (Black's DragScroll - a mostly-vertical drag scrolls, a
// tap still taps, and the press must start inside the content rect, so dragging the scrollbar still works
// exactly as before) or drag the scrollbar thumb. Both work; neither breaks the other.
//
// The panel follows the selected language: every label has an English and an Indonesian version, and the panel
// switches the moment the language row is picked (Indonesian when the language is INDONESIAN, English
// otherwise). The game itself does not switch until a restart - the LANGUAGE tab says so in plain words, and a
// language change is shown as needing a restart in the footer. The panel is our own code, so its labels were
// never translated by the game's GetString hook; translating them here is the only way they change.
//
// Every string the panel draws is plain ASCII (printable 0x20-0x7E). The in-game font is the SDK's default
// (ProggyClean, glyphs 0x20-0x00FF only), so anything wider - the em-dash that used to render as "?" - is
// written with a hyphen instead. Indonesian needs no wider glyphs.
//
// The panel writes through to the launcher's store, launcher_settings.json - the same file the phone launcher
// reads and writes (mobile_settings.h). The launcher's flags win at launch (--wwe2k14_use_launcher_settings=false),
// so writing to the game's own settings file instead would be silently discarded at the next launch. Every change
// is saved at once, the launcher's way (no Apply step); what the change needs is written next to it:
//
//   APPLIES AT ONCE     texture filtering (the SDK's anisotropic_override is read per draw), crowd
//     density (the crowd gather reads the live atomic once per recorded frame), the performance
//     overlay and dynamic resolution in GRAPHICS (the overlay is read every present, the controller
//     reads the dynamic-resolution flag every frame), menu touch (applied when the panel closes),
//     permanent blood (the switch is read every frame) and the cheats (the tick reads the live
//     switches). A preset's crowd density is live too; the rest of a preset still needs a restart.
//   APPLIES AFTER RESTART  everything else, including the render-scale slider (which also triggers the
//     "Preparing shaders" precompile before the next PLAY, since the draw scale is in the precompile key).
//
// The RESTART button quits to the launcher with an extra asking it to come back; the launcher writes a one-shot
// restart_play.txt marker and auto-PLAYs once at its start (ResumeAfterRestart in mobile_main.cpp, deleted before
// it arms, so a refused PLAY can never loop) - see GameActivity.java / LauncherActivity.java.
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
#include <imgui_internal.h>  // DragScroll's ClearActiveID / InnerRect (Black's mechanism; ships with Dear ImGui)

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
#include "resolution_choices.h"  // the five Android resolution rows, shared with the launcher and the GRAPHICS menu (pure)
#include "../input_script.h"  // g_picker_pad_filter: the pad gate's slot (the music picker's, lane 291)
#include "../renderer_scene/sampler_table.h"  // g_aniso_override: the live texture-filter path
#include "../renderer_scene/floor_blood_switch.h"  // g_on: the live permanent-blood switch
#include "../renderer_scene/crowd_density.h"       // the live crowd density the crowd gather reads
#include "../touch_state.h"  // MenuTouchLive's switch, flipped while the panel is open
#include "../cheats.h"       // CHEATS tab: the toggles' live switches (the tick reads them, the panel writes them)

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
  bool dynamic_res = true;  // dynamic resolution: step down while the phone cannot keep up (Session 73)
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
  int touch_button_style = 0;  // 0 Xbox letters, 1 PlayStation shapes (S141, the look only)
  bool menu_touch = true;
  int perf_overlay = 0;  // 0 off, 1 light, 2 verbose
  int perf_meters = 511;  // one bit per meter (gfx_settings.h kPerfMeter*); 511 = all nine on
  bool perf_pinned = true;  // the bar pinned (no touch at all) or draggable
  bool dlc = true;
  bool superstars = false;
  bool music = false;
  bool permanent_blood = false;
  bool cheat_inf_finisher = false;  // CHEATS tab: the toggles, live (no restart) like texture filtering
  bool cheat_inf_signature = false;
  bool cheat_cpu_passive = false;
  bool cheat_omg_ring = false;
  bool cheat_auto_reverse = false;
};

// The launcher's tables, mirrored (mobile_settings.h / presets.h). The panel keeps its own copies because the
// game cannot include the launcher's header (it pulls in the JSON library and the launcher's platform layer).
// The resolution rows are the exception: they live in the pure resolution_choices.h, shared as they are, so
// the panel, the launcher and the game's GRAPHICS menu can never offer different rows on Android.
using PanelResolution = mlauncher::ResolutionChoice;
inline constexpr const PanelResolution* kPanelResolutions = mlauncher::kAndroidResolutions;
inline constexpr int kPanelResolutionCount = mlauncher::kAndroidResolutionCount;
inline constexpr int kPanelDefaultResolution = mlauncher::kAndroidDefaultResolution;  // 720P

struct PanelPreset {
  const char* name;
  const char* name_id;  // the preset's name in Indonesian (the panel follows the language)
  const char* note;
  const char* note_id;
  int resolution, draw_height, texture_filter;
  bool shadows, depth_of_field, film_grain;
  int crowd_density, frame_rate, fps_lock;
  bool sgsr;
};
// Five presets, weakest first (the PES row's order): RATA TANAH and RATA KANAN are the two ends beyond LOW and
// HIGH, after PES's presets (preset_potato / preset_maxed). The potato's scene at the slider's floor becomes
// 360p here, its crowd off becomes an empty arena (crowd 0), its FSR on becomes SGSR on, its 30 fps becomes
// frame_rate 3 with a 30 lock; the maxed's full scene becomes 1080p, its 4x render scale has no preset field
// here (a preset clears the slider override), its FSR off becomes SGSR off, its 16x filtering is filter 2.
// PES fields with no 2K14 preset field are left out, not guessed (see presets.h).
inline constexpr PanelPreset kPanelPresets[] = {
    {"RATA TANAH", "RATA TANAH",
     "For the weakest phones: the lightest settings of all - 360p, no crowd, no effects, locked to 30 FPS.",
     "Untuk HP yang paling lemah: pengaturan paling ringan - 360p, tanpa penonton, tanpa efek, dikunci 30 FPS.",
     0, 360, 0, false, false, false, 0, 3, 30, true},
    {"LOW", "RENDAH", "For weaker phones: the lightest settings, locked to 30 FPS.",
     "Untuk HP yang lebih lemah: pengaturan paling ringan, dikunci 30 FPS.", 0, 480, 0, false, false, false, 50,
     3, 30, true},
    {"MEDIUM", "SEDANG", "The usual look: 720p, all effects on, locked to 60 FPS.",
     "Tampilan biasa: 720p, semua efek aktif, dikunci 60 FPS.", 0, 0, 0, true, true, true, 100, 1, 60, true},
    {"HIGH", "TINGGI", "For stronger phones: 1080p, 8x filtering, locked to 60 FPS.",
     "Untuk HP yang lebih kuat: 1080p, filter 8x, dikunci 60 FPS.", 1, 1080, 1, true, true, true, 100, 1, 60,
     true},
    {"RATA KANAN", "RATA KANAN",
     "For the strongest phones: 1080p, 16x filtering, every effect on, locked to 60 FPS - no upscaling.",
     "Untuk HP yang paling kuat: 1080p, filter 16x, semua efek aktif, dikunci 60 FPS - tanpa upscaling.",
     1, 1080, 2, true, true, true, 100, 1, 60, false},
};
inline constexpr int kPanelPresetCount = int(std::size(kPanelPresets));

struct PanelLanguage {
  const char* name;
  const char* name_id;  // the language's name in Indonesian
  int id;
};
inline constexpr PanelLanguage kPanelLanguages[] = {{"AUTOMATIC", "OTOMATIS", 0},
                                                    {"ENGLISH", "INGGRIS", 1},
                                                    {"GERMAN", "JERMAN", 3},
                                                    {"FRENCH", "PRANCIS", 4},
                                                    {"SPANISH", "SPANYOL", 5},
                                                    {"ITALIAN", "ITALIA", 6},
                                                    {"INDONESIAN", "BAHASA INDONESIA", 16}};

struct PanelFrameRate {
  const char* name;
  const char* name_id;
  const char* note;
  const char* note_id;
  int value;
};
inline constexpr PanelFrameRate kPanelFrameRates[] = {
    {"STANDARD", "STANDAR", "60 fps matches, 30 fps entrances", "Match 60 fps, entrance 30 fps", 0},
    {"60FPS ENTRANCES", "60FPS ENTRANCES", "60 fps everywhere", "60 fps di mana-mana", 1},
    {"120FPS", "120FPS", "For stronger phones: the game runs at 120 fps while keeping real-time speed",
     "Untuk HP yang lebih kuat: game berjalan 120 fps dengan kecepatan tetap real-time", 2},
    {"30FPS", "30FPS", "For weaker phones: 30 fps everywhere, matches included",
     "Untuk HP yang lebih lemah: 30 fps di mana-mana, termasuk match", 3}};

struct PanelFpsLock {
  const char* name;
  const char* name_id;
  const char* note;
  const char* note_id;
  int value;
};
inline constexpr PanelFpsLock kPanelFpsLocks[] = {
    {"OFF", "MATI", "No lock: FRAME RATE decides.", "Tanpa kunci: FRAME RATE yang menentukan.", 0},
    {"30 FPS", "30 FPS", "Matches run at 30 frames a second, even when the phone could run faster.",
     "Match berjalan 30 frame per detik, walau HP sanggup lebih cepat.", 30},
    {"60 FPS", "60 FPS", "Matches run at 60 frames a second.", "Match berjalan 60 frame per detik.", 60},
    {"120 FPS", "120 FPS", "For 120 Hz screens: 120 pictures a second.",
     "Untuk layar 120 Hz: 120 gambar per detik.", 120},
};

// The bundled drivers the launcher offers (mobile_settings.h kDrivers). Imported (user:) drivers are shown, not
// switched, here: their folders live in the app's internal storage and are picked in the launcher.
struct PanelDriver {
  const char* file;
  const char* name;  // a product name: the same in both languages
  const char* note;
  const char* note_id;
};
inline constexpr PanelDriver kPanelDrivers[] = {
    {"libvulkan_freedreno.so", "TURNIP (Mesa 26.2.5)",
     "Snapdragon phones: Adreno 6xx, 7xx and 8xx.",
     "HP Snapdragon: Adreno 6xx, 7xx dan 8xx."},
    {"libvulkan_panfrost.so", "PANVK (Mesa 27, experimental)",
     "Exynos, MediaTek and Tensor phones with a Mali GPU (G52 to G720), Android 12 or newer.",
     "HP Exynos, MediaTek dan Tensor dengan GPU Mali (G52 sampai G720), Android 12 atau lebih baru."},
};

// The row a stored pair reads as: itself, or the nearest row with `mapped` set (a 1440P / 4K pair from the
// game's GRAPHICS menu reads as 1080P here, and Load logs it, instead of falling back to 720P in silence).
inline int PanelResolutionIndex(int resolution, int draw_height, bool* mapped = nullptr) {
  return mlauncher::AndroidResolutionIndex(resolution, draw_height, mapped);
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

// RATA TANAH and LOW show 30 and 60 only (presets.h FpsLockShown); the other presets, and CUSTOM, show all four.
inline bool FpsLockShown(int preset_index, int lock_value) {
  if (preset_index == 0 || preset_index == 1) return lock_value == 30 || lock_value == 60;
  return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The launcher's store, from the game process.
//
// launcher_settings.json lives in the WWE 2K14 folder (GameActivity sets WWE2K14_FILES_DIR to it before SDL
// starts; the launcher's FilesDir is the same folder since the storage move). A --wwe2k14_settings_file flag
// (tests, dev builds) wins when set. The file is edited by text splice (gfxs::SetInt / SetString, the game's own
// menu's way), so a save keeps every key the panel does not own - including keys the launcher adds later.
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
  if (gfxs::GetInt(json, "resolution", resolution) && gfxs::GetInt(json, "draw_height", draw_height)) {
    bool mapped = false;
    v.resolution = PanelResolutionIndex(resolution, draw_height, &mapped);
    if (mapped) {
      const PanelResolution& r = kPanelResolutions[v.resolution];
      REXLOG_WARN("[wwe2k14][panel] stored resolution {} draw_height {} is not an Android choice; using {} "
                  "(resolution {} draw_height {})",
                  resolution, draw_height, r.name, r.resolution, r.draw_height);
    }
  }
  if (gfxs::GetInt(json, "render_percent", n)) v.render_percent = ClampRenderPercent(n);
  if (gfxs::GetInt(json, "quality_tier", n)) v.quality_tier = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "frame_rate", n)) v.frame_rate = std::clamp(n, 0, 3);
  if (gfxs::GetInt(json, "fps_lock", n)) v.fps_lock = (n == 30 || n == 60 || n == 120) ? n : 0;
  if (gfxs::GetInt(json, "texture_filter", n)) v.texture_filter = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "aspect", n)) v.aspect = std::clamp(n, 0, 1);
  if (gfxs::GetBool(json, "sgsr", b)) v.sgsr = b;
  if (gfxs::GetBool(json, "dynamic_res", b)) v.dynamic_res = b;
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
  if (gfxs::GetInt(json, "touch_button_style", n)) v.touch_button_style = std::clamp(n, 0, 1);  // S141
  if (gfxs::GetBool(json, "menu_touch", b)) v.menu_touch = b;
  if (gfxs::GetInt(json, "perf_overlay", n)) v.perf_overlay = std::clamp(n, 0, 2);
  if (gfxs::GetInt(json, "perf_meters", n)) v.perf_meters = std::clamp(n, 0, gfxs::kPerfMetersAll);
  if (gfxs::GetBool(json, "perf_pinned", b)) v.perf_pinned = b;
  if (gfxs::GetBool(json, "dlc", b)) v.dlc = b;
  if (gfxs::GetBool(json, "superstars", b)) v.superstars = b;
  if (gfxs::GetBool(json, "music", b)) v.music = b;
  if (gfxs::GetBool(json, "permanent_blood", b)) v.permanent_blood = b;
  if (gfxs::GetBool(json, "cheat_inf_finisher", b)) v.cheat_inf_finisher = b;  // CHEATS tab (a missing key = off)
  if (gfxs::GetBool(json, "cheat_inf_signature", b)) v.cheat_inf_signature = b;
  if (gfxs::GetBool(json, "cheat_cpu_passive", b)) v.cheat_cpu_passive = b;
  if (gfxs::GetBool(json, "cheat_omg_ring", b)) v.cheat_omg_ring = b;
  if (gfxs::GetBool(json, "cheat_auto_reverse", b)) v.cheat_auto_reverse = b;
}

// S141 (button style): the pad's button style for this run, shared with TouchOverlay.java (nativeButtonStyle,
// polled there every 200 ms like nativePanelOpen). -1 = not read yet: the first poll reads the settings file, and
// the panel's choice writes it at once - so the pad redraws with the new symbols while playing, no restart.
inline std::atomic<int> g_button_style{-1};
inline void SetButtonStyle(int style) {
  g_button_style.store(std::clamp(style, 0, 1), std::memory_order_release);
}
inline int ButtonStyle() {
  int style = g_button_style.load(std::memory_order_acquire);
  if (style < 0) {
    Values v;
    Load(v);
    style = v.touch_button_style;
    g_button_style.store(style, std::memory_order_release);
  }
  return style;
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
  v.quality_tier = preset <= 1 ? 1 : 2;  // RATA TANAH and LOW are tier 1, the rest tier 2 (the launcher's rows)
  v.texture_filter = p.texture_filter;
  v.shadows = p.shadows;
  v.depth_of_field = p.depth_of_field;
  v.film_grain = p.film_grain;
  v.crowd_density = p.crowd_density;
  v.frame_rate = p.frame_rate;
  v.fps_lock = p.fps_lock;
  v.sgsr = p.sgsr;
}

// True when a setting that needs a restart differs from what this run started with. Texture filtering,
// crowd density, the performance overlay, dynamic resolution, menu touch, permanent blood and the cheats
// are the live ones, so they are the fields left out here.
inline bool RestartDirty(const Values& cur, const Values& opened) {
  return cur.quality_tier != opened.quality_tier || cur.resolution != opened.resolution ||
         cur.render_percent != opened.render_percent || cur.frame_rate != opened.frame_rate ||
         cur.fps_lock != opened.fps_lock || cur.aspect != opened.aspect || cur.sgsr != opened.sgsr ||
         cur.shadows != opened.shadows ||
         cur.depth_of_field != opened.depth_of_field || cur.film_grain != opened.film_grain ||
         cur.language != opened.language ||
         cur.driver != opened.driver || cur.touch_mode != opened.touch_mode ||
         cur.touch_size != opened.touch_size || cur.touch_opacity != opened.touch_opacity ||
         cur.touch_vibrate != opened.touch_vibrate ||
         cur.dlc != opened.dlc || cur.superstars != opened.superstars ||
         cur.music != opened.music;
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

// Dynamic resolution applies at once, the way texture filtering does: the controller reads the flag every
// frame (src\dynamic_res.h OnFrame) and gives the full rows back when it is turned off, so the toggle needs
// no restart either way.
inline void ApplyDynamicResLive(bool on) {
  rex::cvar::SetFlagByName("wwe2k14_dynamic_res", on ? "true" : "false");
}

// Permanent blood applies at once, the way dynamic resolution does: the switch is read fresh every frame
// (src\scene_live\weapon_rows_core.h, src\rf_props.cpp), so flipping it mid-match keeps the blood spilled
// after the flip for the rest of the match. Blood already on the mat when it is turned off follows the game
// again (the drawer stops drawing the kept views).
inline void ApplyPermanentBloodLive(bool on) {
  rdr_scene::floor_blood::g_on.store(on, std::memory_order_relaxed);
}

// Crowd density applies at once: the stream-free crowd gather reads this atomic once per recorded
// frame (live_crowd.cpp), so the next frame already uses the new value and no frame mixes two values.
// The flag is kept in step for anything that reads it later; PlayerQuality is not written here, it
// stays the start snapshot (start_settings.h).
inline void ApplyCrowdDensityLive(int density) {
  const int clamped = std::clamp(density, 0, 100);
  rex::cvar::SetFlagByName("gpu_scene_crowd_density", std::to_string(clamped));
  rdr_scene::crowd_density::SetLiveDensity(clamped);
}

// Menu touch applies at the close, no restart: the panel holds the switch off while it is open and gives
// back what it remembered at the close (OnOpened / OnClosed), so the toggle writes the remembered value -
// the close then restores the picked one, not the open-time one. The flag is set too, so the flag store
// stays true for anything that reads it later. The switch itself is NOT flipped while the panel is open:
// touches must reach the panel, not the guest menu behind it (OnOpened).
inline void ApplyMenuTouchLive(bool& remembered, bool on) {
  rex::cvar::SetFlagByName("wwe2k14_menu_touch", on ? "true" : "false");
  remembered = on;
}

// A bundled driver only counts when its file is really in the app's library folder (GameActivity passes the folder
// as --wwe2k14_android_lib_dir): the APK ships without the driver builds, which are built separately, so a row for
// a missing file would silently fall back to the phone's driver. The launcher applies the same check.
inline bool PanelDriverPresent(const char* file) {
  const std::string dir = rex::cvar::GetFlagByName("wwe2k14_android_lib_dir");
  if (dir.empty()) return false;
  std::error_code ec;
  return std::filesystem::is_regular_file(std::filesystem::path(dir) / file, ec);
}

// The driver this run is using, for the "NOW RUNNING" line (the --wwe2k14_android_driver flag; the file's value
// is what the next run will use, and the two agree unless the launcher changed the file mid-run, which it cannot).
// A bundled name whose file is not in the library folder is not running at all: the game fell back to the phone's
// driver, so the line says so instead of naming a driver that never loaded. Driver names stay untranslated.
inline std::string RunningDriverName(bool ind) {
  const std::string phone = ind ? "Driver bawaan HP" : "Your phone's own driver";
  const std::string file = rex::cvar::GetFlagByName("wwe2k14_android_driver");
  if (file.empty()) return phone;
  for (const PanelDriver& d : kPanelDrivers)
    if (file == d.file) return PanelDriverPresent(d.file) ? d.name : phone;
  const std::string dir = rex::cvar::GetFlagByName("wwe2k14_android_driver_dir");
  if (!dir.empty()) return ind ? "Driver impor (" + file + ")" : "Imported driver (" + file + ")";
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
  int tab = 0;  // the open tab: 0 GRAPHICS, 1 CONTROLS, 2 CHEATS, 3 MODS, 4 DRIVER, 5 LANGUAGE, 6 STORAGE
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
// until it is let go (the picker's release latch, S1), sticks included. The previous filter - the picker's, when
// the panel opened over it - is given back at the close.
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

// Leaving LOW the launcher's way (mobile_main.cpp LeaveLow): the crowd the tier-1 preset moved is given back
// if it is still that preset's own value (70% start, 50% LOW preset, or 0% RATA TANAH preset), then the tier
// changes. Picking the preset itself remembers nothing - the remember happens in the preset row, before
// ApplyPreset overwrites the crowd.
inline void LeaveLow(State& s, int tier) {
  Values& v = s.cur;
  if (v.quality_tier == 1 && s.low_prev_crowd >= 0 &&
      (v.crowd_density == 70 || v.crowd_density == 50 || v.crowd_density == 0)) {
    v.crowd_density = s.low_prev_crowd;
    SaveInt("crowd_density", v.crowd_density);
    ApplyCrowdDensityLive(v.crowd_density);
    REXLOG_INFO("[wwe2k14][panel] crowd density {}% (live, LOW left)", v.crowd_density);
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
    // CHEATS tab: the toggles are live atomics in the game process, so a fresh process starts with them off until
    // the panel is opened once (the launcher also passes them as flags, which the cheats tick seeds from at its
    // first frame). Applying the file's values here covers a direct start without the launcher.
    wwe2k14::cheats::ApplyAll(s.cur.cheat_inf_finisher, s.cur.cheat_inf_signature, s.cur.cheat_cpu_passive,
                              s.cur.cheat_omg_ring, s.cur.cheat_auto_reverse);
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
    REXLOG_INFO("[wwe2k14][panel] settings opened (storage {})", s.storage_root);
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
    REXLOG_INFO("[wwe2k14][panel] settings closed (crowd density {}% live, restart {})",
                rdr_scene::crowd_density::LiveDensity(s.cur.crowd_density),
                RestartDirty(s.cur, s.opened) ? "needed" : "not needed");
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

  // A section title: the launcher's GroupTitle (mobile_main.cpp) in panel coordinates - a full-width black
  // plate with red rules top and bottom, white all-caps text with the 1 px black drop shadow, 12xscale of left
  // padding, 10xscale of space above and 8xscale below. The same construction for every section, so every
  // title sits on the same vertical edge. The old SectionTitle drew its rule only as wide as the text, so the
  // rule's length changed with every title and the eye found no edge.
  static void SectionTitle(const char* text, float scale) {
    ImGui::Dummy(ImVec2(1, 10.0f * scale));
    const float h = ImGui::GetFontSize() + 12.0f * scale;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(0, 0, 0, 245));
    dl->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + w, p.y), IM_COL32(214, 0, 0, 255), 2.0f * scale);
    dl->AddLine(ImVec2(p.x, p.y + h), ImVec2(p.x + w, p.y + h), IM_COL32(214, 0, 0, 255), 2.0f * scale);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 12.0f * scale + 1.0f, p.y + 6.0f * scale + 1.0f),
                IM_COL32(0, 0, 0, 255), text);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 12.0f * scale, p.y + 6.0f * scale),
                IM_COL32(255, 255, 255, 255), text);
    ImGui::Dummy(ImVec2(1, h + 8.0f * scale));
  }

  // A group label inside a section (PRESET, QUALITY, ...): Black's Section() translated to WWE colours - dim
  // white text (white at 0.85 alpha, the game's way of dimming) with a full-width thin rule in tab dark red
  // (#7B0C10) under it and 0.2 em of space below. One function, one look: this replaces the bare ImGui::Text
  // labels, which were a second, unstyled title level with no rule and no spacing rule.
  static void GroupLabel(const char* text, float scale) {
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.3f));
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "%s", text);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetItemRectMin();
    const float right = a.x + ImGui::GetContentRegionAvail().x;
    dl->AddLine(ImVec2(a.x, ImGui::GetItemRectMax().y + 2.0f * scale),
                ImVec2(right, ImGui::GetItemRectMax().y + 2.0f * scale), IM_COL32(123, 12, 16, 255),
                1.0f * scale);
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
  }

  // Drag the content to scroll it (Black-Android's menu.cpp DragScroll, with THPS4's mostly-vertical
  // engagement so a sideways slider drag never becomes a scroll). Called once per frame right after
  // BeginChild, before any row is drawn. The press must start inside the content rect (InnerRect excludes
  // the scrollbar strip), so a press that starts on the scrollbar thumb never reaches this code and the
  // scrollbar drags exactly as before. Past half an em the press is the scroll's, so the row or slider it
  // came down on is not clicked: ClearActiveID releases it, and the glide carries on after the finger lifts.
  static void DragScroll(float em) {
    constexpr float kFriction = 6.0f;  // of the glide's speed lost a second
    static bool dragging = false;
    static float glide = 0;  // pixels a second
    ImGuiIO& io = ImGui::GetIO();
    // the rows, not the scrollbar beside them: that drags as it always did
    bool inside = ImGui::GetCurrentWindow()->InnerRect.Contains(io.MouseClickedPos[0]);
    if (ImGui::IsMouseClicked(0)) {
      dragging = false;
      glide = 0;
    }
    if (ImGui::IsMouseDown(0) && inside) {
      const ImVec2 delta = ImGui::GetMouseDragDelta(0);
      if (!dragging && std::fabs(delta.y) > em * 0.5f && std::fabs(delta.y) > std::fabs(delta.x)) dragging = true;
      if (!dragging) return;
      ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
      if (io.DeltaTime > 0) glide = (glide - io.MouseDelta.y / io.DeltaTime) * 0.5f;  // smoothed over frames
      ImGui::ClearActiveID();
      return;
    }
    dragging = false;
    if (std::fabs(glide) < em) {
      glide = 0;
      return;
    }
    ImGui::SetScrollY(ImGui::GetScrollY() + glide * io.DeltaTime);
    glide *= std::max(0.0f, 1.0f - kFriction * io.DeltaTime);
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

  // The tab row across the top (the launcher drawer's pattern, not an ImGui tab bar): seven equal full-width
  // buttons, the open tab solid WWE red (#CB0100) with white text, the rest near-black (#121213) with white
  // text at 0.85 alpha, thin dark-red rules in the gaps between them. No rounded corners anywhere.
  void DrawTabs(State& s, float scale, bool ind) {
    // The most-used in a match first (graphics, controls, cheats), the set-once pages (driver, language) and
    // the read-only one (storage) last - the order PES's panel uses (graphics, performance, controls, driver,
    // cheats, report).
    static const char* kTabEn[] = {"GRAPHICS", "CONTROLS", "CHEATS", "MODS", "DRIVER", "LANGUAGE", "STORAGE"};
    static const char* kTabId[] = {"GRAFIS", "KONTROL", "CHEAT", "MOD", "DRIVER", "BAHASA", "PENYIMPANAN"};
    const float gap = 2.0f * scale;
    const float w = (ImGui::GetContentRegionAvail().x - gap * 6) / 7;
    const float h = 44.0f * scale;
    const ImVec2 row = ImGui::GetCursorScreenPos();
    for (int i = 0; i < 7; ++i) {
      if (i > 0) ImGui::SameLine(0.0f, gap);
      const bool sel = s.tab == i;
      ImGui::PushStyleColor(ImGuiCol_Button, sel ? IM_COL32(203, 1, 0, 255) : IM_COL32(18, 18, 19, 255));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(203, 1, 0, 255));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(123, 12, 16, 255));
      ImGui::PushStyleColor(ImGuiCol_Text,
                            sel ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 217));
      if (ImGui::Button(ind ? kTabId[i] : kTabEn[i], ImVec2(w, h))) s.tab = i;
      ImGui::PopStyleColor(4);
    }
    // thin dark-red rules in the gaps between the tabs
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 1; i < 7; ++i) {
      const float x = row.x + float(i) * (w + gap) - gap * 0.5f;
      dl->AddLine(ImVec2(x, row.y), ImVec2(x, row.y + h), IM_COL32(123, 12, 16, 255), 1.0f * scale);
    }
    ImGui::Dummy(ImVec2(1, 8.0f * scale));
  }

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
    const bool ind = cur.language == 16;  // the panel follows the picked language at once
    DrawHeader(scale, ind ? "PENGATURAN" : "SETTINGS");
    DrawTabs(s, scale, ind);
    const float footer_h = 92.0f * scale;
    // A thumb a finger can actually take (Black's menu.cpp): wider than the default, square, with a
    // minimum grab size - pushed around the scrolling child only.
    const float em = ImGui::GetFontSize();
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, em * 1.4f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, em * 2.5f);
    if (ImGui::BeginChild("##wwe2k14_settings_body", ImVec2(0, -footer_h), false)) {
      DragScroll(em);  // drag the content to scroll; the scrollbar still drags as before
      DrawBody(s, scale);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    DrawFooter(s, scale);
    ImGui::End();
    PopPanelStyle();
  }

  // The header: a black plate with a red rule top and bottom and the title in white caps with the game's 1 px
  // black drop shadow. No logo: the WWE 2K14 lockup is the game's title art, not launcher chrome.
  static void DrawHeader(float scale, const char* title) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mn = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowWidth();
    const float rule = 4.0f * scale;
    dl->AddLine(ImVec2(mn.x, mn.y + 1.0f), ImVec2(mn.x + width, mn.y + 1.0f), IM_COL32(235, 10, 5, 255), rule);
    ImGui::SetWindowFontScale(1.35f * scale);
    const ImVec2 at = ImGui::GetCursorScreenPos();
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
    switch (std::clamp(s.tab, 0, 6)) {
      case 0:
        DrawLive(s, scale);
        DrawGraphics(s, scale, preset);
        break;
      case 1: DrawTouch(s, scale); break;
      case 2: DrawCheats(s, scale); break;
      case 3: DrawMods(s, scale); break;
      case 4: DrawDriver(s, scale); break;
      case 5: DrawLanguage(s, scale); break;
      case 6: DrawStorage(s, scale); break;
      default: DrawStorage(s, scale); break;
    }
  }

  // The live settings, first and on their own: everything here changes at once, no restart. The header
  // says so once, and each row's note repeats it where a player might miss it.
  void DrawLive(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "%s", T("APPLIES AT ONCE", "LANGSUNG BERLAKU"));
    Note("%s", T("Texture filtering changes right away - no restart.",
                 "Filter tekstur langsung berubah - tanpa restart."));
    SectionTitle(T("TEXTURE FILTERING", "FILTER TEKSTUR"), scale);
    static const char* kFilterNames[] = {"STANDARD", "8X", "16X"};
    static const char* kFilterNamesId[] = {"STANDAR", "8X", "16X"};
    for (int i = 0; i < 3; ++i) {
      const char* name = ind ? kFilterNamesId[i] : kFilterNames[i];
      if (ChoiceRow(name, cur.texture_filter == i, scale) && cur.texture_filter != i) {
        cur.texture_filter = i;
        ApplyTextureFilterLive(i);
        SaveInt("texture_filter", i);
        REXLOG_INFO("[wwe2k14][panel] texture filtering {} (live)", kFilterNames[i]);
      }
    }

    // Dynamic resolution is a safeguard outside the presets: picking a preset never flips it, and
    // flipping it never breaks a preset match. It applies at once (the controller reads the flag every
    // frame, src\dynamic_res.h), so it sits here with the other live rows.
    if (ToggleRow(T("DYNAMIC RESOLUTION", "RESOLUSI DINAMIS"), &cur.dynamic_res)) {
      ApplyDynamicResLive(cur.dynamic_res);
      SaveBool("dynamic_res", cur.dynamic_res);
    }
    Note("%s", T("Lowers the resolution a step while the phone cannot keep up, then steps back up when it can. Applies at once - no restart.",
                 "Menurunkan resolusi selangkah saat HP tidak sanggup, lalu naik lagi saat sudah bisa. Langsung berlaku - tanpa restart."));

    // Crowd density is live: the crowd gather reads the atomic once per recorded frame, so dragging
    // this thins or refills the arena behind the panel straight away. The file is written when the
    // finger lets go, like the render-scale slider; OnClosed saves the draft too.
    GroupLabel(T("CROWD DENSITY", "KEPADATAN PENONTON"), scale);
    {
      int crowd = cur.crowd_density;
      if (ImGui::SliderInt("##crowd_live", &crowd, 0, 100, "%d%%")) {
        crowd = (std::clamp(crowd, 0, 100) + 5) / 10 * 10;
        if (crowd != cur.crowd_density) {
          cur.crowd_density = crowd;
          ApplyCrowdDensityLive(crowd);
        }
      }
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        SaveInt("crowd_density", cur.crowd_density);
        REXLOG_INFO("[wwe2k14][panel] crowd density {}% (live)", cur.crowd_density);
      }
    }
    // ("100%%": a bare % in a Note format string is a conversion - the old "100%" read a vararg that was
    // never passed. Both languages escape it.)
    Note("%s", T("100%% is the normal look; 0%% is an empty arena. Applies at once - no restart.",
                 "100%% tampilan normal; 0%% arena kosong. Langsung berlaku - tanpa restart."));

    // The performance overlay, here with the other live rows: it applies at once, not on restart, so the
    // rows say so. The mode is the master switch (OFF = all off, LIGHT/VERBOSE = the saved meter selection);
    // VERBOSE adds the frame-time graph.
    GroupLabel(T("PERFORMANCE OVERLAY", "OVERLAY PERFORMA"), scale);
    Note("%s", T("Applies at once - no restart. The bar sits over the game while you play.",
                 "Langsung berlaku - tanpa restart. Bar tampil di atas game saat kamu bermain."));
    static const char* kOverlayNames[] = {"OFF", "LIGHT", "VERBOSE"};
    static const char* kOverlayNamesId[] = {"MATI", "RINGAN", "DETAIL"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(ind ? kOverlayNamesId[i] : kOverlayNames[i], cur.perf_overlay == i, scale) &&
          cur.perf_overlay != i) {
        cur.perf_overlay = i;
        ApplyOverlayLive(cur.perf_overlay, cur.perf_meters, cur.perf_pinned);
        SaveInt("perf_overlay", i);
      }
    }
    MeterRow(cur, T("FPS", "FPS"), gfxs::kPerfMeterFps);
    MeterRow(cur, T("FRAME TIME", "WAKTU FRAME"), gfxs::kPerfMeterFrameMs);
    MeterRow(cur, T("GPU / DRIVER", "GPU / DRIVER"), gfxs::kPerfMeterGpuDriver);
    MeterRow(cur, T("GPU TIME", "WAKTU GPU"), gfxs::kPerfMeterGpuMs);
    MeterRow(cur, T("CPU", "CPU"), gfxs::kPerfMeterCpu);
    MeterRow(cur, T("RAM", "RAM"), gfxs::kPerfMeterRam);
    MeterRow(cur, T("POWER", "DAYA"), gfxs::kPerfMeterPower);
    MeterRow(cur, T("CPU TEMPERATURE", "SUHU CPU"), gfxs::kPerfMeterCpuTemp);
    MeterRow(cur, T("BATTERY TEMPERATURE", "SUHU BATERAI"), gfxs::kPerfMeterBatteryTemp);
    Note("%s", T("A meter the phone will not report shows \"--\" instead of a made-up number.",
                 "Meter yang tidak bisa dilaporkan HP tampil \"--\", bukan angka karangan."));
    if (ToggleRow(T("PIN THE BAR", "KUNCI BAR"), &cur.perf_pinned)) {
      ApplyOverlayLive(cur.perf_overlay, cur.perf_meters, cur.perf_pinned);
      SaveBool("perf_pinned", cur.perf_pinned);
    }
    Note("%s", T("Pinned: the bar stays put and never takes a touch. Unpinned: drag it anywhere.",
                 "Dikunci: bar diam dan tidak menerima sentuhan. Tidak dikunci: seret ke mana saja."));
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
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "%s",
                       T("APPLIES AFTER RESTART", "BERLAKU SETELAH RESTART"));
    Note("%s", T("Everything below takes effect when the game restarts, except a preset's crowd density, which applies at once.",
                 "Semua di bawah ini berlaku saat game di-restart, kecuali kepadatan penonton dari preset, yang langsung berlaku."));
    if (cur.render_percent != s.opened.render_percent || EffectiveDrawHeight(cur) != EffectiveDrawHeight(s.opened))
      Note("%s", T("The render scale changed: shaders prepare once before the game starts.",
                   "Skala render berubah: shader disiapkan sekali sebelum game dimulai."));
    SectionTitle(T("GRAPHICS", "GRAFIS"), scale);

    GroupLabel(T("PRESET", "PRESET"), scale);
    for (int i = 0; i < kPanelPresetCount; ++i) {
      // The launcher highlights a preset only when a tier is chosen (AUTO shows instead); the match is the
      // same PresetMatch.
      if (ChoiceRow(ind ? kPanelPresets[i].name_id : kPanelPresets[i].name, preset == i && cur.quality_tier != 0,
                    scale)) {
        if (i <= 1) {  // RATA TANAH and LOW: the crowd they move is given back on the way out if untouched
          if (cur.quality_tier != 1) s.low_prev_crowd = cur.crowd_density;
        } else {
          s.low_prev_crowd = -1;  // the preset's crowd wins; nothing to give back
        }
        ApplyPreset(cur, i);
        s.slider_percent = RenderPercentFromDrawHeight(EffectiveDrawHeight(cur));
        SavePreset(cur);
        ApplyCrowdDensityLive(cur.crowd_density);   // the preset's crowd is live; the rest waits for the restart
        REXLOG_INFO("[wwe2k14][panel] preset {} applied (crowd density {}% live, the rest after restart)",
                    kPanelPresets[i].name, cur.crowd_density);
      }
    }
    if (preset < 0 && cur.quality_tier != 0)
      Note("%s", T("CUSTOM: your settings don't match a preset. Pick one to apply it.",
                   "KUSTOM: pengaturanmu tidak cocok dengan preset mana pun. Pilih satu untuk menerapkannya."));
    else if (preset >= 0)
      Note("%s", ind ? kPanelPresets[preset].note_id : kPanelPresets[preset].note);

    GroupLabel(T("QUALITY", "KUALITAS"), scale);
    static const char* kTierNames[] = {"AUTO", "LOW", "STANDARD"};
    static const char* kTierNamesId[] = {"OTOMATIS", "RENDAH", "STANDAR"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(ind ? kTierNamesId[i] : kTierNames[i], cur.quality_tier == i, scale) &&
          cur.quality_tier != i)
        LeaveLow(s, i);
    }
    Note("%s", T("AUTO is LOW on this phone for now.", "OTOMATIS berarti RENDAH di HP ini untuk sekarang."));

    GroupLabel(T("RESOLUTION", "RESOLUSI"), scale);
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
      Note("%s", T("The render scale below overrides this row until a preset or a resolution is picked.",
                   "Skala render di bawah mengesampingkan baris ini sampai preset atau resolusi dipilih."));

    // The render-scale slider (work/graphics-slider-spec.md): 50-400%, 5% steps, 100% = 720 lines. Dragging it
    // writes the override, so the preset row above shows CUSTOM.
    GroupLabel(T("RENDER SCALE", "SKALA RENDER"), scale);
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
      Note("%s", T("One step is 64x36 px at 16:9 (80x36 on a 1080x2400 phone in fill).",
                   "Satu langkah 64x36 px di 16:9 (80x36 di HP 1080x2400 saat fill)."));
      Note("%s", T("Applies on restart; shaders prepare once before the game starts.",
                   "Berlaku setelah restart; shader disiapkan sekali sebelum game dimulai."));
    }

    // SGSR sits with the render scale: it is the upscaler for the picture the slider sizes, and both need
    // a restart.
    if (ToggleRow(T("SGSR UPSCALING", "SGSR UPSCALING"), &cur.sgsr)) SaveBool("sgsr", cur.sgsr);
    Note("%s", T("Upscales the rendered picture to the screen.", "Memperbesar gambar render ke layar."));

    GroupLabel(T("FRAME RATE", "FRAME RATE"), scale);
    for (const PanelFrameRate& f : kPanelFrameRates) {
      if (ChoiceRow(ind ? f.name_id : f.name, cur.frame_rate == f.value, scale) && cur.frame_rate != f.value) {
        cur.frame_rate = f.value;
        SaveInt("frame_rate", f.value);
      }
    }
    for (const PanelFrameRate& f : kPanelFrameRates)
      if (cur.frame_rate == f.value) Note("%s", ind ? f.note_id : f.note);

    GroupLabel(T("FPS LOCK", "KUNCI FPS"), scale);
    for (const PanelFpsLock& l : kPanelFpsLocks) {
      if (!FpsLockShown(preset, l.value)) continue;
      if (ChoiceRow(ind ? l.name_id : l.name, cur.fps_lock == l.value, scale) && cur.fps_lock != l.value) {
        cur.fps_lock = l.value;
        SaveInt("fps_lock", l.value);
      }
    }
    if ((preset == 0 || preset == 1) && !FpsLockShown(preset, cur.fps_lock))
      Note(T("The weakest presets offer 30 and 60 only: the lock stays %d until another preset is picked.",
             "Preset paling lemah hanya menyediakan 30 dan 60: kunci tetap %d sampai preset lain dipilih."),
           cur.fps_lock);
    else
      for (const PanelFpsLock& l : kPanelFpsLocks)
        if (cur.fps_lock == l.value) Note("%s", ind ? l.note_id : l.note);
    Note("%s", T("Caps the frame rate so it holds steady instead of swinging. Takes effect when the game starts.",
                 "Membatasi frame rate supaya stabil, tidak naik-turun. Berlaku saat game dimulai."));

    GroupLabel(T("SCREEN SHAPE", "BENTUK LAYAR"), scale);
    if (ChoiceRow("16:9", cur.aspect == 0, scale) && cur.aspect != 0) {
      cur.aspect = 0;
      SaveInt("aspect", 0);
    }
    if (ChoiceRow(T("FILL THE SCREEN", "ISI LAYAR"), cur.aspect == 1, scale) && cur.aspect != 1) {
      cur.aspect = 1;
      SaveInt("aspect", 1);
    }
    Note("%s", T("Fill widens the match view without stretching it. Menus fill the screen, stretched to fit. "
                 "Still new: watch the far edges for anything popping in and out.",
                 "Fill melebarkan tampilan match tanpa meregangkannya. Menu memenuhi layar, diregangkan "
                 "mengikuti layar. Masih baru: perhatikan pinggir layar, mungkin ada yang muncul-hilang."));

    GroupLabel(T("EFFECTS", "EFEK"), scale);
    if (ToggleRow(T("SHADOWS", "BAYANGAN"), &cur.shadows)) SaveBool("shadows", cur.shadows);
    if (ToggleRow(T("DEPTH OF FIELD", "DEPTH OF FIELD"), &cur.depth_of_field)) SaveBool("depth_of_field", cur.depth_of_field);
    if (ToggleRow(T("VINTAGE LOOK (RETRO ARENAS)", "TAMPILAN VINTAGE (ARENA RETRO)"), &cur.film_grain))
      SaveBool("film_grain", cur.film_grain);
    // Crowd density used to sit here, restart-only. It is live now, so its slider is in DrawLive with
    // the other settings that apply at once; a preset above still sets it, live, as part of the bundle.
  }

  void DrawDriver(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    SectionTitle(T("GRAPHICS DRIVER", "DRIVER GRAFIS"), scale);
    Note(T("Now running: %s", "Sedang berjalan: %s"), RunningDriverName(ind).c_str());
    if (ChoiceRow(T("YOUR PHONE'S OWN DRIVER", "DRIVER BAWAAN HP"), cur.driver.empty(), scale) &&
        !cur.driver.empty()) {
      cur.driver.clear();
      SaveString("driver", "");
    }
    for (const PanelDriver& d : kPanelDrivers) {
      if (!PanelDriverPresent(d.file)) continue;  // no file, no row: offering it would silently fall back to the phone's driver
      if (ChoiceRow(d.name, cur.driver == d.file, scale) && cur.driver != d.file) {
        cur.driver = d.file;
        SaveString("driver", d.file);
      }
      if (cur.driver == d.file) Note("%s", ind ? d.note_id : d.note);
    }
    if (cur.driver.rfind("user:", 0) == 0) {
      Note(T("Imported driver: %s (picked in the launcher).", "Driver impor: %s (dipilih di launcher)."),
           cur.driver.c_str() + 5);
      Note("%s", T("A game that does not start with a driver goes back to your phone's own driver next time.",
                   "Game yang gagal jalan dengan sebuah driver akan kembali ke driver bawaan HP berikutnya."));
    }
    Note("%s", T("Driver packs are checked in the launcher (GRAPHICS - MORE DRIVERS).",
                 "Paket driver dicek di launcher (GRAFIS - DRIVER LAINNYA)."));
    Note("%s", T("Restart from below to go there, then press PLAY when you are done.",
                 "Restart dari bawah untuk ke sana, lalu tekan PLAY kalau sudah selesai."));
  }

  void DrawLanguage(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    SectionTitle(T("LANGUAGE", "BAHASA"), scale);
    for (const PanelLanguage& l : kPanelLanguages) {
      if (ChoiceRow(ind ? l.name_id : l.name, cur.language == l.id, scale) && cur.language != l.id) {
        cur.language = l.id;
        SaveInt("language", l.id);
      }
    }
    // The panel switches at once (it reads cur.language every frame); the game does not - it keeps the
    // language it started with until a restart, and the payload is handed to it at PLAY in the launcher.
    // Saying so here, in plain words, is the fix for a pick that looked like it did nothing.
    Note("%s", T("This panel switches at once. The game switches after a restart: press RESTART below, "
                 "then PLAY in the launcher.",
                 "Panel ini langsung berganti. Gamenya berganti setelah restart: tekan MULAI ULANG di bawah, "
                 "lalu PLAY di launcher."));
    if (cur.language == 16)
      Note("%s", T("Bahasa Indonesia loads into the game when you press PLAY in the launcher.",
                   "Bahasa Indonesia dimuat ke game saat kamu menekan PLAY di launcher."));
  }

  void DrawTouch(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    SectionTitle(T("TOUCH CONTROLS", "KONTROL SENTUH"), scale);
    GroupLabel(T("SHOW TOUCH CONTROLS", "TAMPILKAN KONTROL SENTUH"), scale);
    static const char* kTouchModes[] = {"AUTOMATIC", "ALWAYS", "OFF"};
    static const char* kTouchModesId[] = {"OTOMATIS", "SELALU", "MATI"};
    for (int i = 0; i < 3; ++i) {
      if (ChoiceRow(ind ? kTouchModesId[i] : kTouchModes[i], cur.touch_mode == i, scale) &&
          cur.touch_mode != i) {
        cur.touch_mode = i;
        SaveInt("touch_mode", i);
      }
    }
    GroupLabel(T("SIZE", "UKURAN"), scale);
    {
      int v = cur.touch_size;
      if (ImGui::SliderInt("##touch_size", &v, 60, 150, "%d%%") && v != cur.touch_size) cur.touch_size = v;
      if (ImGui::IsItemDeactivatedAfterEdit()) SaveInt("touch_size", cur.touch_size);
    }
    GroupLabel(T("OPACITY", "OPASITAS"), scale);
    {
      int v = cur.touch_opacity;
      if (ImGui::SliderInt("##touch_opacity", &v, 20, 100, "%d%%") && v != cur.touch_opacity)
        cur.touch_opacity = v;
      if (ImGui::IsItemDeactivatedAfterEdit()) SaveInt("touch_opacity", cur.touch_opacity);
    }
    if (ToggleRow(T("VIBRATE ON PRESS", "GETAR SAAT DITEKAN"), &cur.touch_vibrate))
      SaveBool("touch_vibrate", cur.touch_vibrate);
    GroupLabel(T("BUTTON STYLE", "GAYA TOMBOL"), scale);
    static const char* kButtonStyles[] = {"XBOX", "PLAYSTATION"};
    for (int i = 0; i < 2; ++i) {
      if (ChoiceRow(kButtonStyles[i], cur.touch_button_style == i, scale) && cur.touch_button_style != i) {
        cur.touch_button_style = i;
        SetButtonStyle(i);
        SaveInt("touch_button_style", i);
      }
    }
    Note("%s", T("PlayStation shows shapes (cross, circle, square, triangle) and L1 / L2 / R1 / R2; the game buttons stay the same. Applies at once - no restart.",
                 "PlayStation menampilkan bentuk (silang, lingkaran, kotak, segitiga) dan L1 / L2 / R1 / R2; tombol di game tetap sama. Langsung berlaku - tanpa restart."));
    if (ToggleRow(T("MENU TOUCH", "SENTUH MENU"), &cur.menu_touch)) {
      ApplyMenuTouchLive(s.menu_touch_was_on, cur.menu_touch);
      SaveBool("menu_touch", cur.menu_touch);
    }
    Note("%s", T("Applies when the panel closes - no restart.",
                 "Berlaku saat panel ditutup - tanpa restart."));
    Note("%s", T("Tap a menu item to pick it, tap it again to go in. Off: the touch controls show on the menus too.",
                 "Ketuk item menu untuk memilihnya, ketuk lagi untuk masuk. Mati: kontrol sentuh tampil di menu juga."));
    Note("%s", T("To move the controls, press Back in a match (MOVE TOUCH CONTROLS), or use the launcher (CONTROLS - MOVE THE CONTROLS).",
                 "Untuk memindahkan kontrol, tekan Back saat bermain (MOVE TOUCH CONTROLS), atau dari launcher (KONTROL - PINDAHKAN KONTROL)."));
  }

  void DrawMods(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    SectionTitle(T("MODS", "MOD"), scale);
    if (ToggleRow(T("USE DLC", "PAKAI DLC"), &cur.dlc)) SaveBool("dlc", cur.dlc);
    if (ToggleRow(T("USE MY SUPERSTARS", "PAKAI SUPERSTAR SAYA"), &cur.superstars))
      SaveBool("superstars", cur.superstars);
    if (ToggleRow(T("USE MY MUSIC", "PAKAI MUSIK SAYA"), &cur.music)) SaveBool("music", cur.music);
    if (ToggleRow(T("PERMANENT BLOOD", "DARAH PERMANEN"), &cur.permanent_blood)) {
      ApplyPermanentBloodLive(cur.permanent_blood);
      SaveBool("permanent_blood", cur.permanent_blood);
    }
    Note("%s", T("Applies at once - no restart: blood spilled after you flip it stays for the rest of the match.",
                 "Langsung berlaku - tanpa restart: darah yang tumpah setelah kamu mengubahnya tetap ada sampai match selesai."));
    Note("%s", T("Installing packs, songs and videos stays in the launcher (MODS).",
                 "Memasang paket, lagu, dan video tetap di launcher (MOD)."));
  }

  void DrawStorage(State& s, float scale) {
    const bool ind = s.cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    SectionTitle(T("STORAGE", "PENYIMPANAN"), scale);
    Note(T("Your files live in: %s", "Filemu ada di: %s"), s.storage_root.c_str());
    if (s.storage_free_mb >= 0) Note(T("Free space: %lld MB", "Ruang kosong: %lld MB"), s.storage_free_mb);
    if (s.storage_saves >= 0) Note(T("Saves: %d files", "Save: %d file"), s.storage_saves);
    Note("%s", T("Saves, mods, DLC and the game folder are all here. This page only shows them; it changes nothing.",
                 "Save, mod, DLC, dan folder game semuanya di sini. Halaman ini hanya menampilkan; tidak mengubah apa-apa."));
  }

  // CHEATS: one toggle per cheat, applied at once (no restart) through the live switches in src/cheats.h. The
  // tick (src/cheats_tick.h) only touches a live match, so flipping a toggle in the menus does nothing until the bell.
  void DrawCheats(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    SectionTitle(T("CHEATS", "CHEAT"), scale);
    Note("%s", T("Applies at once - no restart. Only in a match: a win with a cheat on still counts in Universe and career saves.",
                 "Langsung berlaku - tanpa restart. Hanya saat bertanding: kemenangan dengan cheat aktif tetap tercatat di save Universe dan karier."));
    if (ToggleRow(T("INFINITE FINISHER", "FINISHER TAK TERBATAS"), &cur.cheat_inf_finisher)) {
      wwe2k14::cheats::SetInfFinisher(cur.cheat_inf_finisher);
      SaveBool("cheat_inf_finisher", cur.cheat_inf_finisher);
    }
    Note("%s", T("Your finisher stock stays at 3, so a finisher is always stored. It still needs its opening in the match.",
                 "Stok finisher kamu tetap 3, jadi finisher selalu tersimpan. Finisher tetap butuh momen yang tepat di pertandingan."));
    if (ToggleRow(T("INFINITE SIGNATURE", "SIGNATURE TAK TERBATAS"), &cur.cheat_inf_signature)) {
      wwe2k14::cheats::SetInfSignature(cur.cheat_inf_signature);
      SaveBool("cheat_inf_signature", cur.cheat_inf_signature);
    }
    Note("%s", T("Your momentum meter stays full, so your signature is always ready.",
                 "Meter momentum kamu tetap penuh, jadi signature selalu siap."));
    if (ToggleRow(T("CPU PASSIVE", "CPU PASIF"), &cur.cheat_cpu_passive)) {
      wwe2k14::cheats::SetCpuPassive(cur.cheat_cpu_passive);
      SaveBool("cheat_cpu_passive", cur.cheat_cpu_passive);
    }
    Note("%s", T("The CPU wrestlers stop and stand still. Turn it off to let them fight again.",
                 "Pegulat CPU berhenti dan diam. Matikan untuk membiarkan mereka bertarung lagi."));
    if (ToggleRow(T("OMG RING BREAK", "OMG RING BREAK"), &cur.cheat_omg_ring)) {
      wwe2k14::cheats::SetOmgRing(cur.cheat_omg_ring);
      SaveBool("cheat_omg_ring", cur.cheat_omg_ring);
    }
    Note("%s", T("Arms the OMG ring break for your wrestler when the game allows it. Only super heavyweights can break the ring, and it costs 3 finisher stock.",
                 "Mengaktifkan OMG ring break untuk pegulatmu saat game mengizinkannya. Hanya super heavyweight yang bisa menghancurkan ring, dan biayanya 3 stok finisher."));
    if (ToggleRow(T("AUTO REVERSE", "AUTO REVERSE"), &cur.cheat_auto_reverse)) {
      wwe2k14::cheats::SetAutoReverse(cur.cheat_auto_reverse);
      SaveBool("cheat_auto_reverse", cur.cheat_auto_reverse);
    }
    Note("%s", T("Your wrestler reverses on his own whenever the game opens a reversal window - no trigger press needed. It only fires for a human wrestler, and only in a window the game itself opened.",
                 "Pegulatmu membalikkan serangan sendiri setiap kali game membuka jendela reversal - tanpa perlu menekan trigger. Hanya berlaku untuk pegulat manusia, dan hanya di jendela yang dibuka game sendiri."));
  }

  void DrawFooter(State& s, float scale) {
    Values& cur = s.cur;
    const bool ind = cur.language == 16;
    auto T = [&](const char* en, const char* id) { return ind ? id : en; };
    const bool dirty = RestartDirty(cur, s.opened);
    ImGui::Separator();
    // The safe action first, the destructive one last: PES's footer is Close, Save, Apply, and the panel's
    // was the reverse (RESTART first, CLOSE last).
    if (s.confirming_restart) {
      ImGui::TextWrapped("%s", T("Restarting exits the current match. Saves and mods are kept on disk - nothing is lost.",
                                 "Restart keluar dari match saat ini. Save dan mod tetap tersimpan di disk - tidak ada yang hilang."));
      if (cur.render_percent != s.opened.render_percent || EffectiveDrawHeight(cur) != EffectiveDrawHeight(s.opened))
        ImGui::TextWrapped("%s", T("The render scale changed: shaders prepare once before the game starts.",
                                   "Skala render berubah: shader disiapkan sekali sebelum game dimulai."));
      if (ImGui::Button(T("KEEP PLAYING", "LANJUT MAIN"), ImVec2(180.0f * scale, 44.0f * scale)))
        s.confirming_restart = false;
      ImGui::SameLine();
      if (ImGui::Button(T("RESTART NOW", "MULAI ULANG SEKARANG"), ImVec2(180.0f * scale, 44.0f * scale))) {
        g_restart_requested.store(true, std::memory_order_release);
        REXLOG_INFO("[wwe2k14][panel] restart asked for (settings saved)");
        g_open.store(false, std::memory_order_release);
      }
      return;
    }
    if (dirty) {
      ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 0.85f), "%s",
                         T("CHANGES SAVED - RESTART TO APPLY THEM.",
                           "PERUBAHAN TERSIMPAN - MULAI ULANG UNTUK MENERAPKANNYA."));
      // A language change is the one players misread as "nothing happened": the panel already switched,
      // the game has not. Name it here, next to the restart button.
      if (cur.language != s.opened.language)
        Note("%s", T("Language changes after a restart.", "Bahasa berganti setelah restart."));
    } else {
      Note("%s", T("Nothing to apply: the game is running these settings already.",
                   "Tidak ada yang perlu diterapkan: game sudah berjalan dengan pengaturan ini."));
    }
    if (ImGui::Button(T("CLOSE", "TUTUP"), ImVec2(180.0f * scale, 44.0f * scale)))
      g_open.store(false, std::memory_order_release);
    ImGui::SameLine();
    if (dirty) {
      if (ImGui::Button(T("RESTART", "MULAI ULANG"), ImVec2(180.0f * scale, 44.0f * scale)))
        s.confirming_restart = true;
    } else {
      if (ImGui::Button(T("RESTART ANYWAY", "MULAI ULANG SAJA"), ImVec2(180.0f * scale, 44.0f * scale)))
        s.confirming_restart = true;
    }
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
// S141 (button style): TouchOverlay.java polls this every 200 ms (like nativePanelOpen): the pad's button style for
// this run, so a change in the panel redraws the pad at once, no restart.
extern "C" JNIEXPORT jint JNICALL Java_com_unknuw_wwe2k14_unofficial_TouchOverlay_nativeButtonStyle(JNIEnv*,
                                                                                                    jclass) {
  return wwe2k14::ingame_panel::ButtonStyle();
}
#endif
