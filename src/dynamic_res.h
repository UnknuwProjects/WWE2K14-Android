#pragma once
// Session 73 (Jarrod's item 6, "dynamic resolution on phones"): when the game's frames run over their time for a few
// seconds (heat, a busy entrance), the NATIVE truth passes draw a step smaller (SDK gpu_native_truth_draw_height, which
// may change while running: the twins at the new size from the next frame end; the screen keeps its size), and a step
// bigger again after a while with time to spare. Steps: 100, 90, 80, 75, 67, 60% of the chosen resolution's height.
//
// Only a GPU-bound phone gains from a smaller picture. A step down that does not make the frames at least 5% faster
// means the CPU is what is slow: the step is undone and no further step down is tried for 30 s.
//
// Frames: the guest frames' times (FrameStats::OnSwap). Windows of 1 s; frames over 4x the target (loads, scene
// changes) are left out, and a window that is mostly such frames counts for nothing. Target: the game's frame time now
// (frame_word.h: 16.7 ms at 60 fps, 33.3 in 30 fps entrances and with the 30 fps choice), or
// --wwe2k14_dynamic_res_target_ms.
// Back up (fixed later in Session 73: the first version waited for frames well under the target, which never come with
// the game paced by its vblank, so it never stepped back up): a probe step up after 10 s on time; one that runs over
// comes back down, and the next probe waits twice as long (up to 2 min).
// Session 95 (PACE): heat does not step; the GPU time judges steps (see OnFrame / OnThermal).
// Perf fixes (v0.6.1): sustained heat DOES step down, but only after a full minute hot with the GPU
// near its budget (see Window) - never on the headroom reading alone, which on some phones reads
// hot from the first seconds while nothing throttles.
// Session 94: under TRUE NATIVE (wwe2k14_d3d_owned) and --wwe2k14_dynamic_res_owned=true (on since Session 94 M2b, Jarrod; the launcher's DYNAMIC RESOLUTION toggle still decides) the steps are the ratio of the owned frame's scene pass (gpu_native_owned_draw_ratio); the Android
// thermal step-down (android_thermal.h -> OnThermal) already calls this controller, so it drives the ratio too.
// Logs [wwe2k14][dynres] lines. --wwe2k14_dynamic_res=true turns it on (the phone launcher's switch, on by default).
#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "frame_word.h"  // TargetFrameMs

REXCVAR_DECLARE(bool, wwe2k14_dynamic_res);
REXCVAR_DECLARE(int32_t, wwe2k14_dynamic_res_min_percent);
REXCVAR_DECLARE(bool, wwe2k14_dynamic_res_owned);
REXCVAR_DECLARE(double, wwe2k14_dynamic_res_target_ms);
REXCVAR_DECLARE(int32_t, wwe2k14_dynamic_res_battery_temp_c);

namespace wwe2k14::dynres {

class Controller {
 public:
  // Session 95 (PACE): gpu_ms = the latest GPU frame time (frame_stats.h last_gpu_ms_, carried over frames with no fresh reading; -1 =
  // none yet) and cpu_ms = the game thread's CPU time for the frame (-1 = none). With a GPU reading the controller judges on it:
  // a step is kept when the GPU got faster even if the picture still shows 33 ms frames (vblank quantised), and no step is taken
  // while the GPU is far under the frame budget (a CPU- or wait-bound frame is not helped by a smaller picture).
  void OnFrame(double ms, double gpu_ms = -1.0, double cpu_ms = -1.0) {
    if (!REXCVAR_GET(wwe2k14_dynamic_res)) {
      // Turned off mid-run (the in-game panel's live toggle, ingame_panel.h ApplyDynamicResLive): the step
      // is given back here, or the picture would stay stepped down with nothing left to step it back up.
      // Apply is a no-op at step 0, so this runs once per off-transition. The step down's own check goes
      // with it: its subject no longer exists, and a stale one would hold off stepping for 30 s after the
      // switch is turned back on.
      if (active_ && step_ > 0) {
        check_after_down_ = false;
        battery_hot_ = false;      // Session 112: the heat step's state goes with the step, like the
        battery_stepped_ = false;  // check above - a stale one would block the next battery step.
        Apply(0, window_frames_ ? window_used_ms_ / window_frames_ : Target());
      }
      return;
    }
    if (!started_ && !Start()) return;
    const double target = Target();
    window_ms_ += ms;
    if (ms > 4.0 * target) {
      ++window_skipped_;
    } else {
      window_used_ms_ += ms;
      ++window_frames_;
      if (gpu_ms > 0.0) {
        window_gpu_ms_ += gpu_ms;
        ++window_gpu_n_;
      }
      if (cpu_ms >= 0.0) {
        window_cpu_ms_ += cpu_ms;
        ++window_cpu_n_;
      }
    }
    if (window_ms_ < 1000.0) return;
    const bool loading = window_skipped_ * 4 > window_frames_ + window_skipped_;
    const double avg = window_frames_ ? window_used_ms_ / window_frames_ : 0.0;
    const double avg_gpu = window_gpu_n_ * 2 > window_frames_ ? window_gpu_ms_ / window_gpu_n_ : -1.0;
    const double avg_cpu = window_cpu_n_ * 2 > window_frames_ ? window_cpu_ms_ / window_cpu_n_ : -1.0;
    window_ms_ = window_used_ms_ = window_gpu_ms_ = window_cpu_ms_ = 0.0;
    window_frames_ = window_skipped_ = window_gpu_n_ = window_cpu_n_ = 0;
    if (loading || avg <= 0.0) return;
    Window(avg, target, avg_gpu, avg_cpu);
  }

  // Session 93 (android_thermal.h, --wwe2k14_android_thermal): the phone says it is hot or cool again.
  // Session 95 (PACE): heat no longer steps the picture down on its own (r048 read 0.93-0.95 from second 3 and went to 60% with frames on
  // time). Hot only holds the picture from probing back up, for at most kHotHoldWindows seconds after the last step; only late
  // frames (the normal over-target path in Window) step down. Perf fixes (v0.6.1, issue #501): sustained heat steps down
  // again, but only after kHotStepSeconds of it with the GPU near its budget (Window counts the hot windows) - one step per
  // minute, judged like any other step. Only heard when the switch is on: android_thermal.h gates the call, and this
  // method guards itself the same way OnFrame does, so a caller that forgets still changes nothing.
  void OnThermal(bool hot, float headroom) {
    if (!REXCVAR_GET(wwe2k14_dynamic_res)) return;
    if (hot != thermal_hot_) {
      REXLOG_INFO("[wwe2k14][dynres] phone {} (headroom {:.2f}): {}", hot ? "hot" : "cool again", headroom,
                  hot ? "no probe back up for up to 120 s after a step; frames decide steps"
                      : "probing back up is free again");
    }
    thermal_hot_ = hot;
  }

  // Session 112 (thermal-aware dynamic resolution, the PES 2018 pattern): the battery's temperature, pushed in
  // from Java once a second by the thermal reader (android_thermal.h, GameActivity.java's battery broadcast),
  // steps the picture down one level when the battery reaches wwe2k14_dynamic_res_battery_temp_c (default 42 C)
  // and frees it to probe back up once the battery cools 2 C below that. One step per hot episode, and the
  // frame path still steps further when the frames run over. Unlike the headroom signal - which reads hot from
  // the first seconds while nothing throttles (Session 95) - the battery is a physical temperature that takes
  // minutes to rise, so no minute-long gate is needed before stepping. The step is NOT judged by
  // check_after_down_ (see Window): that judge measures frame/GPU speed, but a heat step sheds GPU work
  // (fewer pixels shaded), which cools the phone even when the vblank-quantised frame time cannot drop.
  void OnBatteryTemp(float celsius) {
    if (!REXCVAR_GET(wwe2k14_dynamic_res)) {
      battery_hot_ = false;
      battery_stepped_ = false;
      return;
    }
    const float limit = float(REXCVAR_GET(wwe2k14_dynamic_res_battery_temp_c));
    if (!battery_hot_ && celsius >= limit) {
      battery_hot_ = true;
      REXLOG_INFO("[wwe2k14][dynres] battery {:.1f} C at or above {} C: one step down while hot", celsius,
                  int(limit));
    } else if (battery_hot_ && celsius < limit - kBatteryHysteresisC) {
      battery_hot_ = false;
      battery_stepped_ = false;
      REXLOG_INFO("[wwe2k14][dynres] battery {:.1f} C below {} C: heat step released, probing back up is free again",
                  celsius, int(limit - kBatteryHysteresisC));
    }
  }

 private:
  static constexpr double kSteps[] = {1.0, 0.9, 0.8, 0.75, 2.0 / 3.0, 0.6};
  static constexpr int kStepCount = int(sizeof(kSteps) / sizeof(kSteps[0]));

  bool Start() {
    started_ = true;
    const std::string native = rex::cvar::GetFlagByName("gpu_native");
    const std::string truth = rex::cvar::GetFlagByName("gpu_native_truth");
    // Session 94: TRUE NATIVE (wwe2k14_d3d_owned, src\d3d_owned.h) has no truth path - there the sink is the owned frame's scene-pass ratio
    // (SDK gpu_native_owned_draw_ratio, read once per frame: the scene pass is drawn into images of that fraction of its size and brought
    // up by a blit at its copies). The controller above is the same.
    owned_ = rex::cvar::GetFlagByName("wwe2k14_d3d_owned") == "true" && REXCVAR_GET(wwe2k14_dynamic_res_owned);
    if (!owned_ && (native != "2" || truth != "true")) {
      REXLOG_INFO("[wwe2k14][dynres] off: needs NATIVE truth frames (gpu_native {}, truth {})", native, truth);
      active_ = false;
      return false;
    }
    int scale = 1;
    try { scale = std::max(1, std::stoi(rex::cvar::GetFlagByName("resolution_scale"))); } catch (...) {}
    int chosen = 0;
    // (Session 95: read under TRUE NATIVE too - the SDK's scene-pass ratio is this row's height x our step, so a step is a fraction of the chosen row in both modes.)
    try { chosen = std::stoi(rex::cvar::GetFlagByName("gpu_native_truth_draw_height")); } catch (...) {}
    full_ = 720 * scale;
    base_ = chosen > 0 && chosen < full_ ? chosen : full_;
    chosen_flag_ = chosen;
    const int min_percent = REXCVAR_GET(wwe2k14_dynamic_res_min_percent);
    lowest_ = 0;
    while (lowest_ + 1 < kStepCount && kSteps[lowest_ + 1] * 100.0 >= min_percent - 0.01) ++lowest_;
    // (Session 95: the SDK's ratio stops at half the whole size - no step below it, so 360P has no steps and 480P / 540P fewer.)
    while (owned_ && lowest_ > 0 && base_ * kSteps[lowest_] < full_ * 0.5 - 0.01) --lowest_;
    active_ = true;
    REXLOG_INFO("[wwe2k14][dynres] on ({}): {} rows (of {}), steps down to {}%, target {:.1f} ms", owned_ ? "TRUE NATIVE, gpu_native_owned_draw_ratio" : "native truth, gpu_native_truth_draw_height",
                base_, full_, int(std::lround(kSteps[lowest_] * 100.0)), Target());
    return true;
  }

 public:
  // Session 73: the truth passes' draw height now (frame_stats.h's CSV): the step's rows while dynamic resolution
  // runs, else the chosen draw height (0 = the whole size).
  int Rows() const {
    if (active_) return Height(step_);
    if (rows_flag_ < -1) {
      try { rows_flag_ = std::stoi(rex::cvar::GetFlagByName("gpu_native_truth_draw_height")); } catch (...) {
        rows_flag_ = 0;
      }
    }
    return rows_flag_;
  }

 private:
  double Target() const {
    const double forced = REXCVAR_GET(wwe2k14_dynamic_res_target_ms);
    if (forced > 0.0) return forced;
    // The game's frame-rate word now (frame_word.h): 30 fps entrances with "60 matches, 30 entrances" are on time at
    // 33 ms, not over a 16.7 ms budget.
    return TargetFrameMs();
  }

  void Window(double avg, double target, double avg_gpu, double avg_cpu) {
    ++windows_;
    if (hold_ > 0) --hold_;
    if (cooldown_ > 0) {
      --cooldown_;
      return;
    }
    // A step down checked against the frames before it.
    if (check_after_down_) {
      check_after_down_ = false;
      // Session 95: judged on the GPU's time when both sides have it (a 33 ms frame cannot show a gain the vblank hides).
      // Review fix: a GPU far under the budget drops with any smaller picture, so there the frames judge (a CPU-limited phone must not slide down).
      const bool by_gpu = avg_gpu > 0.0 && before_down_gpu_ms_ >= target * kGpuNearFraction;
      const double after = by_gpu ? avg_gpu : avg, before = by_gpu ? before_down_gpu_ms_ : before_down_ms_;
      if (after > before * 0.95) {
        REXLOG_INFO("[wwe2k14][dynres] {:.1f} ms after the step down vs {:.1f} before ({}): not the GPU - back to {} rows, "
                    "no step down for 30 s",
                    after, before, by_gpu ? "GPU" : "frames", Height(step_ - 1));
        Apply(step_ - 1, avg);
        hold_ = 30;
        cooldown_ = 2;
        over_ = under_ = 0;
        return;
      }
    }
    // Perf fixes (v0.6.1): a window counts as over when the frames run over OR the GPU does. The frame
    // average is vblank-quantised - a paced 60 fps game shows ~17 ms frames even with the GPU saturated -
    // so a GPU over its frame budget is the same overload with the frames hiding it. Without a GPU
    // reading (stamps off) this is exactly the old frames-only rule.
    const bool gpu_over = avg_gpu > target;
    over_ = (avg > target * 1.12 || gpu_over) ? over_ + 1 : 0;
    // On time. (Frames cannot come faster than the target: the game waits for its vblank, so time to spare never shows
    // in frame times. A step up is a probe instead: after probe_wait_ windows on time, one step up; a probe that runs
    // over within kProbeWindows windows comes back down and the next waits twice as long, up to kProbeWaitMax.)
    // Perf fixes (v0.6.1): on time means the frames AND the GPU (a GPU over its budget must not be probed
    // back up while it is still over - that would only pump the resolution down and up again). No GPU
    // reading (avg_gpu < 0): frames decide, as before.
    under_ = (avg <= target * 1.03 && avg_gpu <= target) ? under_ + 1 : 0;
    if (probe_left_ > 0) --probe_left_;
    // Session 95: with a GPU reading far under the frame budget the GPU is not what is late: no step down (the check above
    // would only undo it; on-time frames never start a step anyway, late frames do).
    const bool gpu_light = avg_gpu > 0.0 && avg_gpu < target * kGpuLightFraction;
    if (over_ >= 2 && gpu_light && !light_logged_) {
      light_logged_ = true;
      REXLOG_INFO("[wwe2k14][dynres] frames {:.1f} ms over {:.1f} but the GPU needs {:.1f} ms (CPU {:.1f}): not the GPU, "
                  "no step down", avg, target, avg_gpu, avg_cpu);
    } else if (!gpu_light) {
      light_logged_ = false;
    }
    // Perf fixes (v0.6.1, issue #501): count sustained heat in whole windows (~1 s each). Hot means the
    // thermal reader said so (it already debounces: 3 s over 0.85); a cool window restarts the count. The
    // step needs a full minute hot AND the GPU near its budget - headroom alone never steps (Session 95: this
    // phone reads 1.03-1.16 from second 3 while nothing throttles), and a GPU with room never steps.
    if (thermal_hot_) ++hot_windows_; else hot_windows_ = 0;
    const bool thermal_step_down = hot_windows_ >= kHotStepSeconds && avg_gpu >= target * kGpuNearFraction;
    if (over_ >= 2 && step_ < lowest_ && hold_ == 0 && !gpu_light) {
      if (probe_left_ > 0) {
        probe_wait_ = std::min(probe_wait_ * 2, kProbeWaitMax);
        REXLOG_INFO("[wwe2k14][dynres] the step up ran over: back down, next try after {} s", probe_wait_);
        probe_left_ = 0;
      }
      before_down_ms_ = avg;
      before_down_gpu_ms_ = avg_gpu;
      check_after_down_ = true;
      Apply(step_ + 1, avg);
      cooldown_ = 1;
      over_ = under_ = 0;
    } else if (thermal_step_down && step_ < lowest_ && hold_ == 0 && probe_left_ == 0) {
      // Perf fixes (v0.6.1, issue #501): sustained heat steps down - one step, then the counter restarts,
      // so the next step needs another full minute hot. Judged like any other step (check_after_down undoes
      // it when it does not make things >= 5% faster). Not a second step in the same window as a normal one.
      hot_windows_ = 0;
      before_down_ms_ = avg;
      before_down_gpu_ms_ = avg_gpu;
      check_after_down_ = true;
      REXLOG_INFO("[wwe2k14][dynres] hot for {} s and the GPU needs {:.1f} ms of {:.1f}: one step down",
                  kHotStepSeconds, avg_gpu, target);
      Apply(step_ + 1, avg);
      cooldown_ = 1;
      over_ = under_ = 0;
    } else if (battery_hot_ && !battery_stepped_ && step_ < lowest_ && hold_ == 0 && probe_left_ == 0) {
      // Session 112: the battery reached its limit (OnBatteryTemp) - one step down, now, without the
      // minute-long wait the headroom step needs: the battery is a physical temperature, not a forecast
      // that reads hot from the first seconds. Only once per hot episode. Unlike a frame step it is NOT
      // judged by check_after_down_: that judge measures frame/GPU speed, but a heat step sheds GPU work
      // (fewer pixels shaded), which cools the phone even when the vblank-quantised frame time cannot
      // drop - judging it would undo every heat step taken while the frames are on time, which is exactly
      // when one is needed. The probe-up below puts the step back once the battery cools.
      battery_stepped_ = true;
      Apply(step_ + 1, avg);
      cooldown_ = 1;
      over_ = under_ = 0;
    } else if (under_ >= probe_wait_ && step_ > 0 && !battery_hot_ &&
               !(thermal_hot_ && windows_ - last_step_window_ < kHotHoldWindows)) {
      Apply(step_ - 1, avg);
      probe_left_ = kProbeWindows;
      cooldown_ = 1;
      over_ = under_ = 0;
    } else if (probe_left_ == 1 && over_ == 0) {
      probe_wait_ = kProbeWaitStart;  // the step up held
    }
  }

  static constexpr int kProbeWaitStart = 10, kProbeWaitMax = 120, kProbeWindows = 4;
  static constexpr int kHotStepSeconds = 60;  // Perf fixes (v0.6.1, issue #501): heat must hold this long before it steps down
  static constexpr uint64_t kHotHoldWindows = 120;  // Session 95: windows are ~1 s
  static constexpr double kGpuNearFraction = 0.8;  // Session 95: GPU at or over 80% of the budget before a step = GPU time judges it
  static constexpr double kGpuLightFraction = 0.5;  // Session 95: GPU under half the frame budget = not GPU-bound
  static constexpr float kBatteryHysteresisC = 2.0f;  // Session 112: step back up only 2 C below the limit

  int Height(int step) const {
    const int h = int(std::lround(base_ * kSteps[step] / 2.0)) * 2;
    return std::clamp(h, 2, full_);
  }

  void Apply(int step, double avg) {
    step = std::clamp(step, 0, lowest_);
    if (step == step_) return;
    const int old_rows = Height(step_);
    step_ = step;
    last_step_window_ = windows_;
    const int rows = Height(step_);
    // The full height as 0 (the resolution scale's own size: no draw twins), as the launcher gives it.
    const int flag = step_ == 0 ? chosen_flag_ : (rows >= full_ ? 0 : rows);
    if (owned_) {
      char ratio[16];
      std::snprintf(ratio, sizeof(ratio), "%.4f", kSteps[step_]);
      rex::cvar::SetFlagByName("gpu_native_owned_draw_ratio", ratio);  // (the SDK reads it at the next frame's first owned pass)
    } else {
      rex::cvar::SetFlagByName("gpu_native_truth_draw_height", std::to_string(flag));
    }
    ++changes_;
    REXLOG_INFO("[wwe2k14][dynres] {} -> {} rows ({}%; frames {:.1f} ms, target {:.1f}); change {}", old_rows, rows,
                int(std::lround(kSteps[step_] * 100.0)), avg, Target(), changes_);
  }

  bool started_ = false, active_ = false, owned_ = false;  // Session 94: owned_ = TRUE NATIVE, the ratio sink
  mutable int rows_flag_ = -2;  // Session 73: Rows() without dynamic resolution (read once)
  int full_ = 720, base_ = 720, chosen_flag_ = 0, lowest_ = 0, step_ = 0;
  double window_ms_ = 0.0, window_used_ms_ = 0.0;
  int window_frames_ = 0, window_skipped_ = 0;
  double window_gpu_ms_ = 0.0, window_cpu_ms_ = 0.0;  // Session 95
  int window_gpu_n_ = 0, window_cpu_n_ = 0;
  uint64_t last_step_window_ = 0;
  double before_down_gpu_ms_ = 0.0;
  bool light_logged_ = false;
  int over_ = 0, under_ = 0, cooldown_ = 0, hold_ = 0, hot_windows_ = 0;  // hot_windows_: perf fixes (v0.6.1) - consecutive hot windows
  int probe_wait_ = kProbeWaitStart, probe_left_ = 0;
  bool check_after_down_ = false;
  bool thermal_hot_ = false;  // Session 93: android_thermal.h
  bool battery_hot_ = false;      // Session 112: the battery reached its limit (OnBatteryTemp)
  bool battery_stepped_ = false;  // Session 112: the battery step already fired this hot episode
  double before_down_ms_ = 0.0;
  uint64_t windows_ = 0, changes_ = 0;
};

inline Controller g_controller;

}  // namespace wwe2k14::dynres
