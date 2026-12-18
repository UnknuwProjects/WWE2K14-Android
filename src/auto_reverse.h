// wwe2k14 - Auto Reverse: three hooks that flip the game's reversal answers while the
// AUTO REVERSE toggle is on. Included once, from src/situation_director.h, next to the OMG
// hook. With the toggle off (the default) every hook calls the original and writes nothing,
// so a match plays exactly like a match without it.
//
//   sub_82655818  the interaction test. At the handler site a 0 is flipped to 1 for a human
//                 reverser (the handler's call is the grapple reversal window) and a 1 is
//                 flipped to 0 for a CPU reverser; at the single-char counter site a 1 is
//                 flipped to 0 for a CPU reverser; at the validity site a 0 is flipped to 1
//                 only for the narrow b=0, c=0 strike shape (src/auto_reverse_core.h).
//   sub_8254E608  the grapple reversal gate. A 0 from the dispatcher's call is flipped to 1
//                 for a human partner, because CPU grapples on a passive player never
//                 create a handler for the first hook to ride.
//   sub_824EEAB8  the paired-move assignment. A classified CPU counter pair is skipped
//                 outright (the original never runs), per family: family A is reverser-first
//                 and skips a CPU first char, family B is attacker-first and skips a human
//                 first char, whose reverser is CPU.
//
// Every flip is written after the last scene_director::Caller call in its branch: the Caller
// snapshots the context at construction and restores it after each call, so a flip written
// before one would be wiped by the restore. Five assignments to the hook context in total,
// each in its guarded branch. The pair skip needs no context write: the assignment's return
// value is incidental and its callers overwrite r3 before reading it.
//
// Log lines are the feature's own: one per force, block and skip, plus a one-line summary
// at the next match boundary when any of them fired. The constants, the classification and
// the guards are src/auto_reverse_core.h.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <cstdint>
#include <string>

#include "auto_reverse_core.h"
#include "cheats.h"       // g_auto_reverse (the AUTO REVERSE switch; the panel and the launcher write it)
#include "entrance_probe_core.h"  // S175: log-only notes for the grapple-freeze watch (no decision reads them)
#include "frame_stats.h"  // S175: g_guest_frame for the watch notes
#include "guest_call.h"   // scene_director::Caller (save/restore around a game call)
#include "guest_mem.h"    // scenario::U32 (guest reads)

REXCVAR_DECLARE(bool, wwe2k14_strike_validity_force);  // the strike force kill switch (default on; src/cvars/cvars_5.cpp)

REX_EXTERN(__imp__sub_82655818);  // the interaction test: (reverser, ?, ?, other, ?) -> 0 / 1
REX_EXTERN(__imp__sub_824EEAB8);  // assign a paired move: (first char, second char, move in r5, move in r6)
REX_EXTERN(__imp__sub_825A0B50);  // human (0) or CPU (nonzero) for a char: (char) -> COM word; already emitted, no manifest entry
REX_EXTERN(__imp__sub_8254E608);  // the grapple reversal gate: (partner char) -> 0 / 1

namespace wwe2k14::auto_reverse {

// The per-match counters (one per process; the three hooks share them).
inline Session& MatchSession() {
  static Session session;
  return session;
}

// A guest address is readable only in guest RAM; anything else reads as 0 and never touches
// the translator. The char pointers the game passes are real structs, but every deref of a
// pointer read out of guest memory goes through this guard.
inline bool Plausible(uint32_t p) { return p >= 0x10000 && p < 0xC0000000u; }
inline uint32_t ReadU32(uint32_t a) { return Plausible(a) ? scenario::U32(a) : 0; }
// One char's current move id, the way the decider reads it: the halfword at [[char+0x1C]],
// the high half of the big-endian word there. 0 when the chain is unreadable.
inline uint32_t ReadMoveId(uint32_t ch) {
  const uint32_t p = ReadU32(ch + 0x1C);
  if (!Plausible(p)) return 0;
  return (ReadU32(p) >> 16) & 0xFFFFu;
}
// One human/CPU reading through the game's own predicate and the Caller save/restore
// (0 = human). The Caller restores the whole context snapshot it was built from, so a
// result already captured in a local survives it; nothing here writes the context.
inline uint32_t ReadCom(PPCContext& ctx, uint8_t* base, uint32_t ch) {
  scene_director::Caller call(ctx, base);
  return call(__imp__sub_825A0B50, {ch});
}
// The previous match's summary, once, at the first feature call of the next match.
inline void LogBoundary() {
  if (const std::string summary = MatchSession().CheckBoundary(ReadU32(kMatchClock)); !summary.empty())
    REXLOG_INFO("[wwe2k14][director] {}", summary);
}

inline void OnInteractionTest(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), c = uint32_t(ctx.r5.u64),
                 d = uint32_t(ctx.r6.u64);
  __imp__sub_82655818(ctx, base);  // the original first: its side effects already happened before any flip
  uint32_t result = ctx.r3.u32;
  // S175: what the game asked, before any flip below (log only).
  if (IsHandlerSite(lr)) entrance_probe::NoteInteraction(0, result);
  if (IsCounterSite(lr)) entrance_probe::NoteInteraction(1, result);
  if (IsValiditySite(lr)) entrance_probe::NoteInteraction(2, result);
  if (IsHandlerSite(lr) || IsCounterSite(lr) || IsValiditySite(lr)) LogBoundary();
  if (!cheats::g_auto_reverse.load(std::memory_order_acquire)) return;
  if (IsHandlerSite(lr)) {
    // The reverser is a (the test's r3); com_a is its human/CPU reading through the game's
    // own predicate. The force and the block are mutually exclusive (result 0 + human vs
    // result 1 + CPU), and both are written after the Caller call above.
    scene_director::Caller call(ctx, base);
    const uint32_t com_a = call(__imp__sub_825A0B50, {a});
    if (result == 0 && com_a == 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      ctx.r3.u32 = 1;
      result = 1;
      MatchSession().NoteForced();
      REXLOG_INFO("[wwe2k14][director] auto reverse forced: a={} (human) reverses d={} clock {}", Hex(a), Hex(d),
                  ReadU32(kMatchClock));
      entrance_probe::NoteFlip(true);  // S175
    }
    // The handler's branch right after the test call gates on r3, so a 1 here with a CPU
    // reverser is a CPU reversal the handler is about to install; flipped to 0, the handler
    // takes its zero path (closes the gate, installs no pair).
    if (result == 1 && com_a != 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      ctx.r3.u32 = 0;
      result = 0;
      REXLOG_INFO("[wwe2k14][director] {}", BlockedText(a, d, ReadU32(kMatchClock)));
      entrance_probe::NoteFlip(false);  // S175
    }
    return;
  }
  if (IsCounterSite(lr)) {
    // The counter site's branch right after the test call also gates on r3, so a 1 here with
    // a CPU reverser installs the counter pair through the single-char setter; flipped to 0,
    // the site takes its zero path (cleanup, return 0). The test's a is the reverser here,
    // so the block guards on com_a exactly like the handler.
    if (result != 1) return;
    scene_director::Caller call(ctx, base);
    const uint32_t com_a = call(__imp__sub_825A0B50, {a});
    if (result == 1 && com_a != 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      ctx.r3.u32 = 0;
      result = 0;
      REXLOG_INFO("[wwe2k14][director] {}", CounterBlockedText(a, ReadU32(kMatchClock)));
      entrance_probe::NoteFlip(false);  // S175
    }
    return;
  }
  if (IsValiditySite(lr)) {
    // The narrow strike force: flip this 0 to 1 only for the exact strike-routing shape
    // (this caller, b=0, c=0, a human, d CPU, neither a referee role), with the kill switch
    // on and CPU PASSIVE off. The cheap shape checks run first so an ordinary validity call
    // costs no predicate reads; the full guard is StrikeValidityForce in the core,
    // host-tested shape by shape. An unreadable char reads as com 0xFFFFFFFF, so it can
    // never pass as human or as CPU.
    if (result != 0 || b != 0 || c != 0) return;
    if (!REXCVAR_GET(wwe2k14_strike_validity_force) ||
        cheats::g_cpu_passive.load(std::memory_order_acquire))
      return;
    const uint32_t com_a = Plausible(a) ? ReadCom(ctx, base, a) : 0xFFFFFFFFu;
    const uint32_t com_d = Plausible(d) ? ReadCom(ctx, base, d) : 0xFFFFFFFFu;
    const StrikeValidityForceInputs force_in{lr,
                                             b,
                                             c,
                                             result,
                                             com_a,
                                             com_d,
                                             Plausible(a) ? ReadU32(a + kCharRoleOff) : 0,
                                             Plausible(d) ? ReadU32(d + kCharRoleOff) : 0,
                                             cheats::g_auto_reverse.load(std::memory_order_acquire),
                                             REXCVAR_GET(wwe2k14_strike_validity_force),
                                             cheats::g_cpu_passive.load(std::memory_order_acquire)};
    if (StrikeValidityForce(force_in)) {
      ctx.r3.u32 = 1;
      MatchSession().NoteStrikeForced();
      REXLOG_INFO("[wwe2k14][director] {}",
                  StrikeValidityForcedText(a, ReadMoveId(a), d, ReadMoveId(d), ReadU32(kMatchClock)));
      entrance_probe::NoteFlip(true);  // S175
    }
  }
}

inline void OnPairAssign(PPCContext& ctx, uint8_t* base) {
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), move_x = uint32_t(ctx.r5.u64),
                 move_y = uint32_t(ctx.r6.u64), lr = uint32_t(ctx.lr);
  // A classified counter pair is skipped outright while AUTO REVERSE is on: the original
  // never runs, neither setter installs the counter pair, and both wrestlers stay in their
  // current interaction move. The human/CPU reading is taken before the original (the skip
  // decision needs it; the pair assignment does not write the COM word) and only for
  // classified counter pairs, through the game's own predicate and the Caller save/restore.
  // The lock/hold 772/772, the dispatcher 323/772, unclassified pairs and pairs whose second
  // move is not 772 all pass through untouched.
  entrance_probe::NotePairAssign(move_x, move_y);  // S175: counted only while a freeze watch is armed
  const PairBlockFamily family = ClassifyPair(move_x, move_y);
  const bool classified = family != PairBlockFamily::kNotCounter && family != PairBlockFamily::kNever;
  if (classified) LogBoundary();
  if (classified && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
    scene_director::Caller call(ctx, base);
    const uint32_t com_a = call(__imp__sub_825A0B50, {a});
    if (PairBlockWouldSkip(family, com_a)) {
      MatchSession().NoteSkipped();
      REXLOG_INFO("[wwe2k14][director] {}",
                  PairBlockSkippedText(family, move_x, move_y, a, com_a, lr, ReadMoveId(a), ReadMoveId(b),
                                       ReadU32(kMatchClock)));
      // S175: arm the freeze watch on this skip (log only; the skip itself is unchanged).
      entrance_probe::NotePairSkipped(entrance_probe::NowMs(),
                                      g_guest_frame.load(std::memory_order_relaxed), a, b, com_a,
                                      uint32_t(family), move_x, move_y, ReadMoveId(a), ReadMoveId(b),
                                      ReadU32(kMatchClock));
      return;  // the original never runs: the counter pair is not installed
    }
  }
  __imp__sub_824EEAB8(ctx, base);
}

inline void OnGrappleGate(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t partner = uint32_t(ctx.r3.u64);
  __imp__sub_8254E608(ctx, base);  // the original first
  uint32_t result = ctx.r3.u32;
  // The dispatcher assigns 362/772 only when the gate returns nonzero, so the force rides
  // the gate the same way it rides the test: a 0 is flipped to 1 only when the call came
  // from the dispatcher, the toggle is on, and the partner (the would-be reverser) is human.
  if (IsDispatcherGateSite(lr)) LogBoundary();
  if (IsDispatcherGateSite(lr)) entrance_probe::NoteGateCall(result);  // S175
  if (result != 0 || !IsDispatcherGateSite(lr) ||
      !cheats::g_auto_reverse.load(std::memory_order_acquire))
    return;
  scene_director::Caller call(ctx, base);
  const uint32_t com = call(__imp__sub_825A0B50, {partner});
  if (result == 0 && IsDispatcherGateSite(lr) && com == 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
    ctx.r3.u32 = 1;
    result = 1;
    MatchSession().NoteForced();
    REXLOG_INFO("[wwe2k14][director] auto reverse forced (gate): partner={} (human) reverses, caller {}",
                Hex(partner), Hex(lr));
    entrance_probe::NoteFlip(true);  // S175
  }
}

}  // namespace wwe2k14::auto_reverse

// ORIGINAL-IN: the Auto Reverse hooks. Each calls the original first, except the pair-assign
// skip path, which does not call it for a classified CPU counter pair while the toggle is on.
REX_HOOK_RAW(sub_82655818) { wwe2k14::auto_reverse::OnInteractionTest(ctx, base); }
REX_HOOK_RAW(sub_824EEAB8) { wwe2k14::auto_reverse::OnPairAssign(ctx, base); }
REX_HOOK_RAW(sub_8254E608) { wwe2k14::auto_reverse::OnGrappleGate(ctx, base); }
