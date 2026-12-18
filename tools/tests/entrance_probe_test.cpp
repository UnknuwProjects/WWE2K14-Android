// The unit of src/entrance_probe_core.h (S175: the entrance heartbeat
// cadence and the grapple-freeze watch). Pure: no SDK, no game.
// Build: g++ -std=c++17 -I src tools/tests/entrance_probe_test.cpp
#include <cstdint>
#include <cstdio>

#include "entrance_probe_core.h"

using namespace wwe2k14::entrance_probe;

static int fails = 0, passes = 0;
static void Check(bool ok, const char* what) {
  (ok ? passes : fails)++;
  if (!ok) std::printf("FAIL: %s\n", what);
}

int main() {
  // The heartbeat: due at once on open (the liveness line), then 1 Hz,
  // never while the window is down; the close waits out the grace.
  Check(BeatDue(true, false, 5000, 0), "the first beat is due as the window opens");
  Check(!BeatDue(false, false, 5000, 0), "no beat while the window is down");
  Check(!BeatDue(true, true, 5999, 5000), "no beat before a second has passed");
  Check(BeatDue(true, true, 6000, 5000), "a beat a second while the window is up");
  Check(!WindowClosed(false, true, 7999, 5000), "a brief gap keeps the window");
  Check(WindowClosed(false, true, 8000, 5000), "the window closes after the grace");
  Check(!WindowClosed(true, true, 9000, 5000), "an up window never closes");
  Check(RatePerSec(60, 1000) == 60.0 && RatePerSec(30, 500) == 60.0, "rates are per second");
  Check(RatePerSec(60, 0) == 0.0, "an empty interval rates 0, not a guess");

  // The music note keeps the first prepare of a window.
  ResetMusFirst();
  NotePlayMus(-1, 100);
  Check(g_mus_first_id.load() == -1, "a non-music name is not noted");
  NotePlayMus(343, 2695);
  NotePlayMus(100, 3000);
  Check(g_mus_first_id.load() == 343 && g_mus_first_frame.load() == 2695, "the first Play_MUS is kept");
  Check(g_mus_last_id.load() == 100 && g_mus_plays.load() == 2, "later prepares still count");

  // The grapple watch: a skip arms it; unchanged moves snapshot only
  // after the freeze window, only while the guest advances, at most
  // kMaxSnapshots; a move change recovers at once.
  Check(GrappleTick(0, 0, 1, 2) == GrappleEvent::kNone, "an unarmed watch stays silent");
  NotePairSkipped(10000, 5000, 0x1000, 0x2000, 1, 0, 595, 772, 20600, 772, 3810);
  Check(WatchSnapshot().armed && WatchSnapshot().skips == 1, "a pair skip arms the watch");
  NoteInteraction(0, 0);
  NoteInteraction(0, 1);
  NoteGateCall(0);
  NotePairAssign(323, 772);
  NoteFlip(false);
  const GrappleWatch asks = WatchSnapshot();
  Check(asks.handler_tests == 2 && asks.handler_ones == 1 && asks.gate_calls == 1 &&
            asks.pair_assigns == 1 && asks.last_pair_x == 323 && asks.blocked == 1,
        "what the game asked after the skip is counted");
  Check(GrappleTick(12999, 5180, 20600, 772) == GrappleEvent::kNone, "no snapshot before the freeze window");
  Check(GrappleTick(13000, 5180, 20600, 772) == GrappleEvent::kSnapshot, "frozen moves snapshot at the window");
  Check(GrappleTick(14000, 5240, 20600, 772) == GrappleEvent::kNone, "snapshots are two seconds apart");
  Check(GrappleTick(15000, 5180, 20600, 772) == GrappleEvent::kNone,
        "a guest that stopped advancing snapshots nothing");
  Check(GrappleTick(15000, 5300, 20600, 772) == GrappleEvent::kSnapshot, "the next snapshot when due");
  Check(GrappleTick(15100, 5310, 20601, 772) == GrappleEvent::kRecovered, "a move change recovers at once");
  Check(!WatchSnapshot().armed, "recovery disarms the watch");
  NoteInteraction(0, 1);
  Check(WatchSnapshot().handler_tests == 2, "activity after recovery is not counted");

  // A re-skip re-arms with a fresh budget and counts the skip.
  NotePairSkipped(20000, 6000, 0x1000, 0x2000, 1, 0, 595, 772, 20600, 772, 4000);
  NotePairSkipped(21000, 6060, 0x1000, 0x2000, 1, 0, 595, 772, 20600, 772, 4060);
  Check(WatchSnapshot().skips == 2 && WatchSnapshot().snapshots == 0, "a re-skip re-arms and counts");
  int snapshots = 0;
  GrappleEvent last = GrappleEvent::kNone;
  for (int i = 0; i < 40 && last != GrappleEvent::kExpired; ++i) {
    last = GrappleTick(24000 + uint64_t(i) * 2000, 7000 + uint64_t(i) * 120, 20600, 772);
    snapshots += last == GrappleEvent::kSnapshot;
  }
  Check(snapshots == kMaxSnapshots && last == GrappleEvent::kExpired, "snapshots are bounded, then expire");
  Check(!WatchSnapshot().armed, "expiry disarms the watch");

  std::printf("entrance_probe_test: %d passed, %d failed\n", passes, fails);
  return fails == 0 ? 0 : 1;
}
