// S175 entrance heartbeat + grapple-freeze snapshot: log only, one line a
// second while a scene start is armed or the entrance scene is up, and a
// bounded snapshot series after an Auto Reverse pair skip whose wrestlers
// never move again (src/entrance_probe_core.h: why, and the decisions).
//
// The entrance line carries both suspects side by side so one phone log
// separates them: the start-wait gate (asked/bodies/host frame/idle/done,
// holds, the card words, the part's started flag) and the present/crowd
// load (guest fps, presented rate and last present result, the halve
// skip, the crowd census with its age). A gate that never opens shows
// holds climbing with host_idle 0 or host_done behind host_frame, the
// part unstarted and no Play_MUS; a present that starves shows the start
// released, the part started and the music playing while the presented
// rate collapses under a guest still running at speed.
//
// Included once, from src/kernel_overrides.h; ticked once per guest frame
// from VdSwapOverride, after step_rate::OnFrame published the scene flags.
// Nothing here writes guest memory or changes a decision. The switch
// --wwe2k14_entrance_heartbeat (default on for this beta) silences the
// lines; the notes in the other hooks stay, they are plain counters.
#pragma once

#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstdint>

#include "entrance_probe_core.h"
#include "frame_stats.h"   // g_guest_frame; renderer/overlay.h (presented, last present result), breadcrumbs (DeviceLost)
#include "frame_word.h"    // g_frame_word
#include "guest_mem.h"     // scenario::U32
#include "renderer_scene/scene_start_wait.h"  // the start-wait atomics
#include "step_rate.h"     // g_entrances, g_in_game (already in this TU via kernel_overrides.h)

REXCVAR_DECLARE(bool, wwe2k14_entrance_heartbeat);
REXCVAR_DECLARE(bool, wwe2k14_entrance_60fps);

namespace wwe2k14::entrance_heartbeat {

namespace probe = entrance_probe;
namespace sw = rdr_scene::startwait;

inline bool Plausible(uint32_t p) { return p >= 0x10000 && p < 0xC0000000u; }
inline uint32_t ReadU32(uint32_t a) { return Plausible(a) ? scenario::U32(a) : 0; }
// One char's current move id, the way auto_reverse.h reads it: the
// halfword at [[char+0x1C]]. The full word goes in the snapshot too; its
// low half is whatever the game keeps beside the move, named as read.
inline uint32_t ReadMoveWord(uint32_t ch) {
  const uint32_t p = ReadU32(ch + 0x1C);
  return Plausible(p) ? ReadU32(p) : 0;
}
inline uint32_t MoveOf(uint32_t move_word) { return (move_word >> 16) & 0xFFFFu; }

// The window state (guest thread only: VdSwapOverride ticks it).
inline bool g_announced = false;
inline uint64_t g_open_ms = 0, g_last_up_ms = 0, g_last_beat_ms = 0;
inline uint64_t g_open_frame = 0;
inline uint64_t g_prev_guest = 0, g_prev_presented = 0, g_prev_holds = 0, g_prev_host_frame = 0;
inline uint64_t g_beats = 0;

inline void Beat(uint64_t now_ms, uint64_t guest, bool armed, bool entrances) {
  const uint64_t presented = rdr::g_presented.load(std::memory_order_relaxed);
  const uint64_t holds = probe::g_start_holds.load(std::memory_order_relaxed);
  const uint64_t host_frame = sw::g_host_frame.load(std::memory_order_acquire);
  const uint64_t dt = g_beats ? now_ms - g_last_beat_ms : 0;
  const uint32_t card = ReadU32(sw::kLoadCard);
  const uint32_t part = probe::g_part.load(std::memory_order_relaxed);
  const probe::CrowdCensus& crowd = probe::Crowd();
  const uint64_t crowd_at = crowd.at_ms.load(std::memory_order_acquire);
  REXLOG_INFO(
      "[s175][entrance] beat {} t+{}ms guest {} fps {:.1f} word {} scene {} armed {} entrances {} "
      "asked {} bodies {} host_frame {} (+{}) host_idle {} host_done {} host_on {} holds {} (+{}) "
      "card {} state {} pending {} screen {} part 0x{:08X} part_started {} "
      "mus_first {}@{} mus_last {}@{} mus_plays {} halve_skips {}@{} entrance_60fps {} "
      "presented {:.1f}/s present_result {} device_lost {} "
      "crowd density {} records {} members {} cards {} culled {} misses {} gpu {} gpu_members {} gpu_jobs {} crowd_age_ms {}",
      g_beats, now_ms - g_open_ms, guest,
      probe::RatePerSec(g_beats ? guest - g_prev_guest : 0, dt), g_frame_word.load(std::memory_order_relaxed),
      ReadU32(sw::kSceneWord), armed ? 1 : 0, entrances ? 1 : 0,
      sw::g_asked_at.load(std::memory_order_relaxed), sw::g_bodies_at.load(std::memory_order_relaxed),
      host_frame, g_beats ? host_frame - g_prev_host_frame : 0,
      sw::g_host_idle.load(std::memory_order_relaxed) ? 1 : 0,
      sw::g_host_done.load(std::memory_order_acquire),
      sw::g_host_on.load(std::memory_order_relaxed) ? 1 : 0, holds, g_beats ? holds - g_prev_holds : 0,
      card ? 1 : 0, card ? ReadU32(card + sw::kCardStateOff) : 0,
      card ? ReadU32(card + sw::kCardPendingOff) : 0, card ? ReadU32(card + sw::kCardScreenOff) : 0, part,
      part ? ReadU32(part + sw::kPartStartedOff) : 0, probe::g_mus_first_id.load(std::memory_order_relaxed),
      probe::g_mus_first_frame.load(std::memory_order_relaxed),
      probe::g_mus_last_id.load(std::memory_order_relaxed),
      probe::g_mus_last_frame.load(std::memory_order_relaxed),
      probe::g_mus_plays.load(std::memory_order_relaxed),
      probe::g_halve_skips.load(std::memory_order_relaxed),
      probe::g_halve_skip_frame.load(std::memory_order_relaxed),
      REXCVAR_GET(wwe2k14_entrance_60fps) ? 1 : 0,
      probe::RatePerSec(g_beats ? presented - g_prev_presented : 0, dt),
      rdr::g_last_present_result.load(std::memory_order_relaxed), rdr::DeviceLost() ? 1 : 0,
      crowd.density.load(std::memory_order_relaxed), crowd.records.load(std::memory_order_relaxed),
      crowd.members.load(std::memory_order_relaxed), crowd.cards.load(std::memory_order_relaxed),
      crowd.culled.load(std::memory_order_relaxed), crowd.misses.load(std::memory_order_relaxed),
      crowd.gpu_active.load(std::memory_order_relaxed) ? 1 : 0,
      crowd.gpu_members.load(std::memory_order_relaxed), crowd.gpu_jobs.load(std::memory_order_relaxed),
      crowd_at ? now_ms - crowd_at : 0);
  g_prev_guest = guest, g_prev_presented = presented, g_prev_holds = holds, g_prev_host_frame = host_frame;
  g_last_beat_ms = now_ms;
  ++g_beats;
}

// The grapple watch tick: read both chars' moves, let the core decide,
// log the snapshot / recovery / expiry. Bounded by the core.
inline void GrappleBeat(uint64_t now_ms, uint64_t guest) {
  const probe::GrappleWatch before = probe::WatchSnapshot();
  if (!before.armed) return;
  const uint32_t word_a = ReadMoveWord(before.char_a), word_b = ReadMoveWord(before.char_b);
  const probe::GrappleEvent event = probe::GrappleTick(now_ms, guest, MoveOf(word_a), MoveOf(word_b));
  if (event == probe::GrappleEvent::kNone) return;
  const probe::GrappleWatch w = probe::WatchSnapshot();
  const uint32_t clock = ReadU32(0x836F3928u);  // the match clock (auto_reverse_core.h kMatchClock)
  if (event == probe::GrappleEvent::kRecovered) {
    REXLOG_INFO("[s175][grapple] recovered: moves {}/{} -> {}/{} after {} ms (guest +{}, clock {} -> {}); "
                "the next move did come; asks since the skip: handler {}/{} counter {}/{} validity {}/{} "
                "gate {}/{} pair_assigns {} last_pair {}/{} forced {} blocked {} skips {}",
                w.move_a, w.move_b, MoveOf(word_a), MoveOf(word_b), now_ms - w.skip_ms, guest - w.skip_frame,
                w.clock, clock, w.handler_tests, w.handler_ones, w.counter_tests, w.counter_ones,
                w.validity_tests, w.validity_ones, w.gate_calls, w.gate_ones, w.pair_assigns, w.last_pair_x,
                w.last_pair_y, w.forced, w.blocked, w.skips);
    return;
  }
  REXLOG_INFO("[s175][grapple] {} snapshot {}: pair {}/{} family {} a 0x{:08X} com_a {} b 0x{:08X}; "
              "moves at skip {}/{} now {}/{} move_words 0x{:08X}/0x{:08X} roles {}/{}; "
              "stuck {} ms since the skip, guest +{} ({}), clock {} -> {}; "
              "asks since the skip: handler {}/{} counter {}/{} validity {}/{} gate {}/{} "
              "pair_assigns {} last_pair {}/{} forced {} blocked {} skips {}",
              event == probe::GrappleEvent::kExpired ? "expired" : "frozen", w.snapshots, w.pair_x, w.pair_y,
              w.family, w.char_a, w.com_a, w.char_b, w.move_a, w.move_b, MoveOf(word_a), MoveOf(word_b),
              word_a, word_b, ReadU32(w.char_a + 3720), ReadU32(w.char_b + 3720), now_ms - w.skip_ms,
              guest - w.skip_frame, guest, w.clock, clock, w.handler_tests, w.handler_ones, w.counter_tests,
              w.counter_ones, w.validity_tests, w.validity_ones, w.gate_calls, w.gate_ones, w.pair_assigns,
              w.last_pair_x, w.last_pair_y, w.forced, w.blocked, w.skips);
}

// Once per guest frame (VdSwapOverride, after step_rate::OnFrame).
inline void OnFrame(uint64_t guest) {
  if (!REXCVAR_GET(wwe2k14_entrance_heartbeat)) return;
  const uint64_t now_ms = probe::NowMs();
  GrappleBeat(now_ms, guest);
  const bool armed = sw::g_armed.load(std::memory_order_acquire);
  const bool entrances = step_rate::g_entrances.load(std::memory_order_relaxed);
  const bool window_up = armed || entrances;
  if (window_up) g_last_up_ms = now_ms;
  if (probe::BeatDue(window_up, g_announced, now_ms, g_last_beat_ms)) {
    if (!g_announced) {
      g_announced = true;
      g_open_ms = now_ms, g_open_frame = guest, g_beats = 0;
      probe::ResetMusFirst();
      // The liveness line: if this never appears, no start armed and no
      // entrance scene came up; the probe itself is not the suspect.
      REXLOG_INFO("[s175][entrance] probe alive: window opened at guest {} (armed {}, entrances {}, word {}, "
                  "entrance_60fps {}); one beat a second while it stays up",
                  guest, armed ? 1 : 0, entrances ? 1 : 0, g_frame_word.load(std::memory_order_relaxed),
                  REXCVAR_GET(wwe2k14_entrance_60fps) ? 1 : 0);
    }
    Beat(now_ms, guest, armed, entrances);
  }
  if (probe::WindowClosed(window_up, g_announced, now_ms, g_last_up_ms)) {
    REXLOG_INFO("[s175][entrance] window closed: {} beats over {} ms, guest {} -> {}; mus_first {}@{}, "
                "halve_skips {}, holds {}",
                g_beats, g_last_up_ms - g_open_ms, g_open_frame, guest,
                probe::g_mus_first_id.load(std::memory_order_relaxed),
                probe::g_mus_first_frame.load(std::memory_order_relaxed),
                probe::g_halve_skips.load(std::memory_order_relaxed),
                probe::g_start_holds.load(std::memory_order_relaxed));
    g_announced = false;
  }
}

}  // namespace wwe2k14::entrance_heartbeat
