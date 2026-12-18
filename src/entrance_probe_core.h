// S175 entrance + grapple-freeze probe: the shared counters and the pure
// decisions behind the log-only heartbeat (src/entrance_heartbeat.h).
//
// Why: a reporter's phone sticks in the entrance at 60 fps (fine at 30) and
// the wrestlers freeze after Auto Reverse discards a CPU counter pair. Both
// need one log that separates the suspects, so this probe only counts and
// timestamps; it never writes guest memory, never flips a result and never
// changes a decision. The hooks that already exist drop a note here (the
// halve skip, the music event name, the crowd census, the Auto Reverse
// sites) and the heartbeat reads the counters once a second while a start
// is armed or the entrance scene is up, plus a bounded snapshot series
// after a pair skip whose wrestlers never move again.
//
// Pure apart from the counters: no SDK, no game includes, so the host test
// (tools/tests/entrance_probe_test.cpp) drives the decisions directly.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

namespace wwe2k14::entrance_probe {

// One wall clock for every note and the heartbeat, so ages line up.
inline uint64_t NowMs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

// ---- shared notes (written by the existing hooks, read by the heartbeat) ----

inline std::atomic<uint64_t> g_halve_skips{0};        // entrance halve calls skipped (60 fps entrances)
inline std::atomic<uint64_t> g_halve_skip_frame{0};   // guest frame of the last one
inline std::atomic<uint64_t> g_start_holds{0};        // scene-start "not yet" answers, both points
inline std::atomic<uint32_t> g_part{0};               // the last entrance part seen unstarted (0 = none)
inline std::atomic<uint64_t> g_mus_plays{0};          // Play_MUS prepare events seen
inline std::atomic<int32_t> g_mus_first_id{-1};       // first Play_MUS id since the heartbeat window opened
inline std::atomic<uint64_t> g_mus_first_frame{0};    // guest frame of that first event
inline std::atomic<int32_t> g_mus_last_id{-1};
inline std::atomic<uint64_t> g_mus_last_frame{0};

inline void NoteHalveSkip(uint64_t guest_frame) {
  g_halve_skips.fetch_add(1, std::memory_order_relaxed);
  g_halve_skip_frame.store(guest_frame, std::memory_order_relaxed);
}
inline void NoteStartHold() { g_start_holds.fetch_add(1, std::memory_order_relaxed); }
inline void NotePartSeen(uint32_t part) { g_part.store(part, std::memory_order_relaxed); }
// A Play_MUS prepare (the media load; the post is when the theme starts).
// The first one of a window is kept: music starting while the part never
// started, or never starting at all, separates the suspects.
inline void NotePlayMus(int32_t id, uint64_t guest_frame) {
  if (id < 0) return;
  g_mus_plays.fetch_add(1, std::memory_order_relaxed);
  g_mus_last_id.store(id, std::memory_order_relaxed);
  g_mus_last_frame.store(guest_frame, std::memory_order_relaxed);
  int32_t none = -1;
  if (g_mus_first_id.compare_exchange_strong(none, id, std::memory_order_relaxed))
    g_mus_first_frame.store(guest_frame, std::memory_order_relaxed);
}
inline void ResetMusFirst() {
  g_mus_first_id.store(-1, std::memory_order_relaxed);
  g_mus_first_frame.store(0, std::memory_order_relaxed);
}

// The crowd census of the newest recorded frame (live_crowd.cpp publishes
// it; the heartbeat prints it with its age, so a stale census is visible
// as stale instead of looking current).
struct CrowdCensus {
  std::atomic<uint64_t> at_ms{0};        // steady-clock ms of the publish (0 = never)
  std::atomic<uint32_t> density{0};      // percent
  std::atomic<uint32_t> records{0};      // crowd objects in the record
  std::atomic<uint32_t> members{0};      // members drawn
  std::atomic<uint32_t> cards{0};        // far cards drawn
  std::atomic<uint32_t> culled{0};       // density-culled figures
  std::atomic<uint32_t> misses{0};       // classes not resident yet
  std::atomic<bool> gpu_active{false};   // pose + cull dispatch recorded
  std::atomic<uint32_t> gpu_members{0};  // members in the cull dispatch
  std::atomic<uint32_t> gpu_jobs{0};     // pose jobs in the dispatch
};
inline CrowdCensus& Crowd() {
  static CrowdCensus census;
  return census;
}
inline void NoteCrowdCensus(uint64_t now_ms, uint32_t density, uint32_t records, uint32_t members,
                            uint32_t cards, uint32_t culled, uint32_t misses, bool gpu_active,
                            uint32_t gpu_members, uint32_t gpu_jobs) {
  CrowdCensus& c = Crowd();
  c.density.store(density, std::memory_order_relaxed);
  c.records.store(records, std::memory_order_relaxed);
  c.members.store(members, std::memory_order_relaxed);
  c.cards.store(cards, std::memory_order_relaxed);
  c.culled.store(culled, std::memory_order_relaxed);
  c.misses.store(misses, std::memory_order_relaxed);
  c.gpu_active.store(gpu_active, std::memory_order_relaxed);
  c.gpu_members.store(gpu_members, std::memory_order_relaxed);
  c.gpu_jobs.store(gpu_jobs, std::memory_order_relaxed);
  c.at_ms.store(now_ms, std::memory_order_release);
}

// ---- the heartbeat cadence ----

inline constexpr uint64_t kBeatMs = 1000;        // one line a second while the window is up
inline constexpr uint64_t kWindowGraceMs = 3000; // a brief gap (card down, scene not up yet) keeps the window

// A beat is due at once when the window opens (the liveness line: no line
// at all then means the window never opened, not that the probe died),
// then once a second while it stays up.
inline bool BeatDue(bool window_up, bool announced, uint64_t now_ms, uint64_t last_beat_ms) {
  if (!window_up) return false;
  return !announced || now_ms - last_beat_ms >= kBeatMs;
}
inline bool WindowClosed(bool window_up, bool announced, uint64_t now_ms, uint64_t last_up_ms) {
  return announced && !window_up && now_ms - last_up_ms >= kWindowGraceMs;
}
// A per-second rate from a counter delta over a wall interval; 0 when the
// interval is empty (the first beat has no previous reading).
inline double RatePerSec(uint64_t delta, uint64_t ms) {
  return ms ? double(delta) * 1000.0 / double(ms) : 0.0;
}

// ---- the grapple-freeze watch ----
//
// Armed by every Auto Reverse pair skip. The freeze it hunts: the counter
// pair is discarded, both wrestlers stay in their interaction move, and no
// next move ever comes while the guest keeps running. So the watch waits
// for the moves to change; if they have not changed for kFreezeMs while
// guest frames advance, it asks for a snapshot, then one every
// kSnapshotMs, at most kMaxSnapshots, so a stuck match cannot flood the
// log. A move change ends the watch with one "recovered" line: the next
// move did come, and when. The activity counters say what the game kept
// asking after the skip (interaction tests by site and result, gate
// calls, pair assignments): a game still polling a gate is waiting on an
// answer; a game asking nothing is waiting on something else.

inline constexpr uint64_t kFreezeMs = 3000;     // no move change for this long = worth a snapshot
inline constexpr uint64_t kSnapshotMs = 2000;   // then one snapshot every two seconds
inline constexpr int kMaxSnapshots = 15;        // bounded: about half a minute of snapshots

enum class GrappleEvent { kNone, kSnapshot, kRecovered, kExpired };

struct GrappleWatch {
  bool armed = false;
  uint32_t char_a = 0, char_b = 0;      // the pair assignment's two chars
  uint32_t com_a = 0;                   // human (0) or CPU reading of char_a at the skip
  uint32_t family = 0;                  // PairBlockFamily as an integer (auto_reverse_core.h)
  uint32_t pair_x = 0, pair_y = 0;      // the discarded counter pair
  uint32_t move_a = 0, move_b = 0;      // each char's move at the skip
  uint32_t clock = 0;                   // match clock at the skip
  uint64_t skip_ms = 0, skip_frame = 0;
  uint64_t last_move_ms = 0;            // when a move last changed (the skip itself at first)
  uint64_t last_snapshot_ms = 0;
  uint64_t last_guest_frame = 0;        // guest progress at the last snapshot decision
  int snapshots = 0;
  uint64_t skips = 0;                   // pair skips since the watch armed (re-skips included)
  // What the game asked after the (first) skip of this watch.
  uint64_t handler_tests = 0, handler_ones = 0;    // grapple reversal window tests, and how many said 1
  uint64_t counter_tests = 0, counter_ones = 0;    // single-char counter site tests
  uint64_t validity_tests = 0, validity_ones = 0;  // strike validity site tests
  uint64_t gate_calls = 0, gate_ones = 0;          // grapple gate calls from the dispatcher
  uint64_t pair_assigns = 0;                       // paired-move assignments of any kind
  uint32_t last_pair_x = 0, last_pair_y = 0;       // the newest assignment's moves
  uint64_t forced = 0, blocked = 0;                // Auto Reverse flips after the skip
};

inline GrappleWatch& Watch() {
  static GrappleWatch watch;
  return watch;
}
inline std::mutex& WatchMutex() {
  static std::mutex mutex;
  return mutex;
}

// A pair skip arms (or re-arms) the watch. A re-skip of the same pair is
// itself evidence, so it is counted, but the snapshot budget and the
// activity counters restart: the newest skip is the one being watched.
inline void NotePairSkipped(uint64_t now_ms, uint64_t guest_frame, uint32_t char_a, uint32_t char_b,
                            uint32_t com_a, uint32_t family, uint32_t pair_x, uint32_t pair_y,
                            uint32_t move_a, uint32_t move_b, uint32_t clock) {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  GrappleWatch& w = Watch();
  const uint64_t skips = w.armed ? w.skips + 1 : 1;
  w = GrappleWatch{};
  w.armed = true;
  w.char_a = char_a, w.char_b = char_b, w.com_a = com_a, w.family = family;
  w.pair_x = pair_x, w.pair_y = pair_y, w.move_a = move_a, w.move_b = move_b, w.clock = clock;
  w.skip_ms = now_ms, w.skip_frame = guest_frame;
  w.last_move_ms = now_ms, w.last_guest_frame = guest_frame;
  w.skips = skips;
}

// Activity notes: counted only while a watch is armed, so a normal match
// pays one atomic-free branch. site: 0 handler, 1 counter, 2 validity.
inline void NoteInteraction(int site, uint32_t result) {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  GrappleWatch& w = Watch();
  if (!w.armed) return;
  if (site == 0) ++w.handler_tests, w.handler_ones += result != 0;
  if (site == 1) ++w.counter_tests, w.counter_ones += result != 0;
  if (site == 2) ++w.validity_tests, w.validity_ones += result != 0;
}
inline void NoteGateCall(uint32_t result) {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  GrappleWatch& w = Watch();
  if (!w.armed) return;
  ++w.gate_calls, w.gate_ones += result != 0;
}
inline void NotePairAssign(uint32_t move_x, uint32_t move_y) {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  GrappleWatch& w = Watch();
  if (!w.armed) return;
  ++w.pair_assigns, w.last_pair_x = move_x, w.last_pair_y = move_y;
}
inline void NoteFlip(bool forced) {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  GrappleWatch& w = Watch();
  if (!w.armed) return;
  if (forced) ++w.forced; else ++w.blocked;
}

// One heartbeat tick of the watch (the caller read both chars' moves).
// A move change recovers; unchanged moves past kFreezeMs with the guest
// advancing snapshot, bounded; a guest that stopped advancing snapshots
// nothing (that is a different freeze, and the entrance heartbeat and the
// frame summary already name it).
inline GrappleEvent GrappleTick(uint64_t now_ms, uint64_t guest_frame, uint32_t move_a, uint32_t move_b) {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  GrappleWatch& w = Watch();
  if (!w.armed) return GrappleEvent::kNone;
  if (move_a != w.move_a || move_b != w.move_b) {
    w.armed = false;
    return GrappleEvent::kRecovered;
  }
  if (now_ms - w.last_move_ms < kFreezeMs) return GrappleEvent::kNone;
  if (guest_frame <= w.last_guest_frame) return GrappleEvent::kNone;  // the guest is not running
  if (w.snapshots && now_ms - w.last_snapshot_ms < kSnapshotMs) return GrappleEvent::kNone;
  if (w.snapshots >= kMaxSnapshots) {
    w.armed = false;
    return GrappleEvent::kExpired;
  }
  ++w.snapshots;
  w.last_snapshot_ms = now_ms;
  w.last_guest_frame = guest_frame;
  return GrappleEvent::kSnapshot;
}
// A copy for the log line, taken after GrappleTick decided.
inline GrappleWatch WatchSnapshot() {
  const std::lock_guard<std::mutex> lock(WatchMutex());
  return Watch();
}

}  // namespace wwe2k14::entrance_probe
