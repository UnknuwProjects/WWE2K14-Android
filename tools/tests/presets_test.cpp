// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// v0.6.0: the graphics presets and the FPS lock (src\launcher_mobile\presets.h).
// Pure: the preset values, the lock choices, and the step mapping (ResolveStep)
// that the launcher's flag building uses. Each case is a planted twin where
// it matters: the same frame rate with the lock off, at 30, at 60, at 120,
// and under SAFE MODE. 0 game runs.
//   pwsh -NoProfile -File tools\tests\presets_test.ps1
#include <cstdio>
#include <cstring>

#include "launcher_mobile/presets.h"

using namespace mlauncher;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s\n", what);
}
static void CheckStep(int frame_rate, int fps_lock, int rung, int want_hz, int want_entrance_hz, bool want_60fps,
                      bool want_vblank, bool want_direct, const char* what) {
  const StepFlags s = ResolveStep(frame_rate, fps_lock, rung);
  char b[160];
  std::snprintf(b, sizeof b, "%s (got step %d entrance_hz %d 60fps %d vblank %d direct %d)", what, s.step_hz,
                s.step_hz_entrance, int(s.entrance_60fps), int(s.step_vblank), int(s.texture_direct_unscaled));
  Check(s.step_hz == want_hz && s.step_hz_entrance == want_entrance_hz && s.entrance_60fps == want_60fps &&
            s.step_vblank == want_vblank && s.texture_direct_unscaled == want_direct,
        b);
}

int main() {
  // ---- the preset table: five presets, weakest first - RATA TANAH / LOW / MEDIUM / HIGH / RATA KANAN
  Check(kPresetCount == 5, "five presets");
  Check(std::strcmp(kPresets[0].name, "RATA TANAH") == 0 && std::strcmp(kPresets[1].name, "LOW") == 0 &&
            std::strcmp(kPresets[2].name, "MEDIUM") == 0 && std::strcmp(kPresets[3].name, "HIGH") == 0 &&
            std::strcmp(kPresets[4].name, "RATA KANAN") == 0,
        "preset names RATA TANAH / LOW / MEDIUM / HIGH / RATA KANAN");
  // RATA TANAH (PES potato): 360p, no crowd, no effects, 30 fps entrances, locked to 30, SGSR on
  {
    const Preset& p = kPresets[0];
    Check(p.resolution == 0 && p.draw_height == 360 && p.texture_filter == 0 && !p.shadows && !p.depth_of_field &&
              !p.film_grain && p.crowd_density == 0 && p.frame_rate == 3 && p.fps_lock == 30 && p.sgsr,
          "RATA TANAH: 360p, standard filter, no shadows / DoF / film grain, crowd 0, frame_rate 3, lock 30, SGSR");
  }
  // LOW ("potato"): 480p, no effects, half the crowd, 30 fps entrances, locked to 30
  {
    const Preset& p = kPresets[1];
    Check(p.resolution == 0 && p.draw_height == 480 && p.texture_filter == 0 && !p.shadows && !p.depth_of_field &&
              !p.film_grain && p.crowd_density == 50 && p.frame_rate == 3 && p.fps_lock == 30 && p.sgsr,
          "LOW: 480p, standard filter, no shadows / DoF / film grain, crowd 50, frame_rate 3, lock 30, SGSR");
  }
  // MEDIUM: 720p at the whole size, all effects on, full crowd, 60 everywhere, locked to 60
  {
    const Preset& p = kPresets[2];
    Check(p.resolution == 0 && p.draw_height == 0 && p.texture_filter == 0 && p.shadows && p.depth_of_field &&
              p.film_grain && p.crowd_density == 100 && p.frame_rate == 1 && p.fps_lock == 60 && p.sgsr,
          "MEDIUM: 720p, standard filter, all effects on, crowd 100, frame_rate 1, lock 60, SGSR");
  }
  // HIGH: 1080p, 8x filtering, all effects on, full crowd, 60 everywhere, locked to 60
  {
    const Preset& p = kPresets[3];
    Check(p.resolution == 1 && p.draw_height == 1080 && p.texture_filter == 1 && p.shadows && p.depth_of_field &&
              p.film_grain && p.crowd_density == 100 && p.frame_rate == 1 && p.fps_lock == 60 && p.sgsr,
          "HIGH: 1080p, 8x filter, all effects on, crowd 100, frame_rate 1, lock 60, SGSR");
  }
  // RATA KANAN (PES maxed): 1080p, 16x filtering, all effects on, full crowd, 60 everywhere, locked to 60, SGSR off
  {
    const Preset& p = kPresets[4];
    Check(p.resolution == 1 && p.draw_height == 1080 && p.texture_filter == 2 && p.shadows && p.depth_of_field &&
              p.film_grain && p.crowd_density == 100 && p.frame_rate == 1 && p.fps_lock == 60 && !p.sgsr,
          "RATA KANAN: 1080p, 16x filter, all effects on, crowd 100, frame_rate 1, lock 60, SGSR off");
  }
  Check(kRataTanahPresetCrowd == 0, "RATA TANAH leaves the crowd at 0%");
  // Every preset's crowd is a 10% step (the slider rounds to them) and its
  // frame_rate / lock are values the launcher accepts.
  for (int i = 0; i < kPresetCount; ++i) {
    char b[96];
    std::snprintf(b, sizeof b, "preset %d: crowd a 10%% step, frame_rate 0..3, lock a real choice", i);
    Check(kPresets[i].crowd_density % 10 == 0 && kPresets[i].frame_rate >= 0 && kPresets[i].frame_rate <= 3 &&
              ClampFpsLock(kPresets[i].fps_lock) == kPresets[i].fps_lock,
          b);
  }
  Check(kLowPresetCrowd == 50, "LOW leaves the crowd at 50%");
  // ---- the lock choices: off, 30, 60, 120 — and nothing that judders
  Check(kFpsLockCount == 4, "four lock choices");
  Check(kFpsLocks[0].value == 0 && kFpsLocks[1].value == 30 && kFpsLocks[2].value == 60 && kFpsLocks[3].value == 120,
        "lock choices OFF / 30 / 60 / 120");
  Check(ClampFpsLock(0) == 0 && ClampFpsLock(30) == 30 && ClampFpsLock(60) == 60 && ClampFpsLock(120) == 120,
        "the four choices clamp to themselves");
  Check(ClampFpsLock(45) == 0 && ClampFpsLock(90) == 0 && ClampFpsLock(-1) == 0 && ClampFpsLock(999) == 0,
        "a lock that is not a choice reads as off");
  // ---- RATA TANAH and LOW offer 30 and 60 only on the FPS LOCK row; the rest offer all four
  Check(FpsLockShown(0, 30) && FpsLockShown(0, 60) && !FpsLockShown(0, 0) && !FpsLockShown(0, 120),
        "RATA TANAH offers 30 and 60 only (30 is the lowest)");
  Check(FpsLockShown(1, 30) && FpsLockShown(1, 60) && !FpsLockShown(1, 0) && !FpsLockShown(1, 120),
        "LOW offers 30 and 60 only (30 is the lowest)");
  Check(FpsLockShown(2, 0) && FpsLockShown(2, 30) && FpsLockShown(2, 60) && FpsLockShown(2, 120),
        "MEDIUM offers all four lock choices");
  Check(FpsLockShown(3, 0) && FpsLockShown(3, 30) && FpsLockShown(3, 60) && FpsLockShown(3, 120),
        "HIGH offers all four lock choices");
  Check(FpsLockShown(4, 0) && FpsLockShown(4, 30) && FpsLockShown(4, 60) && FpsLockShown(4, 120),
        "RATA KANAN offers all four lock choices");
  Check(FpsLockShown(-1, 0) && FpsLockShown(-1, 30) && FpsLockShown(-1, 60) && FpsLockShown(-1, 120),
        "CUSTOM (no preset match) offers all four lock choices");
  // ---- v0.6.8: LOW starts at 30 fps; MEDIUM / HIGH keep 60
  CheckStep(kPresets[0].frame_rate, kPresets[0].fps_lock, 0, 30, 60, false, false, true,
            "RATA TANAH preset resolves to 30 steps, stock entrances, direct loads");
  CheckStep(kPresets[1].frame_rate, kPresets[1].fps_lock, 0, 30, 60, false, false, true,
            "LOW preset resolves to 30 steps, stock entrances, direct loads");
  CheckStep(kPresets[2].frame_rate, kPresets[2].fps_lock, 0, 60, 0, true, false, false,
            "MEDIUM preset still resolves to 60 everywhere");
  CheckStep(kPresets[3].frame_rate, kPresets[3].fps_lock, 0, 60, 0, true, false, false,
            "HIGH preset still resolves to 60 everywhere");
  CheckStep(kPresets[4].frame_rate, kPresets[4].fps_lock, 0, 60, 0, true, false, false,
            "RATA KANAN preset still resolves to 60 everywhere");
  // ---- v0.6.8: the one-time LOW 30 fps move (Low30Applies): only a LOW tier
  // file whose rate is still the untouched default moves.
  Check(Low30Applies(0, 1, 0) && Low30Applies(1, 1, 0),
        "LOW 30 applies: AUTO and LOW tiers with the untouched default rate");
  Check(!Low30Applies(2, 1, 0), "LOW 30 does not apply: STANDARD keeps its 60");
  Check(!Low30Applies(0, 3, 30) && !Low30Applies(0, 3, 60) && !Low30Applies(0, 1, 60) &&
            !Low30Applies(0, 1, 30) && !Low30Applies(0, 2, 0) && !Low30Applies(0, 0, 0),
        "LOW 30 does not apply: a rate the player picked stays");
  // ---- the step mapping with no lock: FRAME RATE alone, as before
  CheckStep(0, 0, 0, 60, 0, false, false, false, "STANDARD, no lock: 60, 30 fps entrances");
  CheckStep(1, 0, 0, 60, 0, true, false, false, "60FPS ENTRANCES, no lock: 60 everywhere");
  CheckStep(2, 0, 0, 120, 120, true, true, false, "120FPS, no lock: 120 steps, vblank");
  CheckStep(3, 0, 0, 30, 60, false, false, true, "30FPS, no lock: 30 steps, stock entrances, direct loads");
  // ---- the lock wins over FRAME RATE's step rate
  CheckStep(1, 30, 0, 30, 60, false, false, true, "lock 30 over 60FPS: 30, entrances held at 30 too");
  CheckStep(0, 30, 0, 30, 60, false, false, true, "lock 30 over STANDARD: 30");
  CheckStep(1, 60, 0, 60, 0, true, false, false, "lock 60 over 60FPS: 60");
  CheckStep(3, 60, 0, 60, 0, false, false, false, "lock 60 over 30FPS: matches 60, entrances keep the 30 look");
  CheckStep(2, 60, 0, 60, 0, true, false, false, "lock 60 over 120FPS: the lock wins, no tween");
  CheckStep(1, 120, 0, 120, 120, true, true, false, "lock 120 over 60FPS: 120 steps, vblank");
  CheckStep(0, 120, 0, 120, 120, false, true, false, "lock 120 over STANDARD: matches 120, entrances keep the 30 look");
  CheckStep(1, 45, 0, 60, 0, true, false, false, "a lock that is not a choice reads as off");
  // ---- SAFE MODE forces 30 for that launch, lock or not
  CheckStep(1, 0, 2, 30, 60, false, false, true, "SAFE MODE step 2, no lock: 30");
  CheckStep(1, 60, 2, 30, 60, false, false, true, "SAFE MODE step 2 beats a 60 lock: 30");
  CheckStep(1, 120, 2, 30, 60, false, false, true, "SAFE MODE step 2 beats a 120 lock: 30");
  CheckStep(1, 0, 1, 60, 0, true, false, false, "SAFE MODE step 1 leaves the rate alone");

  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
