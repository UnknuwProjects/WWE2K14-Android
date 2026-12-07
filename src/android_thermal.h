#pragma once
// wwe2k14 - Session 93, idea 14 (Android only): the phone's thermal headroom (ADPF thermal API).
//
// AThermal_acquireManager / AThermal_getThermalHeadroom (android/thermal.h, API 30+; looked up in libandroid.so by dlsym, so
// the game still starts on older phones: no reading then). The headroom is a number the system forecasts: 0.0 = a cool
// device, 1.0 = the point where it throttles (severe), above 1.0 = throttling. NaN = no reading. The system wants at most one
// call a second; Tick() reads once per second.
//
// --wwe2k14_android_thermal=true (default false: nothing is read, nothing changes, nothing logged):
// - Tick() runs once per guest frame (src\android_pace.h OnFrame, from frame_stats.h) and reads the headroom every ~1 s;
//   a [pace][thermal] line every 5 s says what was read.
// - Headroom() is the latest reading for any other code (NaN until the first reading, or when the phone has none).
// - Dynamic resolution (dynamic_res.h) is told the phone is hot: headroom above kHot (0.85) for kHotSeconds (3) in a row.
//   Session 95: that no longer steps the picture down (r048 slid to 60% with frames on time); it only holds dynamic
//   resolution from probing back up (for at most 120 s after its last step) until the headroom falls under kCool (0.75).

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>  // INT_MIN, for the battery temperature's "no value yet" sentinel
#include <cmath>
#include <cstdint>

#include "dynamic_res.h"

REXCVAR_DECLARE(bool, wwe2k14_android_thermal);

#if defined(__ANDROID__)
#include <dlfcn.h>
#endif

namespace wwe2k14::android_thermal {

inline std::atomic<float> g_headroom{std::nanf("")};

// The latest headroom reading: 0 cool, 1 throttling point, NaN = none (switch off, API missing, or no reading yet).
inline float Headroom() { return g_headroom.load(std::memory_order_relaxed); }

// The battery's temperature in tenths of a degree C, pushed in from Java (GameActivity.java's battery
// broadcast -> nativeBatteryTemperature, perf_overlay.h's JNI setter): INT_MIN = no value yet. The thermal
// reader owns it because it is a thermal signal; the overlay only displays it.
inline std::atomic<int> g_battery_tenths{INT_MIN};

// The latest battery temperature in tenths of a degree C (INT_MIN = none yet).
inline int BatteryTenths() { return g_battery_tenths.load(std::memory_order_relaxed); }

class Reader {
 public:
  void Tick() {
    if (state_ == State::kOff) return;
    if (state_ == State::kUnset) {
      state_ = REXCVAR_GET(wwe2k14_android_thermal) && Load() ? State::kOn : State::kOff;
      if (state_ == State::kOff) return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now < next_) return;
    next_ = now + std::chrono::seconds(1);
    const float headroom = get_headroom_(manager_, 0);
    if (std::isnan(headroom)) {
      if (!nan_logged_) {
        nan_logged_ = true;
        REXLOG_INFO("[pace][thermal] no headroom reading yet (the system returned NaN)");
      }
      return;
    }
    g_headroom.store(headroom, std::memory_order_relaxed);
    ++reads_;
    max_ = std::max(max_, headroom);
    if (reads_ % 5 == 1) {
      REXLOG_INFO("[pace][thermal] headroom {:.2f} (max so far {:.2f}, {} reads, hot={})", headroom, max_, reads_,
                  hot_ ? "yes" : "no");
    }
    Judge(headroom);
    // Session 112: the battery's temperature, once a second with the headroom read. The Java broadcast
    // is sticky (it fires at start and on changes), so a value should arrive in the first seconds;
    // without one the battery step never fires and nothing changes.
    const int tenths = BatteryTenths();
    if (tenths != INT_MIN) {
      if (!battery_logged_) {
        battery_logged_ = true;
        REXLOG_INFO("[pace][thermal] battery {:.1f} C (first reading)", tenths / 10.0);
      }
      dynres::g_controller.OnBatteryTemp(tenths / 10.0f);
    }
  }

 private:
  enum class State { kUnset, kOn, kOff };
  static constexpr float kHot = 0.85f, kCool = 0.75f;
  static constexpr int kHotSeconds = 3;

  using AcquireFn = void* (*)();
  using HeadroomFn = float (*)(void*, int);

  bool Load() {
#if defined(__ANDROID__)
    void* lib = dlopen("libandroid.so", RTLD_NOW);
    auto acquire = lib ? reinterpret_cast<AcquireFn>(dlsym(lib, "AThermal_acquireManager")) : nullptr;
    get_headroom_ = lib ? reinterpret_cast<HeadroomFn>(dlsym(lib, "AThermal_getThermalHeadroom")) : nullptr;
    if (acquire && get_headroom_) manager_ = acquire();
    REXLOG_INFO("[pace][thermal] on: AThermal_acquireManager {}, AThermal_getThermalHeadroom {}, manager {}",
                acquire ? "found" : "missing", get_headroom_ ? "found" : "missing", manager_ ? "yes" : "no");
    return manager_ && get_headroom_;
#else
    REXLOG_INFO("[pace][thermal] --wwe2k14_android_thermal ignored: not Android");
    return false;
#endif
  }

  void Judge(float headroom) {
    if (headroom > kHot) {
      ++above_;
    } else {
      above_ = 0;
    }
    if (!hot_ && above_ >= kHotSeconds) {
      hot_ = true;
      REXLOG_INFO("[pace][thermal] hot: headroom above {:.2f} for {} s", kHot, kHotSeconds);
      // Dynamic resolution only hears about heat when its switch is on (the launcher's DYNAMIC RESOLUTION):
      // with it off the controller never runs, so there is nothing to hold back or step down.
      if (REXCVAR_GET(wwe2k14_dynamic_res)) dynres::g_controller.OnThermal(true, headroom);
    } else if (hot_ && headroom < kCool) {
      hot_ = false;
      REXLOG_INFO("[pace][thermal] cool again: headroom {:.2f}", headroom);
      if (REXCVAR_GET(wwe2k14_dynamic_res)) dynres::g_controller.OnThermal(false, headroom);
    }
  }

  State state_ = State::kUnset;
  void* manager_ = nullptr;
  HeadroomFn get_headroom_ = nullptr;
  std::chrono::steady_clock::time_point next_{};
  bool nan_logged_ = false, hot_ = false, battery_logged_ = false;
  int above_ = 0, since_step_ = 0;
  uint32_t reads_ = 0;
  float max_ = 0.0f;
};

inline Reader g_reader;

}  // namespace wwe2k14::android_thermal
