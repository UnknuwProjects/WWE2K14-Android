// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// S175: the entrance watchdog. Pure (standard library only), so a host
// test can pin it: tools/tests/entrance_watchdog_test.cpp. The evaluator
// that feeds it lives in frame_stats.h (FrameStats::OnSwap, the guest
// thread); the two draw paths read the latch (renderer_host/scene_host.cpp
// and renderer_adapter/live.cpp).
//
// Why: a reported phone (Infinix X6873, Mali-G615) sat in a 60 fps
// entrance for over a minute with the guest still running at 54-60 fps
// and the audio clean, while presents collapsed from 42 a second to
// about 2. The same phone plays at a 30 fps lock. The cause is not
// isolated yet (preset, crowd and resolution all differed between the
// stuck session and the healthy one), so this is a safety net, not a
// claimed fix: it only fires in a state that is already broken, and its
// one action is the proven decoupled-30 draw rate (one host picture per
// two vblanks, the guest keeps its 60 updates) latched for the session,
// plus the next entrance back at the stock 30. The saved settings are
// never rewritten, so the next launch returns to the player's choice
// and the watchdog guards it again.
//
// The trigger is an AND of three, never an OR: a long entrance alone is
// legitimate (tag teams, back-to-back entrances, a Rumble), and a brief
// present dip alone is a load hitch. All three together are the reported
// pattern: the entrance scene up continuously for over 45 s, fewer than
// 150 presents in the last 10 s, and over 500 guest frames in the same
// 10 s (the game alive, the host starved - a pause, a backgrounded app
// or a total thermal stall drops the guest too and never fires this).
// 45 s also means the entrance heartbeat probe has gathered its lines
// before anything intervenes.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace wwe2k14::entrance_watchdog {

// The trigger, as named constants so the test pins the exact lines.
inline constexpr int64_t kEntranceStuckMs = 45000;   // the entrance scene, continuously, over this
inline constexpr int64_t kWindowMs = 10000;          // the rolling present / guest window
inline constexpr uint64_t kMaxPresentsInWindow = 150;  // fire below this many presents in the window
inline constexpr uint64_t kMinGuestFramesInWindow = 500;  // fire above this many guest frames in the window
inline constexpr uint32_t kFallbackDrawVblanks = 2;  // one host picture per two vblanks (the decoupled 30)

// Set once at host start (renderer_host/host_start.cpp BuildOptions, the
// one place that knows the requested step rate, the draw rate and the
// tween together): this launch runs 60 fps entrances with no decoupled
// 30 and no 120 tween, so halving the host draw rate is a real fallback.
// A 30 lock and a 120 tween are never eligible. Read by the evaluator;
// never re-derived from cvars there (host start clears the step cvars
// in the 120 mode, so they no longer tell 60 from 120).
inline std::atomic<bool> g_entrance_watchdog_eligible{false};

// The session latch: set by the evaluator when the watchdog fires, read
// once per host tick by both draw paths. It never clears inside a
// session (no oscillation, and the match after a stuck entrance keeps
// the half draw rate too); a new launch starts clear.
inline std::atomic<bool> g_entrance_fallback30{false};

// Eligibility, decided once at host start from the values decided there.
inline bool Eligible(bool entrance_60fps, uint32_t draw_vblanks, bool tween_wanted) {
  return entrance_60fps && draw_vblanks <= 1 && !tween_wanted;
}

// The draw rate a tick uses: the launch's own, raised to the fallback
// while the latch is set. A launch already drawing slower keeps its rate.
inline uint32_t EffectiveDrawVblanks(uint32_t draw_vblanks, bool fallback30) {
  const uint32_t raised = fallback30 ? kFallbackDrawVblanks : 0u;
  return draw_vblanks > raised ? draw_vblanks : raised;
}

struct Facts {
  bool eligible = false;          // g_entrance_watchdog_eligible
  bool enabled = false;           // the kill switch (--wwe2k14_entrance_watchdog, default on)
  int64_t entrance_ms = 0;        // the entrance scene, continuously, for this long
  uint64_t presents_window = 0;   // presents in the last kWindowMs
  uint64_t guest_window = 0;      // guest frames in the same window
  bool start_pending = false;     // the scene start is still held behind its loading card
  bool device_lost = false;       // that path has its own message; halving draws helps nothing
  bool det_or_scripted = false;   // det / replay / input-script runs are never intervened in
  bool already_fallback = false;  // the latch is set: fire once a session, never twice
};

// Fire only on the whole pattern at once. A pending scene start defers
// (the evaluator asks again a second later): while the start is held
// behind the loading card, halving the host pictures would slow the
// idle, finished frame the gate is waiting for.
inline bool Decide(const Facts& f) {
  return f.eligible && f.enabled && !f.already_fallback && !f.start_pending && !f.device_lost &&
         !f.det_or_scripted && f.entrance_ms > kEntranceStuckMs &&
         f.presents_window < kMaxPresentsInWindow && f.guest_window > kMinGuestFramesInWindow;
}

// The 1 Hz evaluator state (guest thread only, frame_stats.h). It keeps
// the last 11 one-second samples (time, presents, guest frame, entrance
// phase), the continuous-entrance timer, the once-a-session armed line
// and the one follow-up line 10 s after firing. The follow-up is the
// diagnostic: presents back near 30 a second means the host draw load
// was the cause; still starved means a per-frame stall elsewhere.
struct Tracker {
  enum class Action { kNone, kArmed, kFired, kFollowUp };
  struct Result {
    Action action = Action::kNone;
    int64_t entrance_ms = 0;      // kFired: how long the entrance scene had been up
    uint64_t presents = 0;        // kFired: presents in the window; kFollowUp: presents since firing
    uint64_t guest_frames = 0;    // the same span's guest frames
  };
  // The gates the caller reads at sample time (atomics and cvars); the
  // counts and the phase come with the sample itself.
  struct Gates {
    bool eligible = false;
    bool enabled = false;
    bool start_pending = false;
    bool device_lost = false;
    bool det_or_scripted = false;
    bool already_fallback = false;
  };

  // One compare a guest frame: a sample is due once a second, and never
  // again after the follow-up line.
  bool Due(int64_t now_ms) const {
    return !done_ && (last_sample_ms_ < 0 || now_ms - last_sample_ms_ >= 1000);
  }

  Result Tick(int64_t now_ms, uint64_t presents, uint64_t guest_frame, bool entrance_phase,
              const Gates& gates) {
    Result r;
    if (!Due(now_ms)) return r;
    last_sample_ms_ = now_ms;
    samples_[head_] = Sample{now_ms, presents, guest_frame};
    head_ = (head_ + 1) % kSamples;
    if (count_ < kSamples) ++count_;
    if (entrance_phase) {
      if (entrance_since_ms_ < 0) entrance_since_ms_ = now_ms;
    } else {
      entrance_since_ms_ = -1;  // the timer is continuous or it is nothing
    }

    if (fired_) {
      if (now_ms >= follow_up_at_ms_) {
        done_ = true;
        r.action = Action::kFollowUp;
        r.presents = presents - fire_presents_;
        r.guest_frames = guest_frame - fire_guest_frame_;
      }
      return r;
    }

    // The window: the sample nearest 10 s back. Its span must be near
    // the window, or the guest count stops meaning a rate (a sampling
    // gap from a stalled guest would stretch the span and let a slow
    // guest pass the line); no such sample, no verdict this second.
    const Sample* window = nullptr;
    for (size_t i = 0; i < count_; ++i) {
      const Sample& s = samples_[(head_ + kSamples - count_ + i) % kSamples];
      const int64_t span = now_ms - s.now_ms;
      if (span >= kWindowMs - 1000 && span <= kWindowMs + 1000) {
        window = &s;
        break;  // oldest first: the longest span inside the tolerance
      }
    }

    Facts f;
    f.eligible = gates.eligible;
    f.enabled = gates.enabled;
    f.entrance_ms = entrance_since_ms_ < 0 ? 0 : now_ms - entrance_since_ms_;
    f.presents_window = window ? presents - window->presents : 0;
    f.guest_window = window ? guest_frame - window->guest_frame : 0;
    f.start_pending = gates.start_pending;
    f.device_lost = gates.device_lost;
    f.det_or_scripted = gates.det_or_scripted;
    f.already_fallback = gates.already_fallback;
    if (window && Decide(f)) {
      fired_ = true;
      follow_up_at_ms_ = now_ms + kWindowMs;
      fire_presents_ = presents;
      fire_guest_frame_ = guest_frame;
      r.action = Action::kFired;
      r.entrance_ms = f.entrance_ms;
      r.presents = f.presents_window;
      r.guest_frames = f.guest_window;
      return r;
    }

    // The liveness line, once a session: the first entrance sample in a
    // launch the watchdog can actually guard. No line in a 60 fps
    // entrance means it was not armed, never that it died quietly.
    if (!armed_ && entrance_phase && gates.eligible && gates.enabled && !gates.det_or_scripted &&
        !gates.already_fallback) {
      armed_ = true;
      r.action = Action::kArmed;
    }
    return r;
  }

 private:
  struct Sample {
    int64_t now_ms = 0;
    uint64_t presents = 0;
    uint64_t guest_frame = 0;
  };
  static constexpr size_t kSamples = 11;  // now, and one a second back past the window
  std::array<Sample, kSamples> samples_{};
  size_t head_ = 0, count_ = 0;
  int64_t last_sample_ms_ = -1;
  int64_t entrance_since_ms_ = -1;
  bool armed_ = false, fired_ = false, done_ = false;
  int64_t follow_up_at_ms_ = 0;
  uint64_t fire_presents_ = 0, fire_guest_frame_ = 0;
};

}  // namespace wwe2k14::entrance_watchdog
