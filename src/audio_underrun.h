// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// wwe2k14 - the game's audio producer stall log (perf fixes v0.6.1: the audio stutter).
//
// Why this exists: the game hands the device one 256-sample frame (5.33 ms at 48 kHz) at a
// time, and the SDK's SDL driver keeps at most audio_maxqframes of them ahead (8 by default,
// ~43 ms). When the game's audio producer stalls longer than that cushion, the device's
// callback finds its queue empty and plays silence - and the SDK logs that only at debug
// level, for the first 10 frames, so a phone report zip shows no audio line at all while
// the player hears the sound cut out (run 015: 2 audio lines, 0 underrun lines).
//
// This tap counts the producer's stalls instead: it runs on every submitted frame (the
// SDK's audio tap, rex/perf/audio_tap.h) and measures the wall-clock gap between frames.
// A gap over 16 ms (three missed frame periods) counts as a stall; a gap longer than the
// queue's cushion outruns even a full queue, so it is logged at once as a certain underrun.
// A one-line summary lands every ~60 s of audio, so a report zip proves clean audio too
// (zero stalls) and not just the bad runs.
//
// The tap has one slot, shared with the WAV capture (audio_capture.h): this module owns the
// registration, and forwards every frame to the capture while it is open, so the capture's
// reshoot audio keeps working with the stall log on. The audio health line's meter
// (audio_health.h, S116 AUDHEALTH) rides the same tap the same way. Do not register a second tap.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/perf/audio_tap.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>

#include "audio_capture.h"  // g_capture: forwarded every tapped frame while it is open
#include "audio_health.h"  // S116 AUDHEALTH: g_meter rides the same tap (one slot: this module owns it)

REXCVAR_DECLARE(int32_t, audio_maxqframes);

namespace wwe2k14::audio_underrun {

// A gap over this counts as a producer stall: the normal cadence is one 256-sample frame
// per 5.33 ms, so 16 ms is three missed periods, not scheduling jitter.
inline constexpr double kStallCountMs = 16.0;
// One audio frame at 48 kHz, in ms (256 samples).
inline constexpr double kFrameMs = 256.0 * 1000.0 / 48000.0;
// A summary line every this many tapped frames (~60 s of audio).
inline constexpr uint64_t kSummaryFrames = 11250;

struct State {
  std::mutex mutex;
  std::chrono::steady_clock::time_point last;
  bool have_last = false;
  uint64_t frames = 0;
  uint64_t window_frames = 0;
  uint64_t stalls = 0;
  double stalled_ms = 0.0;
  double longest_ms = 0.0;
};

inline State g_state;

// How much audio the game may hold ahead of the device, in ms (the SDK clamps the cvar
// to 4..64 frames; a stall longer than this plays silence even from a full queue).
inline double CushionMs() {
  const int32_t q = std::clamp(REXCVAR_GET(audio_maxqframes), 4, 64);
  return double(q) * kFrameMs;
}

inline void OnTap(void* user, const void* frame, uint32_t samples, uint32_t channels, uint32_t frequency) {
  auto& st = *static_cast<State*>(user);
  const auto now = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(st.mutex);
    ++st.frames;
    ++st.window_frames;
    if (st.have_last) {
      const double gap_ms = std::chrono::duration<double, std::milli>(now - st.last).count();
      if (gap_ms > kStallCountMs) {
        ++st.stalls;
        st.stalled_ms += gap_ms;
        st.longest_ms = std::max(st.longest_ms, gap_ms);
        const double cushion = CushionMs();
        if (gap_ms > cushion) {
          REXLOG_WARN(
              "[wwe2k14][audio] producer stalled {:.1f} ms (the game holds at most {:.0f} ms ahead of the "
              "device): the device played silence",
              gap_ms, cushion);
        }
      }
    }
    st.last = now;
    st.have_last = true;
    if (st.window_frames >= kSummaryFrames) {
      st.window_frames = 0;
      REXLOG_INFO("[wwe2k14][audio] stalls so far: {} gaps over {:.0f} ms between submitted audio frames, "
                  "{:.0f} ms stalled in total, longest {:.1f} ms, over {} audio frames",
                  st.stalls, kStallCountMs, st.stalled_ms, st.longest_ms, st.frames);
    }
  }
  // Outside the lock: the capture takes its own (its OnFrame is the same call the tap used to make).
  if (audio_capture::g_capture.IsOpen()) audio_capture::g_capture.OnFrame(frame, samples, channels, frequency);
  // S116 AUDHEALTH: the health line's meter rides the same tap, one frame at a time, only while armed.
  if (audio_health::g_tap_on.load(std::memory_order_relaxed))
    audio_health::g_meter.OnFrame(samples, frequency,
                                  std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count());
}

inline void Install() {
  rex::perf::audio::SetTap(OnTap, &g_state);
  REXLOG_INFO("[wwe2k14][audio] stall log on: a gap over {:.0f} ms between submitted audio frames counts as a "
              "stall (one frame is {:.2f} ms; the game holds at most {:.0f} ms ahead of the device)",
              kStallCountMs, kFrameMs, CushionMs());
}

inline void Shutdown() {
  rex::perf::audio::SetTap(nullptr, &g_state);
  std::lock_guard<std::mutex> lock(g_state.mutex);
  REXLOG_INFO("[wwe2k14][audio] stalls total: {} gaps over {:.0f} ms between submitted audio frames, {:.0f} ms "
              "stalled in total, longest {:.1f} ms, over {} audio frames",
              g_state.stalls, kStallCountMs, g_state.stalled_ms, g_state.longest_ms, g_state.frames);
}

}  // namespace wwe2k14::audio_underrun
