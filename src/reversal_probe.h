// wwe2k14 - the reversal probe's hooks (the Auto Reverse hunt): fifteen hooks that name the game's reversal decision from
// a phone match. Included once, from src/situation_director.h, next to the OMG hook. With the AUTO REVERSE toggle off
// (the default) every hook calls the original and only reads and logs; nothing is written to the game, so a match with
// the probe plays exactly like a match without it. Each log fires only when a reversal is actually happening (the
// executor's two calls, a move-1250 start), so an ordinary match stays quiet. The constants, the filters and the log
// lines are src/reversal_probe_core.h; the exact phone procedure is work/auto-reverse-report.md. The trace named the
// target in session 119, so the real Auto Reverse force rides on the same hook now (below), and the probe stays as its log.
// v0.6.7: a fourth hook (the state match, sub_825DB0C0) was here and is gone — its CONFIG thunk aborted the game on every
// match entrance, so the address left the manifest and the hook went with it. See work/v066-crash-report.md.
// v0.6.7 re-addressing: the three hook addresses below are codegen VAs (flat mapping: VA = image base + file offset).
// The hunt read them off the disc image through its PE section table, which is 0x4E00 too high for .text, so each
// address here is the hunt's address minus 0x4E00 (work/v067-readdress-report.md).
// Round 4 (the widened probe): the executor model did not fire on the phone — runs 020 and 021 logged zero reversal lines
// although the user reversed once, and the test call inside each executor case is unconditional, so the silence proves those
// cases never ran (work/reversal-probe-dead-report.md). The hooks below therefore also record first-seen notes — every test
// site that ever calls and every move that ever starts — so one phone match shows what actually runs instead. The executor
// and move-1250 lines are unchanged and still log every hit; the first-seen lines are one per distinct site or move.
// Round 5 (the refined probe): the executor model is dead in live play — run 023 logged zero executor-site lines and zero
// move-1250 lines although the user reversed several times (work/auto-reverse-round2-report.md). The live path is the
// paired-move assignment: sub_824EEAB8 assigns a move to each of two wrestlers through sub_82670268, bypassing the two
// single-char starters, so the moves it assigns were invisible to the probe. The fourth hook below logs every paired-move
// assignment, and the interaction-test hook now also logs every nonzero return (any site, every hit), so one phone match
// pins both the triggering site and the pair. The new hook needs no manifest entry: codegen already emits the thunk for
// sub_824EEAB8 (159 direct `bl` callers), and the emitted code is the real function, not a fragment
// (work/auto-reverse-round2-report.md). The follow-up dispatcher sub_82602588 stays unhooked on purpose: its body spans
// past its .pdata entry's end, the exact pattern that crashed the game with the state match, and its switch value is not
// needed to pin the reversal — the pair log and the nonzero log do that.
//
// Session 118 (the pre-build Auto Reverse probe): the handler site (lr 0x825517B0) now logs EVERY call including
// return 0 — the return-0 lines are the ones that decide the RT question — with the right trigger as the game sees
// it, sub_825A0B50(a)/(d) (0 = human), the candidate RT-carrier fields and the match clock; each NONZERO is
// correlated with the pair assign that follows it, each char's move table is logged once per match, and a per-match
// summary is logged at the next match. No new hook and no CONFIG thunk: sub_825A0B50 is already emitted
// (wwe2k14_recomp.79.cpp:5752, init.cpp:14881) and is called through scene_director::Caller (save/restore of every
// register, the director's pattern). Gating: none — like the reversal probe since round 5, this logs whenever the game
// runs (the "Lacak teks game" toggle gates only the text/tip probe, not this one). The session state and all line
// formats are src/reversal_probe_core.h; the phone procedure is in the probe round's report
// (AUTO-REVERSE-PROBE-REPORT.md, scratch, not the repo).
//
// Session 119 (Auto Reverse, the force): the probe's answer is that there is no trigger press to wait for —
// run 034 proved a human reversal never carries one (rt=0 in every call of its bursts) and the test, the handler
// and their chain read no controller state at all. So the force does not wait for a press: the handler's call IS
// the game's reversal window (the handler only calls the test while its gate [H+0x2C] is open and its timer has
// passed the threshold), and with the toggle on, a 0 from the original is flipped to 1 when the reverser (a) is
// human. Original-first, handler-site only, human-reverser only, toggle-gated; the dispatcher and helper sites
// never reach the force, and the toggle off (the default) leaves the probe read-only. One assignment to the hook
// context (the return register r3 set to 1, below) — the only write in this file, and only on that guarded path. The force is
// written after the last scene_director::Caller call in OnInteractionTest: the Caller snapshots the context at
// construction and restores it after each call, so a force written before one would be wiped by the restore.
// The full proof is AUTO-REVERSE-ROUND2-REPORT.md (scratch).
//
// Session 120 (Auto Reverse, the dispatcher gate): the handler hook (Session 119) only fires while an H object
// exists with a human defender, and run 038 proved the CPU's grapples on a passive user never create one — they
// run through the move dispatchers, which assign pairs directly. The only reversal branch in that path is the
// dispatcher's: PAIR-DISP-378 asks the grapple reversal gate sub_8254E608(partner) before it assigns 362/772,
// and assigns the pair only when the gate returns nonzero. So the force rides the gate the same way it rides the
// test: original first, and a 0 is flipped to 1 only when the call came from the dispatcher, the toggle is on,
// and the partner (the would-be reverser) is human. The flip is written after the last Caller call, for the
// same restore reason as Session 119. The gate is logged on every call it forces or answers nonzero, and once
// per caller otherwise, so one phone match shows whether it fires during CPU grapples at all. The full proof is
// AUTO-REVERSE-ROUND3-REPORT.md (scratch).
//
// Session 130 (beta.8, the validity-site liveness probe): S128/S129 proved a NONZERO from the
// validity site (lr 0x8267D350, the test call inside the validity-caller) precedes every user
// reversal the phone logged (6/6), so the round set out to flip it into a force — but the S130
// disassembly proves the flip does not drive the counter pair: the decider's counter/lock choice
// reads a's move, [a+0x164] and [a+0x3A4], none of which the validity evaluation writes, and the
// validity result's only downstream effects are a write-only counter ([a+0x820]++) and an effect
// call, so the 6/6 is a common cause (the game's reversal-window state drives both the test and
// the decider), not the test driving the decider. There is therefore NO force in this beta: the
// validity site only gets a liveness probe (counters, first-seen per (b, c, result), the first
// three result-0 examples per match, NONZERO every hit as before), so the next round can tell a
// live site returning 0 from a site that never runs. No new hook, no CONFIG entry, no cvar; the
// handler (Session 119) and gate (Session 120) forces are untouched. The full proof is
// AUTO-REVERSE-ROUND12-REPORT.md (scratch).
//
// Session 137 (beta.2, the CPU block): session 054 proved the direction fix (10/10 forced reversals are
// the user's) but also proved two CPU reversals still slip through the validity site — and the S137
// disassembly found a third one the pair log never saw. The handler force only ever helped the user, so
// its mirror is the block: a 1 from the test with a CPU reverser is flipped to 0, with the toggle on, at
// the two sites whose caller gates on r3 and whose test r3 is the reverser — the handler (its branch is
// `cmpwi r3,0; beq 0x825566C0`, PE) and the single-char counter site (lr 0x825D5F30, its branch is
// `cmpwi r3,0; beq 0x825DAD90`, PE; session 054 proved it installs 595 on a CPU a). The validity site is
// NOT blocked: its caller does not gate the decider on r3 (S130, re-proven S137), so a flip there changes
// nothing — the two validity lolos (one grapple, one strike) stay open until their deciding site is named.
// Two more test-gated sites were mapped and left alone: the nearest-opponent helper (lr 0x825541A8) holds a
// 362/772 pair-assign gated on the gate function, but that pair has never fired on the phone (the gate
// always returned 0) and its reverser is r31, not the test's a, so a com_a guard would block the wrong
// char; the 0x825D6624 / 0x8253F018 / 0x826BECB4 sites gate on r3 but install no pair (or never returned
// nonzero). The full proof is AUTO-REVERSE-ROUND18-REPORT.md (scratch).
//
// Session 144 (beta.4, the S137 verification + probe round): S144 Step 1 (offline, AUTO-REVERSE-ROUND21-REPORT.md)
// proves the validity flip cannot drive the counter pair — the decider never reads the test result or
// [struct+0x120], and the pair is assigned before the validity phase runs — so the S137 "flip impossible"
// verdict stands with its mechanism corrected. Three log-only probes ride this beta and change nothing:
// the decider-input probe (a seventh hook on the decider entry — the first hook on a fall-through-only
// entry; Session 145 proved it dead and Session 147 replaced it, below), the pair-block probe
// (log-only classification in OnPairAssign, no skip yet), and the new-site probe (LR 0x8254EB44 test +
// LR 0x8254EB58 gate, every hit). The handler/counter-site forces and blocks, the gate force, the
// validity probe and the tip probe are untouched.
//
// Session 147 (beta.5, the pair block for real + the check-B probe): session 064 (beta.4) classified
// every counter pair 1:1 — would-skip 8/8 CPU, would-keep 362/772 x11 = the forced user reversals —
// so OnPairAssign now skips the assignment itself for a would-skip pair while AUTO REVERSE is on (the
// original never runs; neither setter installs the counter pair), and logs each skip. With the toggle
// off nothing is skipped and the would-skip/would-keep lines keep recording. The dead decider-entry
// hook is removed (0 callers; execution arrives by fall-through) and the decider-input probe moves to
// check B (flat sub_8254ABD8), which the decider calls twice — filtered to its two return addresses,
// log-only, the original always called. 208/523/524 join family A from the beta.4 data; 172 stays
// unclassified. The full proof is AUTO-REVERSE-ROUND22-REPORT.md (scratch).
//
// Session 150 (the beta.6 silence): session 066 logged no check-B line, and the dissection showed
// the silence proved nothing — the two decider call sites are alternatives inside a conditional
// table selection (two bypass branches skip check B and still install 595/772), the session had
// exactly one decider pair event, and the announce sat inside the LR filter. The check-B announce
// and first-seen lines now sit before the filter, a tail-check probe (flat sub_825305A0) covers the
// point every decider path passes, and 451 joins family A (the 444/457 strike switch, incoming move
// 901); 560 and 172 stay unclassified.
//
// Session 157 (the upstream strike hunt): session 070 proved the beta.8 gates are not where the
// strike window is decided — the predicate found the human reverser eligible 131 times in five
// bursts during CPU strike moves with no RT, no validity NONZERO and no pair, and the binary hunt
// shows the 523/444/207 sites inside event-driven hit-resolution evaluators (struct in, 1 = handled
// / 0 = keep walking the chain) that never call the interaction test. Three evaluator entries are
// therefore probed log-only below (the 523B entry, the 523A function — which takes a char plus a
// character-table index, not the struct — and the sub-evaluator chain head), announce and
// first-seen before any filter, inputs captured before the original, the original always runs, the
// result captured in a local and never written back. The 523C/523D function stays unhooked: it is
// GAP-after in .pdata and its emitted symbol is unproven. The validity site also logs every
// human-involved call in full now (both chars, human/CPU, moves, clock, predicate-burst flag),
// deduped per burst, so a validity result 0 inside an eligibility burst — or its absence — is
// finally a sample instead of a guess. No return is flipped anywhere in this round.
//
// Session 164 (the narrow strike force): this reopens the validity site S144 closed, narrowly and
// on the record. S144 proved a validity flip cannot drive the decider's counter/hold choice (the
// decider never reads the test result or [struct+0x120]; the pair is assigned before the validity
// phase runs), and that proof stands — this force does not claim to move the decider, and no
// grapple shape is touched. The beta.1 phone log (S163) showed a different thing at b=0 c=0 only:
// the validity result and the strike routing line up without exception (nonzero b0c0 count equals
// the 523B evaluator count; the sub-evaluator chain only follows a validity 0, 523B only a
// validity 1), and a fresh RT edge is what separates a human validity 1 from a 0. So a validity
// 0 is flipped to 1 only for that exact strike-routing shape — caller flat 0x8267D350, b=0, c=0,
// a human, d CPU, neither a referee role (4/5/6/10) — with AUTO REVERSE on, the
// wwe2k14_strike_validity_force kill switch on (default), and the CPU PASSIVE cheat off (its
// slots read as human, so a human reading cannot be trusted while it is on). It is an efficacy
// test, not a proven counter: a natural validity 1 became a counter only one time in three in
// S163, so the force lines plus the pair after each one are the verdict. The beta.1 probes keep
// running unchanged and log the original result; a forced call gets its own line and is not
// logged as a natural NONZERO. The flip is written after the last Caller call, for the same
// restore reason as Session 119.
//
// Session 164 (the grapple-freeze watchdog): sessions 068/075/079 froze after a grapple and a
// pair-block skip (444/772, 595/772) — no move, no pair assign, game/renderer/audio/clock alive,
// SIGNATURE COMEBACK prompt up, recovery only by restarting the match. The watchdog below is
// log-only and adds no hook: the move-start and pair-assign hooks note their activity into the
// session (originals called exactly as before), the cheats tick drives FreezeTick once a frame,
// and after over ten seconds of silence with the match clock still advancing it dumps the last
// move/pair/skip, the cheat switches and both wrestlers' readable state once per episode, plus
// a post-skip state line after each skip (throttled) and a recovered line when activity resumes.
// No return is flipped, no guest state is written, and the pair skip itself is untouched.
// Session 166 sharpened it after beta.2: nine ten-second episodes all recovered on their own
// (longest 13.5 s), so ten seconds is now only counted and snapshotted, and the dump waits
// for twenty seconds and reports whether the pose stood still since the snapshot.
//
// The precedent that a hook fires here at all: sub_825FCEB8 (the OMG hook's test) has no direct `bl` caller in .text either —
// the game reaches these functions through its object dispatch (34,800 `bctrl` sites) — and the OMG hook still fires in production.
#pragma once

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <chrono>
#include <cstdint>

#include "cheats.h"         // g_auto_reverse (the AUTO REVERSE switch; the panel and the launcher write it)
#include "guest_call.h"   // scene_director::Caller (save/restore around a game call)
#include "guest_mem.h"    // scenario::U32/U8 (guest reads)
#include "input_script.h"  // wwe2k14::RightTriggerNow (the RT as the game sees it)
#include "reversal_probe_core.h"

REXCVAR_DECLARE(bool, wwe2k14_strike_validity_force);  // Session 164 kill switch (default on; src/cvars/cvars_5.cpp)

REX_EXTERN(__imp__sub_82655818);  // the interaction test: (A, ?, ?, ?, ?) -> 0 / 1; the executor's reversal sites call it (46 callers)
REX_EXTERN(__imp__sub_825370C8);  // start a move: (char, ?, move in r5) -> the move
REX_EXTERN(__imp__sub_82537040);  // start a move, variant byte in r6: (char, ?, move in r5, variant in r6) -> the move
REX_EXTERN(__imp__sub_824EEAB8);  // assign a paired move: (first char, second char, move in r5, move in r6) -> the pair
REX_EXTERN(__imp__sub_825A0B50);  // Session 118: human (0) or CPU (nonzero) for a char (char) -> COM word; already emitted, no CONFIG entry
REX_EXTERN(__imp__sub_8254E608);  // Session 120: the grapple reversal gate: (partner char) -> 0 / 1; the dispatcher asks it before assigning 362/772
REX_EXTERN(__imp__sub_82537280);  // Session 124: the third move starter: (char, target, move in r5, variant in r6, flag in r7) -> the move; 56 direct bl callers. Session 125: the name is the FLAT address — codegen names functions flat (PE 0x8253C080); the PE name defined no symbol and run #42 failed to link on it.
REX_EXTERN(__imp__sub_8254ABD8);  // Session 147: check B (flat; PE 0x8254F9D8), called from the decider's conditional table selection — the decider-input probe v2 reads its inputs at the decider's two return addresses and always calls the original.
REX_EXTERN(__imp__sub_825305A0);  // Session 150: the decider's tail-check (flat; PE 0x825353A0), on every decider path to the pair — logs the final r28/r29 and the result at the decider's return address, always calls the original.
REX_EXTERN(__imp__sub_8256E478);  // Session 154: the strike counter eligibility predicate (flat; PE 0x82573278; attacker, reverser, mode) — log-only, always calls the original.
REX_EXTERN(__imp__sub_82550920);  // Session 154: the paired value function the 523 sites gate on (flat; PE 0x82555720; char, mode) — log-only, always calls the original.
REX_EXTERN(__imp__sub_824F5000);  // Session 154: the 444/457 move switch's caller (flat; PE 0x824F9E00; reverser, attacker, candidate move) — log-only, always calls the original.
REX_EXTERN(__imp__sub_82680A20);  // Session 157: the 523B evaluator entry (flat; PE 0x82685820; struct) — log-only, always calls the original.
REX_EXTERN(__imp__sub_824F1DA0);  // Session 157: the 523A/207 function (flat; PE 0x824F6BA0; char, character-table index, flag) — log-only, always calls the original.
REX_EXTERN(__imp__sub_82686BE8);  // Session 157: the sub-evaluator chain head (flat; PE 0x8268B9E8; struct) — log-only, always calls the original.
REX_EXTERN(__imp__sub_8225B630);  // Session 166: the 772/772 hold entry (flat; PE 0x82260430; char, char, move, variant, flag) — log-only, always calls the original.

namespace wwe2k14::reversal_probe {

// The Session 118 trace state (one per process; the two hooks below share it).
inline ProbeSession& Session() {
  static ProbeSession session;
  return session;
}

// A guest address is readable only in guest RAM (GameEnv::Plausible, src/situation_director.h); anything else
// reads as 0 and never touches the translator. The char pointers the game passes are real structs, but every
// deref of a pointer read out of guest memory ([a+0x24], the holder chain) goes through this guard.
inline bool Plausible(uint32_t p) { return p >= 0x10000 && p < 0xC0000000u; }
inline uint32_t ReadU32(uint32_t a) { return Plausible(a) ? scenario::U32(a) : 0; }
inline uint8_t ReadU8(uint32_t a) { return Plausible(a) ? scenario::U8(a) : 0; }
// One char's move table (Q8): sub = [char+0xC4C] (the move controller), holder = [sub+0x28],
// count = [holder+0], base = [holder+4]. Each step guarded; ok false when the chain breaks.
inline HolderInfo ReadHolder(uint32_t ch) {
  HolderInfo info;
  const uint32_t sub = ReadU32(ch + 0xC4C);
  if (!Plausible(sub)) return info;
  const uint32_t holder = ReadU32(sub + 0x28);
  if (!Plausible(holder)) return info;
  info.holder = holder;
  info.count = ReadU32(holder + 0);
  info.base = ReadU32(holder + 4);
  info.ok = true;
  return info;
}
// One char's current move id, the way the decider reads it (Session 144, Step 1): the move id is the
// halfword at [[char+0x1C]] — the decider loads [d+28] then `lhz 0(...)` (PE 0x82691208-0x8269120C for
// d, 0x82691170-0x82691178 for a). The halfword is the high half of the big-endian word at that address.
// 0 when the chain is unreadable (the pointer at [char+0x1C] is the same word OnHandlerCall logs as d28).
inline uint32_t ReadMoveId(uint32_t ch) {
  const uint32_t p = ReadU32(ch + 0x1C);
  if (!Plausible(p)) return 0;
  return (ReadU32(p) >> 16) & 0xFFFFu;
}
// One human/CPU reading through the game's own predicate and the Caller save/restore (0 = human).
// The Caller restores the whole context snapshot it was built from, so a result already captured
// in a local survives it; nothing here writes the context.
inline uint32_t ReadCom(PPCContext& ctx, uint8_t* base, uint32_t ch) {
  scene_director::Caller call(ctx, base);
  return call(__imp__sub_825A0B50, {ch});
}

// Session 164: wall milliseconds for the freeze watchdog (the breakpoint probe's steady-clock
// shape). The silence threshold is wall time because the match clock's rate follows the
// frame-rate lock; the session still requires the clock to advance, so a pause cannot fire it.
inline uint64_t FreezeNowMs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}
// One wrestler's state for a freeze line: the running move id and the three words the existing
// probes already read ([char+0x4C4] state id, the decider inputs [char+0x164]/[char+0x3A4]).
// Every read goes through the Plausible guard; an unreadable char reads as zeros.
inline FreezeCharState ReadFreezeCharState(uint32_t ch) {
  FreezeCharState state;
  state.ch = ch;
  state.move = ReadMoveId(ch);
  state.state = ReadU32(ch + 0x4C4);
  state.f164 = ReadU32(ch + 0x164);
  state.f3a4 = ReadU32(ch + 0x3A4);
  return state;
}
// The watchdog tick, called once a frame from the cheats tick before its idle return, so it
// runs with every cheat off. The announce sits before any filter (liveness): if this tick runs
// at all, the first frame leaves the line, and later silence means no episode, not a dead probe.
// Outside an armed silence this is one clock read plus the session's gates; the char-state
// reads run only when an episode could actually dump, which the session decides — so they run
// every tick while armed, guarded and read-only, and the dump carries the state as it stands.
inline void FreezeTick(PPCContext&, uint8_t*) {
  ProbeSession& s = Session();
  if (const std::string announced = s.FreezeAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  const uint32_t clock = ReadU32(kMatchClock);
  if (clock == 0 || !s.freeze_armed()) {
    // Still feed the tick so its clock-freshness tracking stays honest across menus and the
    // bell; the session's gates return "" here by construction.
    s.FreezeTick(FreezeNowMs(), clock, FreezeCheats{}, FreezeCharState{}, FreezeCharState{});
    return;
  }
  const auto chars = s.FreezeChars();
  FreezeCheats switches;
  switches.finisher = cheats::g_inf_finisher.load(std::memory_order_acquire);
  switches.signature = cheats::g_inf_signature.load(std::memory_order_acquire);
  switches.passive = cheats::g_cpu_passive.load(std::memory_order_acquire);
  switches.omg = cheats::g_omg_ring.load(std::memory_order_acquire);
  switches.auto_reverse = cheats::g_auto_reverse.load(std::memory_order_acquire);
  if (const std::string dump = s.FreezeTick(FreezeNowMs(), clock, switches, ReadFreezeCharState(chars.first),
                                            ReadFreezeCharState(chars.second));
      !dump.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", dump);
}

// A test call from the handler (lr 0x825517B0), return 0 included: the RT question is decided by the return-0
// lines, not the NONZERO ones. com_a/com_d are the human/CPU readings taken by the caller, so the force decision
// and this log use the same reading; forced is true when the caller flipped the original's 0 to 1 (Session 119),
// so the line below logs the result the game acts on. No Caller runs after the flip, so the 1 survives into the
// handler; this function only reads guest memory and logs.
inline void OnHandlerCall(PPCContext& ctx, uint8_t* base, uint32_t a, uint32_t b, uint32_t d, uint32_t result,
                          uint32_t com_a, uint32_t com_d, bool forced) {
  ProbeSession& s = Session();
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  if (const std::string announced = s.Announce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  // The right trigger as the game sees it (user 0): the same override the game polls, replay + script + pad
  // filters included — the touch RT button only reaches the game through the pad filter, so polling the raw
  // entry would miss it. -1 = no pad.
  const int rt = wwe2k14::RightTriggerNow();
  // The candidate RT-carrier fields (analysis §4.3): the byte at [[a+0x24]] ([a+0x24] is a pointer), the
  // [d+0x28] word, and the [a+0x4C4]/[d+0x4C4] state ids. The field that moves with RT is its carrier.
  const uint32_t p24_ptr = ReadU32(a + 0x24);
  const bool p24_ok = Plausible(p24_ptr);
  const uint8_t p24 = p24_ok ? ReadU8(p24_ptr) : 0;
  const HandlerEvent ev{a, d, b, result, rt, com_a, com_d, p24, p24_ok,
                        ReadU32(d + 0x28), ReadU32(a + 0x4C4), ReadU32(d + 0x4C4), clock, forced};
  if (const std::string holder_a = s.Holder(a, ReadHolder(a)); !holder_a.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", holder_a);
  if (const std::string holder_d = s.Holder(d, ReadHolder(d)); !holder_d.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", holder_d);
  REXLOG_INFO("[wwe2k14][reversal-probe] {}", s.HandlerCall(ev));
  if (forced)
    REXLOG_INFO("[wwe2k14][director] auto reverse forced: a={} (human) reverses d={} clock {}", Hex(a), Hex(d), clock);
}

inline void OnInteractionTest(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), c = uint32_t(ctx.r5.u64), d = uint32_t(ctx.r6.u64),
                 e = uint32_t(ctx.r7.u64);
  __imp__sub_82655818(ctx, base);  // the original first: its side effects already happened before any force
  uint32_t result = ctx.r3.u32;
  if (IsHandlerSite(lr)) {
    // Human/CPU per participant, through the game's own predicate (already emitted; the Caller saves and
    // restores every register around each call, so the hook context comes back as the original left it).
    scene_director::Caller call(ctx, base);
    const uint32_t com_a = call(__imp__sub_825A0B50, {a});
    const uint32_t com_d = call(__imp__sub_825A0B50, {d});
    // Session 119 (Auto Reverse, the force): the handler's call IS the game's reversal window — the handler
    // only calls the test while its gate [H+0x2C] is open and its timer has passed the threshold — so a 0 here,
    // with the toggle on and the reverser human, is flipped to 1. No trigger press is read: run 034 proved a
    // human reversal never carries one, and the test, the handler and their chain read no controller state at
    // all. The flip only changes what the handler does with the answer; the dispatcher and helper sites never
    // reach this branch, and a CPU reverser (com_a != 0) is never flipped. The force is written AFTER the last
    // Caller call above: the Caller snapshots the context at construction and restores it after each call, so
    // a force written before one would be wiped by the restore. Nothing after the flip touches the context
    // (OnHandlerCall only reads guest memory and logs), so the 1 survives into the handler.
    bool forced = false;
    if (result == 0 && com_a == 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      ctx.r3.u32 = 1;
      result = 1;
      forced = true;
    }
    // Session 137 (beta.2, the CPU block): the mirror of the force above. The handler's branch right
    // after the test call is `cmpwi r3,0; beq 0x825566C0` (PE), so a 1 here with a CPU reverser is a CPU
    // reversal the handler is about to install (362/772 or a 79x pair) — with the toggle on it is flipped
    // to 0 and the handler takes its zero path (closes the gate, installs no pair). The force and the
    // block are mutually exclusive (result 0 + human vs result 1 + CPU); the block is written AFTER the
    // last Caller call above, for the same restore reason as the force. The handler line below logs the
    // result the game acts on (0), and the blocked line names the CPU reverser. Session 051 proved the
    // path exists on the phone (4 CPU reversals before the direction fix); session 054 had no CPU handler
    // window, so the phone test decides whether the block fires there.
    bool blocked = false;
    if (result == 1 && com_a != 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      ctx.r3.u32 = 0;
      result = 0;
      blocked = true;
    }
    OnHandlerCall(ctx, base, a, b, d, result, com_a, com_d, forced);
    if (blocked)
      REXLOG_INFO("[wwe2k14][director] {}", BlockedText(a, d, ReadU32(kMatchClock)));
    return;
  }
  if (IsExecutorReversalSite(lr)) {
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", ExecutorSiteText(lr, a, b, c, d, e, result));
  } else if (IsCounterSite(lr)) {
    // Session 137 (beta.2, the CPU block): the counter site (lr 0x825D5F30). Its branch right after the
    // test call is `cmpwi r3,0; beq 0x825DAD90` (PE), so a 1 here with a CPU reverser installs the counter
    // pair (595 on a, 772 on the other char) through the single-char setter — with the toggle on it is
    // flipped to 0 and the site takes its zero path (cleanup, return 0). The test's a is the reverser
    // here, so the block guards on com_a exactly like the handler. The flip is written AFTER the Caller
    // call below, for the same restore reason as the handler force. The logging below runs on the result
    // the game acts on, so a blocked call logs as a first-seen 0 (if first) and never as a NONZERO.
    // Session 054 proved the path on the phone: a NONZERO for a=Taker (CPU) was followed 1 ms later by
    // a move start whose caller is the return address of the starter `bl` on the site's nonzero path.
    scene_director::Caller call(ctx, base);
    const uint32_t com_a = call(__imp__sub_825A0B50, {a});
    bool blocked = false;
    if (result == 1 && com_a != 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      ctx.r3.u32 = 0;
      result = 0;
      blocked = true;
    }
    if (blocked)
      REXLOG_INFO("[wwe2k14][director] {}", CounterBlockedText(a, ReadU32(kMatchClock)));
    const bool first = NoteTestSite(lr);
    if (result != 0) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", NonzeroTestText(lr, a, b, c, d, e, result));
    } else if (first) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", TestSiteFirstSeenText(lr, a, b, c, d, e, result));
    }
  } else if (IsValiditySite(lr)) {
    // Session 130 (beta.8, the validity-site liveness probe): the validity site is counted on
    // every call, first-seen per (b, c, result), and the first three result-0 examples per
    // match. The NONZERO line below is unchanged (every natural hit, as before); the session's
    // counters and the summary carry the 0-vs-1 split per window, so one phone match tells a
    // live site returning 0 from a site that never runs. Session 164 adds the one narrow force
    // at the end of this branch (below); everything before it still logs the original result.
    ProbeSession& s = Session();
    const uint32_t clock = ReadU32(kMatchClock);
    if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
    if (const std::string announced = s.Announce(); !announced.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
    if (const std::string line = s.ValidityCall(b, c, result, a, d, e, clock); !line.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", line);
    // Session 157: every validity call in full (human/CPU and current moves for both chars, the
    // clock, the predicate-burst flag), deduped per burst inside the session and logged only when
    // a human is involved. The com readings run after the original through the Caller save/restore
    // (the result is already captured in a local, and the restore puts it back in r3 untouched);
    // an unreadable char reads as com 0xFFFFFFFF so it can never pass as human.
    const uint32_t com_a = Plausible(a) ? ReadCom(ctx, base, a) : 0xFFFFFFFFu;
    const uint32_t com_d = Plausible(d) ? ReadCom(ctx, base, d) : 0xFFFFFFFFu;
    const uint32_t a_move = ReadMoveId(a), d_move = ReadMoveId(d);
    if (const std::string detail = s.ValidityDetail(lr, a, com_a, a_move, d, com_d, d_move, b, c, e, result, clock);
        !detail.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", detail);
    if (result != 0)
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", NonzeroTestText(lr, a, b, c, d, e, result));
    // Session 164 (the narrow strike force): flip this 0 to 1 only for the exact strike-routing
    // shape S163 named — this caller, b=0, c=0, a human, d CPU, neither a referee role — with
    // AUTO REVERSE on, the kill switch on, and CPU PASSIVE off (its slots read as human). This
    // reopens the site S144 closed for the decider's counter/hold choice; it does not claim to
    // move the decider, and every other shape keeps the original result exactly (the guard is
    // StrikeValidityForce in the core, host-tested shape by shape). The flip is written after
    // the last Caller call above, for the same restore reason as Session 119, and each force
    // logs its own line instead of a NONZERO line, so natural and forced 1s stay separable.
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
      s.StrikeValidityForcedNote();
      REXLOG_INFO("[wwe2k14][director] {}", StrikeValidityForcedText(a, a_move, d, d_move, clock));
    }
  } else if (IsNewSite(lr)) {
    // Session 144 (beta.4, the new-site probe): the test call at LR flat 0x8254EB44 (S143 §5) has never
    // fired on any phone log, so every call is logged (0 included) — a result-0 call is evidence the site
    // runs and the game refuses there, not evidence it never runs. The gate result comes from OnGrappleGate
    // (LR 0x8254EB58, every hit) and the pair, if installed, from OnPairAssign (caller 0x8254EB90).
    // Log-only; no force, no block.
    ProbeSession& s = Session();
    const uint32_t clock = ReadU32(kMatchClock);
    if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
    if (const std::string announced = s.Announce(); !announced.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
    s.NewSiteNote();
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", NewSiteText(lr, a, b, c, d, e, result));
  } else {
    const bool first = NoteTestSite(lr);
    if (result != 0) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", NonzeroTestText(lr, a, b, c, d, e, result));
    } else if (first) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", TestSiteFirstSeenText(lr, a, b, c, d, e, result));
    }
  }
}

// Session 147 (beta.5, the decider-input probe v2): the beta.4 hook sat on the decider entry itself
// and session 064 proved it never fires — the entry has no caller at all, execution arrives by
// fall-through inside the evaluator body (S145 census of the whole .text). This hook sits on check B
// instead (flat sub_8254ABD8, PE 0x8254F9D8): a real entry with its own prologue and 5 direct `bl`
// callers, two of them the decider's (return addresses flat 0x8268C454 / 0x8268C484, verified from
// the disc image). Only the decider's two calls are logged in detail. At those calls r31 is the
// struct, r30 the table base, and d/a are [struct+0x100] / [struct+0x110] (the loads right before
// each `bl`); the inputs are captured and logged BEFORE the original runs, and the original always
// runs — log-only, so the game plays exactly as before. The pair line after it is the outcome.
//
// Session 150: session 066 was silent here, and the silence proved nothing — the two decider sites
// are alternatives inside a conditional table selection (two bypass branches, PE 0x82691188 and
// PE 0x82691198, jump past check B and still install 595/772), the session had one decider pair
// event, and the announce sat inside the LR filter. The announce and a first-seen line per caller
// now sit BEFORE the filter: if the hook is alive, the first caller of any kind leaves a line, and
// silence next time means the hook itself is never reached.
inline void OnCheckB(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.CheckBAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteCheckBSite(lr)) REXLOG_INFO("[wwe2k14][reversal-probe] {}", CheckBFirstSeenText(lr));
  if (IsCheckBDeciderSite(lr)) {
    const uint32_t struct_ptr = uint32_t(ctx.r31.u64);
    const uint32_t r30 = uint32_t(ctx.r30.u64);
    const uint32_t stack_arg = ReadU32(uint32_t(ctx.r1.u64) + 144);
    const uint32_t d = ReadU32(struct_ptr + 0x100), a = ReadU32(struct_ptr + 0x110);
    if (const std::string summary = s.CheckBoundary(ReadU32(kMatchClock)); !summary.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                CheckBInputText(lr, struct_ptr, d, a, ReadMoveId(d), ReadMoveId(a), stack_arg, r30));
    s.CheckBNote();
  }
  __imp__sub_8254ABD8(ctx, base);  // the original always runs; this probe only reads and logs
}

// Session 150: the tail-check probe. The decider's last check before the gap and the pair assignment
// (flat sub_825305A0, PE 0x825353A0; the decider calls it at PE 0x82691300, return address flat
// 0x8268C504) sits after the join of the table selection and both bypass branches, so every decider
// pass that reaches the pair goes through it — the coverage check B cannot give. At the decider's
// call r31 is the struct, r30 the table base, r28/r29 the final selection, r3 = d and r4 = a (the
// loads right before the `bl`), and the stack arg [r1+144] is still readable. The inputs are
// captured before the original runs; the result (1 = on to the gap and the pair) is logged with
// them, and the pair line after it is the outcome. Announce and first-seen sit before the LR
// filter, like check B now does; the original always runs — log-only.
inline void OnTailCheck(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.TailCheckAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteTailCheckSite(lr)) REXLOG_INFO("[wwe2k14][reversal-probe] {}", TailCheckFirstSeenText(lr));
  if (IsDispatcherTailCheckSite(lr)) {
    // Session 166: the same function is the dispatcher's distance check at its head (r3 = the
    // attacker, r4 = the defender; a 0 diverts past the hold entry into the alternative
    // branches). Log it in full when a human is involved, so a forced window that became a
    // counter can be told apart from one the hold entry claimed. Original first, result read
    // into a local, human/CPU after it through the Caller save/restore — log-only.
    const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64);
    const uint32_t a_move = ReadMoveId(a), b_move = ReadMoveId(b);
    const uint32_t clock = ReadU32(kMatchClock);
    __imp__sub_825305A0(ctx, base);  // the original always runs; this probe only reads and logs
    const uint32_t result = uint32_t(ctx.r3.u64);
    const uint32_t com_a = Plausible(a) ? ReadCom(ctx, base, a) : 0xFFFFFFFFu;
    const uint32_t com_b = Plausible(b) ? ReadCom(ctx, base, b) : 0xFFFFFFFFu;
    if (com_a == 0 || com_b == 0)
      REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                  DispatcherTailCheckText(lr, a, com_a, a_move, b, com_b, b_move, clock, result));
    return;
  }
  if (!IsTailCheckDeciderSite(lr)) {
    __imp__sub_825305A0(ctx, base);  // not the decider: pass straight through
    return;
  }
  const uint32_t struct_ptr = uint32_t(ctx.r31.u64);
  const uint32_t r28 = uint32_t(ctx.r28.u64), r29 = uint32_t(ctx.r29.u64), r30 = uint32_t(ctx.r30.u64);
  const uint32_t stack_arg = ReadU32(uint32_t(ctx.r1.u64) + 144);
  const uint32_t d = ReadU32(struct_ptr + 0x100), a = ReadU32(struct_ptr + 0x110);
  const uint32_t d_move = ReadMoveId(d), a_move = ReadMoveId(a);
  if (const std::string summary = s.CheckBoundary(ReadU32(kMatchClock)); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  __imp__sub_825305A0(ctx, base);  // the original always runs; this probe only reads and logs
  REXLOG_INFO("[wwe2k14][reversal-probe] {}",
              TailCheckText(lr, struct_ptr, d, a, d_move, a_move, r28, r29, stack_arg, r30, uint32_t(ctx.r3.u64)));
  s.TailCheckNote();
}

// Session 154 (the strike hunt): session 068 proved the manual strike counters never pass the
// decider — 523/772 installs through four sites gated by one eligibility predicate (flat
// sub_8256E478, PE 0x82573278; r3 = attacker, r4 = reverser, r5 = mode) plus the paired value
// function below, and 444/457 through a move switch whose caller is flat sub_824F5000
// (PE 0x824F9E00; r3 = reverser, r4 = attacker, r5 = candidate move). No log has yet shown a
// failed strike window reaching any of these gates, or which gate refuses it, so the three hooks
// here are log-only: announce and first-seen before any filter, inputs captured before the
// original, the original always runs, and no return is flipped. A normal match then separates
// the three shapes that decide the next round: the gates are never reached without RT (the
// decision sits further upstream), the predicate refuses a human reverser at a 523 site (the
// one shape a selective force could flip), or the paired value returns -1 (a predicate force
// alone would not install the pair).
inline void OnStrikePredicate(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.StrikePredicateAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteStrikePredicateSite(lr)) REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikePredicateFirstSeenText(lr));
  const uint32_t attacker = uint32_t(ctx.r3.u64), reverser = uint32_t(ctx.r4.u64), mode = uint32_t(ctx.r5.u64);
  const uint32_t attacker_move = ReadMoveId(attacker), reverser_move = ReadMoveId(reverser);
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  __imp__sub_8256E478(ctx, base);  // the original always runs; this probe only reads and logs
  const uint32_t result = uint32_t(ctx.r3.u64);
  const uint32_t com_attacker = ReadCom(ctx, base, attacker);
  const uint32_t com_reverser = ReadCom(ctx, base, reverser);
  const bool human_involved = com_attacker == 0 || com_reverser == 0;
  s.StrikePredicateNote(human_involved, IsStrike523Site(lr), com_reverser == 0, result, mode, clock);
  if (human_involved || IsStrike523Site(lr))
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                StrikePredicateText(lr, attacker, com_attacker, attacker_move, reverser, com_reverser,
                                    reverser_move, mode, clock, result));
}

inline void OnStrikePairValue(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.StrikePairValueAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteStrikePairValueSite(lr)) REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikePairValueFirstSeenText(lr));
  const uint32_t ch = uint32_t(ctx.r3.u64), mode = uint32_t(ctx.r4.u64);
  const uint32_t move = ReadMoveId(ch);
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  __imp__sub_82550920(ctx, base);  // the original always runs; this probe only reads and logs
  const int32_t result = int32_t(ctx.r3.u32);
  const uint32_t com = ReadCom(ctx, base, ch);
  s.StrikePairValueNote(com == 0, result);
  if (com == 0)
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikePairValueText(lr, ch, com, move, mode, clock, result));
}

inline void OnStrikeSwitchCaller(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.StrikeSwitchCallerAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteStrikeSwitchCallerSite(lr))
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikeSwitchCallerFirstSeenText(lr));
  const uint32_t reverser = uint32_t(ctx.r3.u64), attacker = uint32_t(ctx.r4.u64),
                 candidate = uint32_t(ctx.r5.u64);
  const uint32_t reverser_move = ReadMoveId(reverser), attacker_move = ReadMoveId(attacker);
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  __imp__sub_824F5000(ctx, base);  // the original always runs; this probe only reads and logs
  const uint32_t result = uint32_t(ctx.r3.u64);
  const uint32_t com_reverser = ReadCom(ctx, base, reverser);
  const uint32_t com_attacker = ReadCom(ctx, base, attacker);
  const bool human_involved = com_reverser == 0 || com_attacker == 0;
  s.StrikeSwitchCallerNote(human_involved);
  if (human_involved)
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                StrikeSwitchCallerText(lr, reverser, com_reverser, reverser_move, attacker, com_attacker,
                                       attacker_move, candidate, clock, result));
}

// Session 157 (the upstream strike hunt): the evaluator entries. The 523B entry and the
// sub-evaluator chain head both take the hit struct in r3 ([struct+256] attacker, [struct+272]
// defender/reverser, [struct+292] move — proven from the callers and the bodies, see
// src/reversal_probe_core.h), so they share this shape: announce and first-seen before the detail
// filter, struct fields and both chars' moves captured before the original, the original always
// runs, the result captured in a local, human/CPU read after it through the Caller save/restore
// (which restores the context the original left, result included), and the detail line only when
// a human is involved. Nothing is written back: a forced "handled" with no pair installed would
// leave the interaction state stuck, so this round only names which claim took the hit.
inline void OnStrikeEvaluatorStruct(PPCContext& ctx, uint8_t* base, void (*original)(PPCContext&, uint8_t*),
                                    StrikeEvaluator kind) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.StrikeEvaluatorAnnounce(kind); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteStrikeEvaluatorSite(lr))
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikeEvaluatorFirstSeenText(kind, lr));
  const uint32_t struct_ptr = uint32_t(ctx.r3.u64);
  const uint32_t attacker = ReadU32(struct_ptr + 256), defender = ReadU32(struct_ptr + 272);
  const uint32_t move = ReadU32(struct_ptr + 292);
  const uint32_t attacker_move = ReadMoveId(attacker), defender_move = ReadMoveId(defender);
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  original(ctx, base);  // the original always runs; this probe only reads and logs
  const uint32_t result = uint32_t(ctx.r3.u64);
  const uint32_t com_attacker = Plausible(attacker) ? ReadCom(ctx, base, attacker) : 0xFFFFFFFFu;
  const uint32_t com_defender = Plausible(defender) ? ReadCom(ctx, base, defender) : 0xFFFFFFFFu;
  const bool human_involved = com_attacker == 0 || com_defender == 0;
  s.StrikeEvaluatorNote(kind, human_involved, result);
  if (human_involved)
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                StrikeEvaluatorText(StrikeEvaluatorLabel(kind), lr, struct_ptr, attacker, com_attacker,
                                    attacker_move, defender, com_defender, defender_move, move, clock, result));
}

// Session 157: the 523A function does not take the struct — r3 is a char, r4 an index into the
// 9-slot character table (the body loads table[r4] as the other char; its one caller passes
// [defender+1220] there), r5 the caller's [struct+288] flag. The probe reads the same table slot,
// guarded to the table's entries, so both chars are on the line. Same liveness and log-only rules
// as the struct evaluators above; the caller ignores this function's result (it returns 1 either
// way), and the result is still only read, never written.
inline void OnStrikeEvaluator523A(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.StrikeEvaluatorAnnounce(StrikeEvaluator::k523A); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteStrikeEvaluatorSite(lr))
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikeEvaluatorFirstSeenText(StrikeEvaluator::k523A, lr));
  const uint32_t ch = uint32_t(ctx.r3.u64), index = uint32_t(ctx.r4.u64), flag = uint32_t(ctx.r5.u64);
  const uint32_t index_char = index < kCharTableSlots ? ReadU32(kCharTable + index * 4) : 0;
  const uint32_t ch_move = ReadMoveId(ch), index_move = ReadMoveId(index_char);
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  __imp__sub_824F1DA0(ctx, base);  // the original always runs; this probe only reads and logs
  const uint32_t result = uint32_t(ctx.r3.u64);
  const uint32_t com_ch = Plausible(ch) ? ReadCom(ctx, base, ch) : 0xFFFFFFFFu;
  const uint32_t com_index = Plausible(index_char) ? ReadCom(ctx, base, index_char) : 0xFFFFFFFFu;
  const bool human_involved = com_ch == 0 || com_index == 0;
  s.StrikeEvaluatorNote(StrikeEvaluator::k523A, human_involved, result);
  if (human_involved)
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                StrikeEvaluator523AText(lr, ch, com_ch, ch_move, index, index_char, com_index, index_move, flag,
                                        clock, result));
}

// Session 166 (the 42040 hold probe): the 772/772 hold entry at the dispatcher's head (flat
// sub_8225B630, PE 0x82260430; r3/r4 the two chars, r5 the attacker move, r6 its variant byte,
// r7 a flag). A nonzero return installs the hold pair and ends the dispatcher before the 523B
// gate and the decider, which is where session 081's move-42040 force stopped. Announce and
// first-seen sit before the filter, inputs are captured before the original, the original
// always runs and its result is only read — log-only, like the evaluator probes above. The
// detail line fires when a human is involved; the dispatcher's own call (return address flat
// 0x8268A44C) is the one that lines up with a forced strike window.
inline void OnHoldEntry(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  ProbeSession& s = Session();
  if (const std::string announced = s.HoldEntryAnnounce(); !announced.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", announced);
  if (NoteHoldEntrySite(lr)) REXLOG_INFO("[wwe2k14][reversal-probe] {}", HoldEntryFirstSeenText(lr));
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), move = uint32_t(ctx.r5.u64),
                 variant = uint32_t(ctx.r6.u64), flag = uint32_t(ctx.r7.u64);
  const uint32_t a_move = ReadMoveId(a), b_move = ReadMoveId(b);
  const uint32_t clock = ReadU32(kMatchClock);
  if (const std::string summary = s.CheckBoundary(clock); !summary.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", summary);
  __imp__sub_8225B630(ctx, base);  // the original always runs; this probe only reads and logs
  const uint32_t result = uint32_t(ctx.r3.u64);
  const uint32_t com_a = Plausible(a) ? ReadCom(ctx, base, a) : 0xFFFFFFFFu;
  const uint32_t com_b = Plausible(b) ? ReadCom(ctx, base, b) : 0xFFFFFFFFu;
  if (com_a == 0 || com_b == 0)
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                HoldEntryText(lr, a, com_a, a_move, b, com_b, b_move, move, variant, flag, clock, result));
}

inline void OnPairAssign(PPCContext& ctx, uint8_t* base) {
  const uint32_t a = uint32_t(ctx.r3.u64), b = uint32_t(ctx.r4.u64), move_x = uint32_t(ctx.r5.u64),
                 move_y = uint32_t(ctx.r6.u64), lr = uint32_t(ctx.lr);
  // Session 147 (beta.5, the pair block for real): session 064 (beta.4) classified every counter
  // pair 1:1 with its pair assign — would-skip 8/8 CPU, would-keep 362/772 x11 = the 11 forced user
  // reversals, no classification gap (S145) — so a would-skip pair is now actually skipped while
  // AUTO REVERSE is on: the original never runs, neither setter installs the counter pair, and both
  // wrestlers stay in their current interaction move. Each skip is logged (pair block skipped, with
  // the match clock, so the game re-installing the same pair shows as repeated skips) and there is
  // no pair-assign line for a skipped pair, because none was assigned. With the toggle off nothing
  // is skipped and the would-skip / would-keep / unclassified lines keep recording exactly as in
  // beta.4. The human/CPU reading is taken before the original (the skip decision needs it; the
  // pair assignment does not write the COM word) and only for classified counter pairs, through the
  // game's own predicate and the Caller save/restore, exactly like the handler and counter-site
  // blocks. Family A (reverser-first) skips a CPU first char; family B (attacker-first) skips a
  // HUMAN first char (its reverser is CPU). The lock/hold 772/772 and the dispatcher 323/772 are
  // never blocked and get no line; neither do pairs whose second move is not 772. No ctx write is
  // needed on the skip path: the pair assignment's return value is incidental (the second setter's
  // r3) and its callers ignore it (handler, decider pair-select and strike fragment all overwrite
  // r3 before reading it — verified from the disc image), and caller-saved registers simply keep
  // their entry values, which compiled callers cannot rely on either way.
  const PairBlockFamily family = ClassifyPair(move_x, move_y);
  const bool classified = family != PairBlockFamily::kNotCounter && family != PairBlockFamily::kNever;
  uint32_t com_a = 0;
  bool would_skip = false;
  if (classified) {
    scene_director::Caller call(ctx, base);
    com_a = call(__imp__sub_825A0B50, {a});
    would_skip = PairBlockWouldSkip(family, com_a);
    if (would_skip && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
      Session().PairBlockSkippedNote();
      REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                  PairBlockSkippedText(family, move_x, move_y, a, com_a, lr, ReadMoveId(a), ReadMoveId(b),
                                       ReadU32(kMatchClock)));
      if (const std::string outcome = Session().PairAssignSkipped(move_x, move_y, lr); !outcome.empty())
        REXLOG_INFO("[wwe2k14][reversal-probe] {}", outcome);
      // Session 164: the skip arms the freeze watchdog and leaves a post-skip state line (both
      // chars, throttled in the session). Log-only; the skip decision above is untouched.
      {
        const uint64_t now_ms = FreezeNowMs();
        const uint32_t clock = ReadU32(kMatchClock);
        if (const std::string recovered =
                Session().FreezeNotePair(now_ms, clock, a, b, move_x, move_y, lr, true, true, com_a);
            !recovered.empty())
          REXLOG_INFO("[wwe2k14][reversal-probe] {}", recovered);
        if (const std::string state = Session().FreezePostSkip(now_ms, clock, com_a, lr, ReadFreezeCharState(a),
                                                                ReadFreezeCharState(b));
            !state.empty())
          REXLOG_INFO("[wwe2k14][reversal-probe] {}", state);
      }
      return;  // the original never runs: the counter pair is not installed
    }
  }
  __imp__sub_824EEAB8(ctx, base);
  REXLOG_INFO("[wwe2k14][reversal-probe] {}", PairAssignText(a, b, move_x, move_y, lr));
  // Session 164: every assigned pair is watchdog activity (the 323/772 grapple pair also arms
  // it); a recovered line here ends a dumped silent episode. Log-only, after the original.
  if (const std::string recovered = Session().FreezeNotePair(FreezeNowMs(), ReadU32(kMatchClock), a, b, move_x,
                                                             move_y, lr, false, classified, com_a);
      !recovered.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", recovered);
  if (const std::string outcome = Session().PairAssign(move_x, move_y, lr); !outcome.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", outcome);
  if (classified) {
    Session().PairBlockNote(family, would_skip);
    REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                PairBlockText(family, move_x, move_y, a, com_a, lr, ReadMoveId(a), ReadMoveId(b)));
  }
}

inline void OnMoveStart(PPCContext& ctx, uint8_t* base, void (*original)(PPCContext&, uint8_t*), const char* fn, bool has_variant) {
  const uint32_t move = ctx.r5.u32;
  if (!IsReversalMove(move)) {
    const uint32_t ch = uint32_t(ctx.r3.u64), target = uint32_t(ctx.r4.u64), variant = has_variant ? uint32_t(ctx.r6.u64) : 0,
                   lr = uint32_t(ctx.lr);
    const uint32_t clock = ReadU32(kMatchClock);
    original(ctx, base);
    // Session 164: every move start is watchdog activity (move 100 also arms it), noted after
    // the original so the freeze sequence's last move is the one the game actually started.
    if (const std::string recovered = Session().FreezeNoteMove(FreezeNowMs(), clock, fn, move, ch, target, lr);
        !recovered.empty())
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", recovered);
    // Session 122 (the strike probe): a base move (< 1000) is logged on EVERY start, not first-seen — a
    // strike reversal starts a base move on the user, and first-seen hides it when that move already started
    // earlier in the match for another reason. Moves >= 1000 keep the first-seen line (the 50k+ moves would
    // spam); grapple pairs never reach here (they are instantiated via sub_82670268, not started).
    // Session 124 (beta.7, the post-edge window): a move of ANY id that starts within 120 frames after an
    // RT edge is logged every hit too, with its frame distance from the edge — run 042 proved the beta.6
    // probe blind to a strike reversal that starts a 50k move twice (first-seen hides the second start) and
    // to one that starts through the third starter (unhooked). Outside the window the old rules apply; a
    // move first seen inside the window still gets its first-seen line later, outside it.
    if (move < 1000) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", MoveStartEveryHitText(fn, move, ch, target, variant, lr));
    } else if (Session().InEdgeWindow(clock)) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}",
                  MoveStartEdgeWindowText(fn, move, ch, target, variant, lr, Session().EdgeAge(clock)));
    } else if (NoteMoveStart(fn, move)) {
      REXLOG_INFO("[wwe2k14][reversal-probe] {}", MoveFirstSeenText(fn, move, ch, target, variant, lr));
    }
    return;
  }
  const uint32_t ch = uint32_t(ctx.r3.u64), target = uint32_t(ctx.r4.u64), variant = has_variant ? uint32_t(ctx.r6.u64) : 0,
                 lr = uint32_t(ctx.lr);
  original(ctx, base);
  REXLOG_INFO("[wwe2k14][reversal-probe] {}", MoveStartText(fn, ch, target, variant, lr));
  if (const std::string recovered =
          Session().FreezeNoteMove(FreezeNowMs(), ReadU32(kMatchClock), fn, move, ch, target, lr);
      !recovered.empty())
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", recovered);
}

// Session 124 (beta.7, the post-edge window and the third starter): run 042 proved the beta.6 probe blind
// in two ways. First, a strike reversal that starts a move over 1000 twice is hidden after its first start
// (first-seen only), so OnMoveStart above now logs every hit for any move that starts within 120 frames
// after an RT edge, with its frame distance from the edge; the tick records each edge into the session
// (src/cheats_tick.h). Second, a whole third move starter was never hooked: sub_82537280 (flat; PE 0x8253C080)
// starts the slot-59/63 moves — including the two test-gated slot-63 branches, one of which ran in run 042 —
// and no move that starts through it ever reached a log. It is hooked below the same way as the other two
// starters (same OnMoveStart, variant in r6 — proven from the disassembly: every call site sets r6 before
// the call, and the starter saves r6 and passes it back as the core's fourth argument). The entry is
// INTERIOR in .pdata 0x8253BF58-0x8253C0E8 and its epilogue sits at the next entry's start, so the emitted
// code was verified whole before this shipped (see wwe2k14_manifest.toml). Session 125: the hook was first
// written with the PE name (sub_8253C080) and run #42 failed to link — undefined symbol __imp__sub_8253C080.
// Codegen names functions by their FLAT address, so the hook, the REX_EXTERN and the log label all use
// 0x82537280; the CONFIG entry was flat all along, which is why the thunk itself was emitted fine.
//
// Session 120 (Auto Reverse, the dispatcher gate): the handler hook only fires while an H object exists with a
// human defender, and run 038 proved the CPU's grapples on a passive user never create one. The dispatcher's
// reversal branch asks the gate sub_8254E608(partner) and assigns 362/772 only on nonzero, so the force rides
// the gate: original first, and a 0 is flipped to 1 only when the call came from the dispatcher, the toggle is
// on, and the partner (the would-be reverser) is human. The flip is written after the Caller call, for the same
// restore reason as Session 119; the gate call is logged on every force or nonzero, and once per caller
// otherwise, so the phone run shows whether the gate fires during CPU grapples at all.
//
// Session 122 (the strike probe): the user's RT reversals leave no trace in any hook — a strike reversal is a
// different mechanic from the grapple reversal, and its deciding site is still unnamed (AUTO-REVERSE-ROUND4-REPORT.md).
// This round only makes it visible: the cheats tick logs each RT press edge with the match clock (src/cheats_tick.h),
// and OnMoveStart below logs a base move (< 1000) on every start instead of first-seen only, so one phone match
// names the move that starts right after an RT edge and the caller that started it. No new hook, no new CONFIG
// entry, no new cvar; the forces stay as they are.
inline void OnGrappleGate(PPCContext& ctx, uint8_t* base) {
  const uint32_t lr = uint32_t(ctx.lr);
  const uint32_t partner = uint32_t(ctx.r3.u64);
  __imp__sub_8254E608(ctx, base);  // the original first
  uint32_t result = ctx.r3.u32;
  scene_director::Caller call(ctx, base);
  const uint32_t com = call(__imp__sub_825A0B50, {partner});
  bool forced = false;
  if (result == 0 && IsDispatcherGateSite(lr) && com == 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {
    ctx.r3.u32 = 1;
    result = 1;
    forced = true;
  }
  if (forced)
    REXLOG_INFO("[wwe2k14][director] auto reverse forced (gate): partner={} (human) reverses, caller {}", Hex(partner),
                Hex(lr));
  // Session 144 (beta.4, the new-site probe): the gate call from LR flat 0x8254EB58 (the new site's gate,
  // S143 §5) is logged on every hit — its result is the veto that decides whether the site installs 362/772.
  // The gate force (Session 120) does not apply here (different LR, partner role unproven), so this only
  // reads and logs. The test call itself is logged by OnInteractionTest (LR 0x8254EB44) and the pair, if
  // installed, by OnPairAssign (caller 0x8254EB90).
  if (IsNewSiteGate(lr)) {
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", GateCallText(lr, partner, com, result, forced));
    return;
  }
  if (forced || result != 0 || NoteGateSite(lr))
    REXLOG_INFO("[wwe2k14][reversal-probe] {}", GateCallText(lr, partner, com, result, forced));
}

}  // namespace wwe2k14::reversal_probe

// ORIGINAL-IN: the probe's hooks (each calls the original; the probe only reads and logs, except the three guarded
// forces — Session 119 in OnInteractionTest, Session 120 in OnGrappleGate and the narrow Session 164 strike force
// at the validity site — which flip a 0 to a 1 for a human reverser with the toggle on, the two Session 137
// blocks, which flip a 1 to a 0 for a CPU reverser, and the Session 147 pair skip in OnPairAssign, which does
// not call the original for a would-skip counter pair while the toggle is on).
REX_HOOK_RAW(sub_82655818) { wwe2k14::reversal_probe::OnInteractionTest(ctx, base); }
REX_HOOK_RAW(sub_825370C8) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_825370C8, "825370C8", false); }
REX_HOOK_RAW(sub_82537040) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_82537040, "82537040", true); }
REX_HOOK_RAW(sub_824EEAB8) { wwe2k14::reversal_probe::OnPairAssign(ctx, base); }
REX_HOOK_RAW(sub_8254E608) { wwe2k14::reversal_probe::OnGrappleGate(ctx, base); }
REX_HOOK_RAW(sub_82537280) { wwe2k14::reversal_probe::OnMoveStart(ctx, base, __imp__sub_82537280, "82537280", true); }
REX_HOOK_RAW(sub_8254ABD8) { wwe2k14::reversal_probe::OnCheckB(ctx, base); }
REX_HOOK_RAW(sub_825305A0) { wwe2k14::reversal_probe::OnTailCheck(ctx, base); }
REX_HOOK_RAW(sub_8256E478) { wwe2k14::reversal_probe::OnStrikePredicate(ctx, base); }
REX_HOOK_RAW(sub_82550920) { wwe2k14::reversal_probe::OnStrikePairValue(ctx, base); }
REX_HOOK_RAW(sub_824F5000) { wwe2k14::reversal_probe::OnStrikeSwitchCaller(ctx, base); }
REX_HOOK_RAW(sub_82680A20) {
  wwe2k14::reversal_probe::OnStrikeEvaluatorStruct(ctx, base, __imp__sub_82680A20,
                                                   wwe2k14::reversal_probe::StrikeEvaluator::k523B);
}
REX_HOOK_RAW(sub_824F1DA0) { wwe2k14::reversal_probe::OnStrikeEvaluator523A(ctx, base); }
REX_HOOK_RAW(sub_82686BE8) {
  wwe2k14::reversal_probe::OnStrikeEvaluatorStruct(ctx, base, __imp__sub_82686BE8,
                                                   wwe2k14::reversal_probe::StrikeEvaluator::kChain);
}
REX_HOOK_RAW(sub_8225B630) { wwe2k14::reversal_probe::OnHoldEntry(ctx, base); }
