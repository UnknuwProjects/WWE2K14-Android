// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 phone launcher - the graphics presets and the FPS lock (v0.6.0).
//
// Pure (no includes beyond the standard library) so a host test can pin it:
//   tools/tests/presets_test.cpp
//
// PRESETS: five, weakest first (the PES row's order), each writing the full
// graphics config at once (the sliders then show it; the player can still
// tweak after, and the row shows CUSTOM when the settings no longer match a
// preset). AUTO is not a value bundle: it is the quality tier
// (mobile_settings.h), whose LOW start still applies on a first run. MEDIUM
// is tuned for a mid-range Mali phone (720p, 60 fps), so it runs well on
// that class and LOW is for weaker phones. RATA TANAH and RATA KANAN are the
// two ends beyond LOW and HIGH, after PES's presets (preset_potato /
// preset_maxed in UnknuwProjects/PES2018-Port-Android): the potato's scene
// at the slider's floor becomes 360p here, its crowd off becomes an empty
// arena (crowd 0), its FSR on becomes SGSR on, its 30 fps becomes frame_rate
// 3 with a 30 lock; the maxed's full scene becomes 1080p, its 4x render
// scale has no preset field here (a preset clears the slider override), its
// FSR off becomes SGSR off, its 16x filtering is texture_filter 2. PES
// fields with no 2K14 preset field are left out, not guessed: frame
// generation, the texture budget, the Testing switches, low memory, the
// shader prewarm, the performance hint, MSAA, and the heat / load rules
// (the last two are 2K14's dynamic resolution, which sits outside the
// presets by design: picking a preset never flips it).
//
//   RATA TANAH  the weakest phone of all: 360p, no crowd, no shadows /
//           depth of field / film grain, 30 fps entrances, locked to
//           30 FPS, SGSR on to sharpen the small picture back.
//   LOW     the "potato" phone: 480p, no shadows / depth of field / film
//           grain, half the crowd, 30 fps entrances, locked to 30 FPS.
//           The 30 lock (v0.6.8, run 020): a Mali-G68 phone held 60 fps
//           for ~85 s, then fell to 25-58 fps with dynamic resolution
//           already at its floor, so the 60 lock (v0.6.1) does not hold
//           on a weak phone. 60 stays pickable on the row.
//   MEDIUM  the usual look: 720p, all effects on, full crowd, 60 FPS
//           everywhere, locked to 60 FPS.
//   HIGH    for stronger phones: 1080p, 8x filtering, all effects on, full
//           crowd, 60 FPS everywhere, locked to 60 FPS. 120 FPS is not a
//           preset: it needs a 120 Hz panel, so it stays on the FPS LOCK row.
//   RATA KANAN  the strongest phone: 1080p, 16x filtering, all effects on,
//           full crowd, 60 FPS everywhere, locked to 60 FPS, SGSR off
//           (at full resolution there is nothing to upscale).
//
// FPS LOCK: the cap is the game's step rate (--wwe2k14_step_hz), NOT a pump
// cap. The live game has no FramePump (src/renderer/frame_pump.h is the
// offline rplay player only; the live game renders straight from
// src/fview/session.cpp into the swapchain). The host paces the pictures
// from the step flag (renderer_host/host_start.cpp BuildOptions: at 30 the
// game keeps its 60 updates and the host draws one picture per two
// vblanks; at 120 it draws halfway pictures when the panel can show them),
// the screen rate follows it (src/android_frame_rate.h: 30 divides 60, so
// it declares 60), and the Android pacing defaults (display-timed
// presents, the pace gate, the thermal step-down) do the rest. A lock
// holds the rate steady instead of letting it swing with the load: at 30
// the GPU gets 33 ms a picture instead of 16 ms.
//
// The lock wins over FRAME RATE's step rate while set; the entrance look
// (30 fps entrances) still follows FRAME RATE, except a 30 lock also keeps
// the entrances at 30 (a 60 fps entrance would spike the GPU the lock is
// protecting). A lock of 60 with FRAME RATE 30FPS keeps the 30 fps
// entrances and runs the matches at 60. SAFE MODE (rung 2 and up) forces
// 30 for that launch, lock or not, as it already forced frame_rate 3.
//
// LIVE vs RESTART (for the in-game settings panel, a separate task): the
// launcher passes every one of these as a launch flag, so a preset pick or
// a lock change takes effect when the game starts. The only setting the
// game's own GRAPHICS menu applies at once is the texture filter
// (src/gfx_menu.h: the SDK's anisotropic_override is read per sampler);
// the step rate needs a restart even there (its ACCEPT flags frame_rate
// changes as restart-needed), shadows and depth of field are read once
// into the start settings (src/start_settings.cpp), film grain is set once
// before the first frame (src/renderer_adapter/binder.h), and resolution /
// draw height feed the renderer and the shader store key. Crowd density is
// an SDK scene cvar whose live re-read could not be proven from this repo,
// so it stays restart-required until a device run says otherwise.
#pragma once

#include <algorithm>

namespace mlauncher {

// One preset: every field it writes. resolution / draw_height are the
// kResolutions pair (mobile_settings.h ResolutionIndex): LOW (0, 480),
// MEDIUM (0, 0) = 720p at the whole size, HIGH (1, 1080).
struct Preset {
  const char* name;
  const char* name_id;  // v0.6.2: the preset's name in Indonesian (the launcher follows the language)
  const char* note;
  const char* note_id;  // v0.6.2: the note in Indonesian; the translations match the panel's (ingame_panel.h)
  int resolution;
  int draw_height;
  int texture_filter;  // 0 standard, 1 8x, 2 16x
  bool shadows;
  bool depth_of_field;
  bool film_grain;
  int crowd_density;  // 0..100, steps of 10
  int frame_rate;     // 0 classic, 1 60 everywhere, 2 120, 3 30 everywhere
  int fps_lock;       // 0 off, else 30 / 60 / 120
  bool sgsr;
};

inline constexpr Preset kPresets[] = {
    {"RATA TANAH", "RATA TANAH",
     "For the weakest phones: the lightest settings of all - 360p, no crowd, no effects, locked to 30 FPS.",
     "Untuk HP yang paling lemah: pengaturan paling ringan - 360p, tanpa penonton, tanpa efek, dikunci 30 FPS.",
     0, 360, 0, false, false, false, 0, 3, 30, true},
    {"LOW", "RENDAH", "For weaker phones: the lightest settings, locked to 30 FPS.",
     "Untuk HP yang lebih lemah: pengaturan paling ringan, dikunci 30 FPS.", 0, 480, 0, false, false, false, 50, 3, 30, true},
    {"MEDIUM", "SEDANG", "The usual look: 720p, all effects on, locked to 60 FPS.",
     "Tampilan biasa: 720p, semua efek aktif, dikunci 60 FPS.", 0, 0, 0, true, true, true, 100, 1, 60, true},
    {"HIGH", "TINGGI", "For stronger phones: 1080p, 8x filtering, locked to 60 FPS.",
     "Untuk HP yang lebih kuat: 1080p, filter 8x, dikunci 60 FPS.", 1, 1080, 1, true, true, true, 100, 1, 60, true},
    {"RATA KANAN", "RATA KANAN",
     "For the strongest phones: 1080p, 16x filtering, every effect on, locked to 60 FPS - no upscaling.",
     "Untuk HP yang paling kuat: 1080p, filter 16x, semua efek aktif, dikunci 60 FPS - tanpa upscaling.",
     1, 1080, 2, true, true, true, 100, 1, 60, false},
};
inline constexpr int kPresetCount = int(sizeof(kPresets) / sizeof(kPresets[0]));

// The crowd LOW leaves behind (the value LeaveLow gives back when the
// player leaves LOW with the slider untouched).
inline constexpr int kLowPresetCrowd = 50;

// The crowd RATA TANAH leaves behind (0%): LeaveLow gives it back the same
// way when the slider still shows what the preset wrote.
inline constexpr int kRataTanahPresetCrowd = 0;

// The FPS LOCK choices: 0 = off (FRAME RATE decides), else the cap. Only
// rates the screen can show evenly: 30 and 60 divide the 60 Hz game
// clock, 120 is the decoupled rate for 120 Hz panels. 45 and 90 are not
// offered: neither divides 60 evenly, so the pictures would judder.
struct FpsLock {
  const char* name;
  const char* name_id;  // v0.6.2: the name in Indonesian (the launcher follows the language)
  const char* note;
  const char* note_id;  // v0.6.2: the note in Indonesian
  int value;
};
inline constexpr FpsLock kFpsLocks[] = {
    {"OFF", "MATI", "No lock: FRAME RATE decides.", "Tanpa kunci: FRAME RATE yang menentukan.", 0},
    {"30 FPS", "30 FPS", "Steadiest on a weak phone: 30 pictures a second.", "Paling stabil di HP yang lemah: 30 gambar per detik.", 30},
    {"60 FPS", "60 FPS", "The usual 60.", "60 yang biasa.", 60},
    {"120 FPS", "120 FPS", "For 120 Hz screens: 120 pictures a second.", "Untuk layar 120 Hz: 120 gambar per detik.", 120},
};
inline constexpr int kFpsLockCount = int(sizeof(kFpsLocks) / sizeof(kFpsLocks[0]));

// The lock choices the row shows for a preset (preset_index is
// PresetMatch's answer: 0 RATA TANAH, 1 LOW, 2 MEDIUM, 3 HIGH, 4 RATA
// KANAN, -1 no preset matches). RATA TANAH and LOW only offer 30 and 60:
// 30 is the lowest and the steadiest on a weak phone; OFF would let the
// rate swing and 120 needs a 120 Hz panel, so neither belongs on the two
// weakest presets. The other presets, and tweaked (CUSTOM) settings,
// offer all four.
inline bool FpsLockShown(int preset_index, int lock_value) {
  if (preset_index == 0 || preset_index == 1) return lock_value == 30 || lock_value == 60;
  return true;
}

// A lock from a hand-edited file that is not one of the choices reads as off.
inline int ClampFpsLock(int v) { return v == 30 || v == 60 || v == 120 ? v : 0; }

// v0.6.8 (LOW 30 fps default): the one-time move for a LOW tier file whose
// rate is still the untouched default. quality_tier is mobile_settings.h's:
// 0 AUTO, 1 LOW, 2 STANDARD; AUTO is LOW on every phone. STANDARD keeps
// its 60, and a rate the player picked (a preset, a row, a hand edit) stays.
inline bool Low30Applies(int quality_tier, int frame_rate, int fps_lock) {
  return quality_tier != 2 && frame_rate == 1 && fps_lock == 0;
}

// What the launcher emits for the step rate. step_hz 60 is the default
// (no flag); step_hz_entrance 0 means unset (the default 60).
struct StepFlags {
  int step_hz = 60;
  int step_hz_entrance = 0;
  bool entrance_60fps = true;
  bool step_vblank = false;
  bool texture_direct_unscaled = false;
};

// The effective step from FRAME RATE (0 classic, 1 60 everywhere, 2 120,
// 3 30 everywhere), the FPS LOCK (0 off, else the cap) and the ladder's
// SAFE MODE rung (0 normal; 2 and up force 30 for that launch). The lock
// wins over FRAME RATE's step rate; the entrance look still follows FRAME
// RATE, except a 30 lock also keeps the entrances at 30.
inline StepFlags ResolveStep(int frame_rate, int fps_lock, int rung) {
  StepFlags r;
  int lock = ClampFpsLock(fps_lock);
  if (rung >= 2) lock = 30;  // SAFE MODE forces 30 for this launch
  const int step = lock == 30 ? 30 : lock == 120 ? 120 : lock == 60 ? 60 : (frame_rate == 3 ? 30 : frame_rate == 2 ? 120 : 60);
  r.step_hz = step;
  r.entrance_60fps = !(frame_rate == 0 || frame_rate == 3 || lock == 30);
  if (step == 30) {  // the 30 mode: entrances keep their stock rate, direct texture loads
    r.step_hz_entrance = 60;
    r.texture_direct_unscaled = true;
  }
  if (step == 120) {
    r.step_hz_entrance = 120;
    r.step_vblank = true;
  }
  return r;
}

}  // namespace mlauncher
