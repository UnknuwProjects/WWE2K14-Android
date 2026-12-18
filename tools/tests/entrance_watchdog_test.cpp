// Copyright (c) 2026 UnknuwProjects
// SPDX-License-Identifier: GPL-3.0-or-later
// S175: the entrance watchdog (src/entrance_watchdog.h) - the AND of
// three (entrance scene over 45 s, presents under 150 in 10 s, guest
// over 500 frames in the same 10 s), its gates, and the 1 Hz tracker
// (armed once, fired once, one follow-up). Fixtures are the reported
// stuck session and the healthy phone's entrance, plus the planted
// twins around each line. 0 game runs.
//   pwsh -NoProfile -File tools\tests\entrance_watchdog_test.ps1
#include <cstdint>
#include <cstdio>

#include "entrance_watchdog.h"

using namespace wwe2k14::entrance_watchdog;

static int g_fail = 0, g_pass = 0;
static void Check(bool ok, const char* what) {
  if (ok) ++g_pass;
  else ++g_fail, std::printf("FAIL %s\n", what);
}

// The reported pattern, every gate open: the baseline each twin bends.
static Facts Reporter() {
  Facts f;
  f.eligible = true;
  f.enabled = true;
  f.entrance_ms = 46000;
  f.presents_window = 50;   // about 5 presents a second, as in the stuck log
  f.guest_window = 550;     // the guest still at about 55 fps
  return f;
}

// One simulated session at 1 Hz: constant present and guest rates, the
// entrance phase up from the first sample (or per `phase`), gates open
// unless bent. Counts the actions; keeps the fired and follow-up numbers.
struct Run {
  int armed = 0, fired = 0, follow_ups = 0;
  Tracker::Result fire, follow_up;
};
static Run Simulate(int seconds, uint64_t presents_per_s, uint64_t guest_per_s,
                    bool (*phase)(int) = nullptr, Tracker::Gates gates = {}) {
  if (!gates.eligible && !gates.enabled && !gates.start_pending && !gates.device_lost &&
      !gates.det_or_scripted && !gates.already_fallback)
    gates.eligible = gates.enabled = true;  // the open baseline
  Tracker tracker;
  Run run;
  uint64_t presents = 0, guest = 0;
  for (int s = 0; s <= seconds; ++s) {
    const Tracker::Result r =
        tracker.Tick(int64_t(s) * 1000, presents, guest, phase ? phase(s) : true, gates);
    if (r.action == Tracker::Action::kArmed) ++run.armed;
    if (r.action == Tracker::Action::kFired) ++run.fired, run.fire = r;
    if (r.action == Tracker::Action::kFollowUp) ++run.follow_ups, run.follow_up = r;
    presents += presents_per_s;
    guest += guest_per_s;
  }
  return run;
}

int main() {
  // The decision: the reported pattern fires, each single leg bent does not.
  Check(Decide(Reporter()), "the reported pattern fires");
  {
    Facts f = Reporter();
    f.entrance_ms = 44000;
    Check(!Decide(f), "a 44 s entrance does not fire");
    f.entrance_ms = kEntranceStuckMs;
    Check(!Decide(f), "exactly 45 s does not fire (the line is over 45)");
    f.entrance_ms = kEntranceStuckMs + 1;
    Check(Decide(f), "just over 45 s fires");
  }
  {
    Facts f = Reporter();
    f.entrance_ms = 60000;
    f.presents_window = 300;  // a long entrance presenting a healthy 30 a second
    Check(!Decide(f), "a 60 s entrance at 30 presents a second does not fire");
    f.presents_window = kMaxPresentsInWindow;
    Check(!Decide(f), "exactly 150 presents in the window does not fire");
    f.presents_window = kMaxPresentsInWindow - 1;
    Check(Decide(f), "149 presents in the window fires");
  }
  {
    Facts f = Reporter();
    f.presents_window = 100;  // 10 presents a second...
    f.guest_window = 400;     // ...but the guest is down at 40 fps too
    Check(!Decide(f), "presents 10/s with the guest at 40 fps does not fire");
    f.guest_window = kMinGuestFramesInWindow;
    Check(!Decide(f), "exactly 500 guest frames in the window does not fire");
    f.guest_window = kMinGuestFramesInWindow + 1;
    Check(Decide(f), "501 guest frames in the window fires");
  }
  // Every gate closed on its own keeps the watchdog out.
  {
    Facts f = Reporter();
    f.eligible = false;
    Check(!Decide(f), "not eligible (30 lock / 120 tween / stock entrance) does not fire");
    f = Reporter();
    f.enabled = false;
    Check(!Decide(f), "the kill switch off does not fire");
    f = Reporter();
    f.start_pending = true;
    Check(!Decide(f), "a start still held behind the loading card defers");
    f = Reporter();
    f.device_lost = true;
    Check(!Decide(f), "a lost device does not fire");
    f = Reporter();
    f.det_or_scripted = true;
    Check(!Decide(f), "a det / scripted run does not fire");
    f = Reporter();
    f.already_fallback = true;
    Check(!Decide(f), "already fallen back does not fire twice");
  }

  // Eligibility at host start: only the plain 60 fps entrance.
  Check(Eligible(true, 0, false), "60 fps entrance, no decouple, no tween: eligible");
  Check(Eligible(true, 1, false), "draw_vblanks 1 is still the plain rate: eligible");
  Check(!Eligible(false, 0, false), "stock 30 entrance: not eligible");
  Check(!Eligible(true, 2, false), "the decoupled 30: not eligible");
  Check(!Eligible(true, 0, true), "the 120 tween: not eligible");

  // The effective draw rate: the latch raises it to 2, never lowers a
  // launch that already draws slower, and changes nothing while clear
  // (the healthy phone's path is byte-identical).
  Check(EffectiveDrawVblanks(0, false) == 0, "latch clear: draw rate untouched");
  Check(EffectiveDrawVblanks(2, false) == 2, "latch clear, decoupled 30: untouched");
  Check(EffectiveDrawVblanks(0, true) == 2, "latch set: one picture per two vblanks");
  Check(EffectiveDrawVblanks(1, true) == 2, "latch set over draw_vblanks 1: raised to 2");
  Check(EffectiveDrawVblanks(3, true) == 3, "latch set never lowers a slower launch rate");

  // The tracker on the reported pattern: armed once at the first
  // entrance sample, fired once just past 45 s with the window numbers,
  // one follow-up 10 s later, then done for the session.
  {
    const Run run = Simulate(70, 5, 55);
    Check(run.armed == 1, "reporter: armed exactly once");
    Check(run.fired == 1, "reporter: fired exactly once");
    Check(run.fire.entrance_ms == 46000, "reporter: fired at the first sample past 45 s");
    Check(run.fire.presents == 50 && run.fire.guest_frames == 550,
          "reporter: the fired line carries the 10 s window numbers");
    Check(run.follow_ups == 1, "reporter: exactly one follow-up line");
    Check(run.follow_up.presents == 50 && run.follow_up.guest_frames == 550,
          "reporter: the follow-up counts the 10 s after firing");
  }
  // The healthy phone: a 30 s entrance at full rate arms and never
  // fires; even a 90 s entrance at 60 presents a second never fires.
  {
    const Run run = Simulate(30, 60, 60);
    Check(run.armed == 1 && run.fired == 0 && run.follow_ups == 0,
          "healthy entrance: armed, never fired");
    const Run long_run = Simulate(90, 60, 60);
    Check(long_run.fired == 0, "a 90 s entrance presenting at full rate never fires");
    const Run thirty = Simulate(90, 30, 60);
    Check(thirty.fired == 0, "a 90 s entrance at 30 presents a second never fires");
  }
  // The guest down with the presents (pause / thermal stall): no fire.
  Check(Simulate(70, 10, 40).fired == 0, "guest at 40 fps: never fires");
  // A break in the entrance phase resets the continuous timer: 40 s up,
  // one sample down, then up again - no fire until 45 s of the new run.
  {
    const auto phase = [](int s) { return s != 41; };
    Check(Simulate(80, 5, 55, phase).fired == 0,
          "a phase break at 41 s resets the timer (no fire by 80 s)");
    Check(Simulate(90, 5, 55, phase).fired == 1,
          "the new continuous run fires past its own 45 s");
  }
  // The gates through the tracker: the kill switch silences even the
  // armed line; a held start defers the fire until it clears.
  {
    Tracker::Gates gates;
    gates.eligible = true;
    gates.enabled = false;
    const Run run = Simulate(70, 5, 55, nullptr, gates);
    Check(run.armed == 0 && run.fired == 0, "kill switch off: no armed line, no fire");
  }
  {
    Tracker tracker;
    Tracker::Gates gates;
    gates.eligible = gates.enabled = true;
    gates.start_pending = true;
    int fired_at = -1;
    uint64_t presents = 0, guest = 0;
    for (int s = 0; s <= 70; ++s) {
      if (s == 50) gates.start_pending = false;  // the start releases at 50 s
      const Tracker::Result r = tracker.Tick(int64_t(s) * 1000, presents, guest, true, gates);
      if (r.action == Tracker::Action::kFired) fired_at = s;
      presents += 5;
      guest += 55;
    }
    Check(fired_at == 50, "a held start defers the fire to the second it clears");
  }
  // Sampling is 1 Hz: a tick inside the second is not a sample.
  {
    Tracker tracker;
    Tracker::Gates gates;
    gates.eligible = gates.enabled = true;
    Check(tracker.Due(0), "the first sample is due at once");
    tracker.Tick(0, 0, 0, true, gates);
    Check(!tracker.Due(999) && tracker.Due(1000), "samples are one a second");
  }

  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
