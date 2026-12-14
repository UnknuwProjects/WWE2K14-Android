// wwe2k14 - the reversal probe's core (the Auto Reverse hunt): the constants, the filters and the log lines for the probe that
// names the game's reversal decision from a phone match. Pure: no SDK, no game. Host-tested by tools/reversal/reversal_probe_test.cpp.
// The hooks are src/reversal_probe.h; the one includer is src/situation_director.h.
//
// Addresses in this file are codegen VAs (flat mapping: VA = image base + file offset). The hunt read them off the disc
// image through its PE section table, which is 0x4E00 too high for .text, so each address here is the hunt's address minus
// 0x4E00 (work/v067-readdress-report.md). The site list under kReversalMove is the exception: those are the hunt's
// PE-table readings, kept as read.
// What the static hunt proved, from the disc XEX (default.xex, title 545408B2, disassembled locally — the XEX decrypts with the
// retail key, session key at security-info +0x150, AES-128-CBC decryption; see work/auto-reverse-report.md for the method):
//   REVERSAL MOVE  1250 (0x4E2): the move the game starts for a reversal. Started by sub_825370C8 (the move in r5) and by
//                   sub_82537040 (the move in r5, a variant byte in r6). Both are the game's general "start a move" entries, so the
//                   probe only logs when the move is 1250.
//   EXECUTOR        the follow-up executor (entry 0x825FBFD8, codegen VA; the hunt read its start as 0x82602DE0, 8 bytes into
//                   the entry block) starts move 1250 at two sites (the `li r5,1250` at 0x825FFC08 and 0x825FFD40) when the
//                   interaction test sub_82655818 returns nonzero (bl at 0x825FFBE0 and 0x825FFD18, so the return addresses the
//                   probe watches are 0x825FFBE4 and 0x825FFD1C). sub_82655818 has 46 direct callers; the probe only logs its two
//                   executor calls, so an ordinary match stays quiet.
//   STATE MATCH     sub_825D62C0 (codegen VA; 0x825DB0C0 as read off the PE-table image; one caller: sub_82655818) matches two
//                   structs: [B+0x4C4] must equal [A+0x28] and [A+0x24] must equal the act at [[A+0x20]+0x1C]. On a match it writes
//                   a 30-frame timer to [A+0x38] and a mode byte (1, 2 or 3) to [B+0xA1B], and returns 1 or 2; otherwise 0. The probe
//                   used to log a match, but that hook is gone: v0.6.7 removed it (and the address from the manifest) because its
//                   CONFIG thunk aborted the game on every match entrance — see work/v066-crash-report.md. The static finding
//                   still stands; the hunt now names the reversal from the interaction test and the move start alone.
//   NOT THE TARGET  sub_82554150 (named once in src/omg_wish_core.h:141) is a find-the-nearest-opponent helper: it scans the 9-slot
//                   character table (0x836F38D0) for an opponent in the same place (char+70) within range and writes a value 1..6 to
//                   [char+0x92F]; it reads no button and decides no reversal. sub_825FCEB8 (the OMG hook's test) sets the candidate's
//                   reversed flag [cand+0x28] = 1 at +0x3B4, but only in the ring-break follow-up's pass, not in a normal reversal.
// What the phone trace must answer: when a reversal fires, which of these sites runs, with which characters — that names the
// function the Auto Reverse cheat hooks. The exact procedure is work/auto-reverse-report.md.
//
// Round 4 (the widened probe): the hunt's executor model did not fire on the phone — runs 020 and 021 logged zero
// reversal lines although the user reversed once (work/reversal-probe-dead-report.md). The executor's test sites live in
// switch cases of sub_82602588, selected by [struct+228] == 3 or 4, and the test call inside each case is unconditional,
// so the silence proves those cases never ran: the reversal went through a different case, a different move, or a different
// dispatcher. The filters above stay (they name the reversal when it runs through the executor), and the probe also records
// first-seen notes — every test site that ever calls sub_82655818 and every move that ever starts — so one phone match shows
// what actually runs instead. The notes are first-seen only (a mutex-guarded set, the same shape as the text probe's
// g_text_seen), so the added log volume is bounded by the number of distinct sites and moves.
//
// Round 5 (the refined probe): the executor model is dead in live play — run 023 logged zero executor-site lines and
// zero move-1250 lines although the user reversed several times, so a reversal in live play does not use the executor
// sites and does not start move 1250 (work/auto-reverse-round2-report.md). The live path is the paired-move assignment:
// sub_824EEAB8 (codegen VA; 0x824F38B8 as read off the PE-table image) assigns a move to each of two wrestlers through
// sub_82670268 (flat 0x8266B468), bypassing the two single-char starters the probe hooks, so the moves it assigns were
// invisible to the probe. Two of the six live test sites assign a pair on a nonzero test — 0x825517B0 and 0x825541A8
// (the find-the-nearest-opponent helper) both assign moves 362/772 — and that pair is the leading reversal candidate,
// unproven until the phone trace shows it at a reversal. The probe therefore also logs every nonzero test return (any
// site, every hit) and every paired-move assignment, so one phone match pins both the triggering site and the pair.
//
// Round 5 also corrects a count: sub_82655818 has 46 direct `bl` callers, not 47 (raw-word scan of .text, verified
// against the emitted code; the hunt's 47 counted one caller twice).
//
// Session 118 (the pre-build Auto Reverse probe): the test return is 0/1 only — "2" is the return of the callee
// sub_825DB0C0, not of the test (31/31 NONZERO lines return 1; the header comment in src/reversal_probe.h said
// "0 / 1 / 2" and is fixed with this round). The handler site (lr 0x825517B0) now logs EVERY call including
// return 0, with the right trigger as the game sees it, sub_825A0B50(a)/(d) (0 = human), the candidate RT-carrier
// fields ([[a+0x24]], [d+0x28], [a+0x4C4], [d+0x4C4]) and the match clock; each NONZERO is correlated with the
// pair assign that follows it (362/772, a 79x pair for case 3, or other); each char's move table
// ([[char+0xC4C]+0x28] + count/base) is logged once per match; a per-match summary is logged at the next match.
// No CONFIG thunk is added: sub_825A0B50 is already emitted (wwe2k14_recomp.79.cpp:5752, init.cpp:14881) and is
// called through scene_director::Caller, the same save/restore pattern the director uses.
//
// Session 119 (Auto Reverse, the force): the probe's answer is that there is no trigger press to wait for, so the
// force flips a 0 to a 1 on the handler's call itself, toggle-gated and human-reverser only (src/reversal_probe.h).
// The probe stays read-only while the toggle is off (the default); with it on, the single guarded assignment
// (ctx.r3.u32 = 1) is the only write, and the forced calls are marked `forced=1` on the handler line, logged once
// each as `[wwe2k14][director] auto reverse forced`, and counted as `forced N` in the per-match summary.
//
// Session 122 (the strike probe): the user's RT reversals leave no trace in any hook — a strike reversal is a
// different mechanic from the grapple reversal, and its deciding site is still unnamed (AUTO-REVERSE-ROUND4-REPORT.md).
// This round only makes it visible: the cheats tick logs each RT press edge with the match clock (src/cheats_tick.h),
// and a base move (< 1000) is logged on every start instead of first-seen only (src/reversal_probe.h), so one phone
// match names the move that starts right after an RT edge and the caller that started it. No new hook, no new
// CONFIG entry, no new cvar; the forces stay as they are.
#pragma once

#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <utility>

namespace wwe2k14::reversal_probe {

// The reversal move (0x4E2), as read at every site that starts or tests it (PE-table VAs: 0x824382C0, 0x82535B78, 0x82535CB4, 0x8253A59C,
// 0x8269107C, 0x825593B4, 0x825593EC, 0x82602000, 0x82604A08, 0x82604B40, 0x826BEE2C).
inline constexpr uint32_t kReversalMove = 1250;
// The executor's two reversal sites (entry 0x825FBFD8): the return addresses after its two `bl sub_82655818`.
inline constexpr uint32_t kExecutorSite1 = 0x825FFBE4u;  // bl at 0x825FFBE0, move 1250 started at 0x825FFC08 (`li r5,1250`)
inline constexpr uint32_t kExecutorSite2 = 0x825FFD1Cu;  // bl at 0x825FFD18, move 1250 started at 0x825FFD40 (`li r5,1250`)

inline std::string Hex(uint32_t v) {
  char buf[11];
  std::snprintf(buf, sizeof buf, "0x%08X", v);
  return buf;
}
// The same, with a narrower width (p24 is one byte: "0x00".."0xFF").
inline std::string Hex(uint32_t v, int width) {
  char buf[11];
  std::snprintf(buf, sizeof buf, "0x%0*X", width, v);
  return buf;
}

// Only the executor's two reversal calls are logged: sub_82655818 has 47 direct callers, and the rest are other interactions.
inline bool IsExecutorReversalSite(uint32_t lr) { return lr == kExecutorSite1 || lr == kExecutorSite2; }
// Only move 1250 is logged: sub_825370C8 / sub_82537040 start every move, and 1250 is the reversal.
inline bool IsReversalMove(uint32_t move) { return move == kReversalMove; }

// The executor's test at a reversal site: a..e are the call's r3..r7, result is r3 after the original.
inline std::string ExecutorSiteText(uint32_t lr, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t result) {
  return "82655818 from executor " + Hex(lr) + ": a=" + Hex(a) + " b=" + Hex(b) + " c=" + Hex(c) + " d=" + Hex(d) + " e=" + Hex(e) +
         " -> " + std::to_string(result);
}
// A reversal move started: fn is "825370C8" or "82537040", ch is r3, target is r4, variant is r6 (82537040 only, else 0).
inline std::string MoveStartText(const char* fn, uint32_t ch, uint32_t target, uint32_t variant, uint32_t lr) {
  return std::string("move 1250 started by ") + fn + ": char " + Hex(ch) + " target " + Hex(target) + " variant " + Hex(variant) +
         " caller " + Hex(lr);
}
// Session 122 (the strike probe): a base move started — every hit, not first-seen — so one phone match shows
// which move starts right after the user presses RT. Same fields as the first-seen line, so the next round can
// read the deciding caller straight off it. Only moves < 1000 take this path (base moves: strikes 100-104,
// 740/741, 800-810, 822, 901); grapple pairs never start here (they are instantiated, not started).
inline std::string MoveStartEveryHitText(const char* fn, uint32_t move, uint32_t ch, uint32_t target, uint32_t variant,
                                         uint32_t lr) {
  return "move " + std::to_string(move) + " started by " + fn + ": char " + Hex(ch) + " target " + Hex(target) +
         " variant " + Hex(variant) + " caller " + Hex(lr);
}
// Session 124 (beta.7, the post-edge window): a move of any id that started within kEdgeWindowFrames after an
// RT edge — every hit, whatever its id. It is the every-hit line above plus the frame distance from the edge,
// so the next round reads the strike reversal's move, caller and starter straight off it. The distance is in
// frames, not milliseconds: the match clock counts frames, and the frame rate varies (30/60 fps lock), so
// milliseconds would be a guess. (The S123 spec's "(edge+{dt}ms)" example is not used, for that reason.)
inline std::string MoveStartEdgeWindowText(const char* fn, uint32_t move, uint32_t ch, uint32_t target, uint32_t variant,
                                           uint32_t lr, uint32_t age_frames) {
  return MoveStartEveryHitText(fn, move, ch, target, variant, lr) + " (edge+" + std::to_string(age_frames) + "f)";
}

// First-seen notes for the widened probe (round 4): true the first time a test site or a move start is seen, false after.
// The sets are function-local statics, so the notes survive for the whole match and cost one line per distinct site/move.
inline bool NoteTestSite(uint32_t lr) {
  static std::mutex mutex;
  static std::set<uint32_t> seen;
  const std::lock_guard<std::mutex> lock(mutex);
  return seen.insert(lr).second;
}
inline bool NoteMoveStart(const char* fn, uint32_t move) {
  static std::mutex mutex;
  static std::set<std::pair<std::string, uint32_t>> seen;
  const std::lock_guard<std::mutex> lock(mutex);
  return seen.emplace(std::string(fn), move).second;
}

// A test call from a site that is not one of the executor's two: the site, the call's r3..r7 and the result.
inline std::string TestSiteFirstSeenText(uint32_t lr, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t result) {
  return "82655818 first seen from " + Hex(lr) + ": a=" + Hex(a) + " b=" + Hex(b) + " c=" + Hex(c) + " d=" + Hex(d) + " e=" + Hex(e) +
         " -> " + std::to_string(result);
}
// A move start that is not move 1250: the move, the entry that started it, and the caller.
inline std::string MoveFirstSeenText(const char* fn, uint32_t move, uint32_t ch, uint32_t target, uint32_t variant, uint32_t lr) {
  return "move " + std::to_string(move) + " first seen by " + fn + ": char " + Hex(ch) + " target " + Hex(target) + " variant " +
         Hex(variant) + " caller " + Hex(lr);
}
// A test call that returned nonzero, from any site: the site, the call's r3..r7 and the result. Logged on every hit
// (round 5), not just the first — the first-seen note records only the first call's result, so a later nonzero return
// during an actual reversal was invisible in run 023.
inline std::string NonzeroTestText(uint32_t lr, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t result) {
  return "82655818 NONZERO from " + Hex(lr) + ": a=" + Hex(a) + " b=" + Hex(b) + " c=" + Hex(c) + " d=" + Hex(d) + " e=" + Hex(e) +
         " -> " + std::to_string(result);
}
// Session 130: the validity site's first-seen line — one per (b, c, result) combination, ever.
// b/c are the call's r4/r5 (the window kind); result is r3 after the original. The edge suffix
// is the RT proximity the session computed (in-window with its frame distance, else no edge),
// so one phone match shows whether a rejected reversal (result 0) was even near a press.
inline std::string ValidityFirstSeenText(uint32_t b, uint32_t c, uint32_t result, uint32_t a, uint32_t d, uint32_t e,
                                         bool in_window, uint32_t edge_age) {
  return "82655818 validity first seen b=" + std::to_string(b) + " c=" + std::to_string(c) + " -> " +
         std::to_string(result) + ": a=" + Hex(a) + " d=" + Hex(d) + " e=" + Hex(e) +
         (in_window ? " (edge+" + std::to_string(edge_age) + "f)" : " (no edge)");
}
// Session 130: a result-0 validity call sampled as an example — the first three per match that are
// not already a first-seen line. Same fields as the first-seen line plus the match clock, so the
// next round can place a rejected reversal against the RT edges and the pair assigns around it.
inline std::string ValidityZeroText(uint32_t b, uint32_t c, uint32_t a, uint32_t d, uint32_t e, uint32_t clock,
                                    bool in_window, uint32_t edge_age) {
  return "82655818 validity 0 example b=" + std::to_string(b) + " c=" + std::to_string(c) + ": a=" + Hex(a) +
         " d=" + Hex(d) + " e=" + Hex(e) + " clk=" + std::to_string(clock) +
         (in_window ? " (edge+" + std::to_string(edge_age) + "f)" : " (no edge)");
}
// A paired-move assignment: sub_824EEAB8 assigns a move to each of two wrestlers (the move in r5 to the first, the
// move in r6 to the second). Logged on every hit (round 5): the two wrestlers, the two moves, and the caller.
inline std::string PairAssignText(uint32_t a, uint32_t b, uint32_t move_x, uint32_t move_y, uint32_t lr) {
  return "pair assign 824EEAB8: a=" + Hex(a) + " b=" + Hex(b) + " moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
         " caller " + Hex(lr);
}

// Session 118 (the pre-build Auto Reverse probe): the per-handler-call trace. The hook (src/reversal_probe.h) feeds
// each test call from the handler (lr 0x825517B0, including return 0) plus each pair assignment into a ProbeSession;
// the session keeps the correlation (which pair followed a nonzero test), the case-3 count, the per-char move tables
// and the per-match summary. Pure: no SDK, no game — host-tested by tools/reversal/reversal_probe_test.cpp.
// The handler line replaces the old NONZERO line for this site (it carries the same a/d/b/result, plus RT, human/CPU
// and the candidate fields); the pair line is unchanged, so the old grep recipes for pair assigns still work.
inline constexpr uint32_t kHandlerSite = 0x825517B0u;   // the handler's `bl sub_82655818` return address (flat)
inline constexpr uint32_t kHandlerPairSite = 0x82551894u;  // the handler's `bl sub_824EEAB8` return address (flat; case 0/4/5)
inline constexpr uint32_t kMatchClock = 0x836F3928u;    // the match clock, frames since the bell; resets to 0 at each bell
// Session 124 (beta.7, the post-edge window): a move that starts within this many frames after an RT edge is
// logged every hit whatever its id. 120 frames is 2 seconds at 60 fps (4 at the 30 fps lock — the window is
// counted in frames, so its wall length follows the lock; run 042's edges covered ~33% of the match this way).
inline constexpr uint32_t kEdgeWindowFrames = 120;
inline bool IsHandlerSite(uint32_t lr) { return lr == kHandlerSite; }
// Session 120 (the dispatcher gate): the grapple reversal gate sub_8254E608 (flat) is asked by the dispatcher
// before it assigns 362/772; the dispatcher's `bl` return address is kDispatcherGateSite (flat).
inline constexpr uint32_t kDispatcherGateSite = 0x826BE770u;  // PAIR-DISP-378's `bl sub_8254E608` return address (flat)
inline bool IsDispatcherGateSite(uint32_t lr) { return lr == kDispatcherGateSite; }
// Session 130 (beta.8, the validity-site liveness probe): the validity site is the `bl sub_82655818`
// return address flat 0x8267D350 (PE 0x82682150) — the test call inside the validity-caller
// sub_82681F50 (flat 0x8267D150), reached through function B sub_826833F0 (flat 0x8267E5F0, sole
// caller PE 0x82691E28). S128/S129 proved a NONZERO from this site precedes every user reversal
// the phone logged (6/6: five 595/772 grapple, one 457/772 strike with move 822), but the S130
// disassembly proves the flip does not drive the counter pair — the decider's counter/lock choice
// reads a's move, [a+0x164] and [a+0x3A4], none of which the validity evaluation writes, and the
// validity result's only downstream effects are a write-only counter ([a+0x820]++) and an effect
// call — so the 6/6 is a common cause (the game's reversal-window state drives both the test and
// the decider), not the test driving the decider. There is therefore NO force here: the site is
// only counted and sampled, so the next round can tell a live site returning 0 (the game refusing
// a reversal the user asked for) from a site that never runs. The full proof is
// AUTO-REVERSE-ROUND12-REPORT.md (scratch).
inline constexpr uint32_t kValiditySite = 0x8267D350u;  // the validity caller's `bl sub_82655818` return address (flat)
inline bool IsValiditySite(uint32_t lr) { return lr == kValiditySite; }
// Session 137 (beta.2, the CPU block): the second reversal site that gates on the test result and installs a
// counter pair — the single-char counter site, return address flat 0x825D5F30 (PE 0x825DAD30, the test call
// inside the fragment PE 0x825DACB0..0x825DAD38). On a nonzero test it starts a move on the other char through
// the third starter (PE 0x8253C080) and sets move 772 on that char and move 595 on the test's a through the
// single-char setter (PE 0x824F37B0) — the same counter pair the decider installs, invisible to the
// pair-assign hook. Session 054 proved it on the phone: a NONZERO for a=Taker (CPU) at 05:56:23.402 was
// followed 1 ms later by a move-809 start whose caller (flat 0x825D5F54) is the return address of the
// starter `bl` on the site's nonzero path (PE 0x825DAD50). The branch right after the test call is
// `cmpwi r3,0; beq 0x825DAD90`, so a 1 flipped to 0 takes the site's zero path (cleanup, return 0) and no
// counter is installed — the mirror of the handler force, and the test's a is the reverser here, so the
// block guards on com_a exactly like the handler. The validity site is NOT blocked: its caller does not
// gate the decider on r3 (S130, re-proven S137), so a flip there changes nothing. The full proof is
// AUTO-REVERSE-ROUND18-REPORT.md (scratch).
inline constexpr uint32_t kCounterSite = 0x825D5F30u;  // the counter site's `bl sub_82655818` return address (flat)
inline bool IsCounterSite(uint32_t lr) { return lr == kCounterSite; }
// Session 144 (beta.4, the S137 verification + probe round): S144 Step 1 proves the validity flip
// cannot drive the counter pair — the decider (PE 0x826910E8-0x82691318) never reads the test result
// or [struct+0x120], and the pair is assigned before the validity phase runs (one-way: decider ->
// validity, no path back) — so the S137 "flip impossible" verdict stands, but its mechanism was wrong
// (the S137 §3 listing was shifted +0x98 and the `mr r30, r3` it quoted does not exist in the image;
// the full correction is AUTO-REVERSE-ROUND21-REPORT.md, scratch). What the phone still has to
// answer is WHY the decider holds instead of countering, which pair families leak, and whether the
// new site ever fires. Three log-only probes, no behavior change:
//   (A) the decider-input probe (a hook on the decider entry): the inputs the table selection reads —
//       the two wrestlers' current moves, the stack arg, r30/r28/r29 at entry, and [struct+0x120] —
//       every hit, so one phone match shows which input combination holds. Session 145 proved this
//       hook dead (the decider entry has no caller; execution arrives by fall-through and never
//       passes the entry) and Session 147 replaced it with the check-B probe below.
//   (B) the pair-block probe (log-only, in OnPairAssign): every counter pair is classified by family
//       (S143) and logged would-skip / would-keep / unclassified — the original is still called, so the
//       game plays exactly as before. Session 147 turns the same classification into a real skip.
//   (C) the new-site probe (LR flat 0x8254EB44, test -> gate -> 362/772): every test call and every gate
//       call from its gate LR is logged, so one phone match shows whether the site ever fires.
// Session 147 (beta.5, the pair block for real + the check-B probe): session 064 (beta.4) came back
// clean — 31 counter pairs classified 1:1 with their pair assigns, would-skip 8/8 CPU, would-keep
// 362/772 x11 = the 11 forced user reversals, no classification gap — so the classification now skips
// the pair assignment itself while AUTO REVERSE is on (src/reversal_probe.h). The beta.4 data also
// classifies 208/523/524 as family A; 172 stays unclassified (one sample, leans family B). The dead
// decider-entry hook is gone and the decider-input probe moves to check B, a function the decider
// actually calls (below). The full proof is AUTO-REVERSE-ROUND22-REPORT.md (scratch).
// (C) The new site (S143 §5): the test call inside the function PE 0x825535B0-0x82553EC0
// (flat sub_8254E7B0), `bl` PE 0x82553940, LR flat 0x8254EB44; a = [r31+0x344] (the partner),
// b = 1, c = 1, d = 0, e = 1. On nonzero it asks the gate (PE 0x82553408, LR flat 0x8254EB58)
// and installs 362/772 only when the gate answers nonzero (pair-assign LR flat 0x8254EB90).
// Never fired on any phone log yet (all three LRs 0 in sessions 054/056/058).
inline constexpr uint32_t kNewSite = 0x8254EB44u;      // the new site's `bl sub_82655818` return address (flat)
inline constexpr uint32_t kNewSiteGate = 0x8254EB58u;  // the new site's `bl sub_8254E608` return address (flat)
inline constexpr uint32_t kNewSitePair = 0x8254EB90u;  // the new site's `bl sub_824EEAB8` return address (flat)
inline bool IsNewSite(uint32_t lr) { return lr == kNewSite; }
inline bool IsNewSiteGate(uint32_t lr) { return lr == kNewSiteGate; }
inline bool IsNewSitePair(uint32_t lr) { return lr == kNewSitePair; }
// A test call from the new site, every hit (0 included): the site is rare, so a result-0 call is
// evidence the site runs and the game refuses there, not evidence it never runs.
inline std::string NewSiteText(uint32_t lr, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t result) {
  return "82655818 new site from " + Hex(lr) + ": a=" + Hex(a) + " b=" + Hex(b) + " c=" + Hex(c) + " d=" + Hex(d) + " e=" + Hex(e) +
         " -> " + std::to_string(result);
}
// (A) The decider-input probe, second version (Session 147, beta.5): the beta.4 hook sat on the
// decider entry itself, and session 064 proved it never fires — the entry (PE 0x826910E8, a .pdata
// start) has 0 `bl` and 0 `b` callers in the whole .text; execution arrives by fall-through inside
// the evaluator body and never passes the entry symbol (S145 census). The probe therefore hooks
// check B instead: flat sub_8254ABD8 (PE 0x8254F9D8), a real function entry with its own prologue
// inside the .pdata fragment that starts at PE 0x8254F788, with 5 direct `bl` callers — two of them
// the decider's (bl PE 0x82691250 / 0x82691280, return addresses flat 0x8268C454 / 0x8268C484;
// verified from the disc image, shift .text -0x4E00). At the decider's calls r31 is the struct,
// r30 the table base, r3 = d = [struct+0x100] and r4 = a = [struct+0x110] (the two loads right
// before each `bl`), and the stack arg [r1+144] is still readable because the decider never adjusts
// r1. The hook filters on the two decider return addresses, logs the inputs before the original
// runs, and always calls the original — log-only, like the gate and starter hooks whose shape this
// follows. What is lost against the beta.4 design: r28/r29 at decider entry (r28 is already
// overwritten before check B) and decider entries that bail before check B; neither decides
// counter vs hold.
//
// Session 150 (the beta.6 silence): session 066 logged no check-B line at all, and the dissection
// found why that proved nothing. The two decider call sites are alternatives — exactly one runs
// per table selection — and the table selection itself is conditional: two bypass branches
// (PE 0x82691188, PE 0x82691198) jump past check A, check B and the table straight to the tail-check
// join, and that path still installs 595/772. Session 066 had exactly one decider pair event, so it
// may simply have taken a bypass. Worse, the announce sat inside the LR filter, so a dead hook and
// a live hook whose callers were all filtered looked identical. The announce and a first-seen line
// per caller now sit BEFORE the filter (the liveness rule every probe here follows), and the
// tail-check probe below covers the point every decider path passes.
inline constexpr uint32_t kCheckBEntry = 0x8254ABD8u;        // check B (flat; PE 0x8254F9D8)
inline constexpr uint32_t kCheckBDeciderSite1 = 0x8268C454u;  // the decider's first `bl` check B return address (flat)
inline constexpr uint32_t kCheckBDeciderSite2 = 0x8268C484u;  // the decider's second `bl` check B return address (flat)
inline bool IsCheckBDeciderSite(uint32_t lr) { return lr == kCheckBDeciderSite1 || lr == kCheckBDeciderSite2; }
inline std::string CheckBInputText(uint32_t lr, uint32_t struct_ptr, uint32_t d, uint32_t a, uint32_t d_move,
                                   uint32_t a_move, uint32_t stack_arg, uint32_t r30) {
  return "decider check-b from " + Hex(lr) + ": struct=" + Hex(struct_ptr) + " d=" + Hex(d) + " a=" + Hex(a) +
         " d_move=" + std::to_string(d_move) + " a_move=" + std::to_string(a_move) +
         " stack=" + Hex(stack_arg) + " r30=" + Hex(r30);
}
inline std::string CheckBAnnounceText() {
  return "decider check-b probe on (S150): every check-B caller is first-seen logged before the decider filter; the decider's two calls log their inputs";
}
inline std::string CheckBFirstSeenText(uint32_t lr) {
  return "decider check-b first seen from " + Hex(lr);
}
// Shares NoteTestSite's set, like the gate: a check-B caller return address can never coincide with
// a test or gate caller, so the shared set keeps the per-caller first-seen meaning for all three.
inline bool NoteCheckBSite(uint32_t lr) { return NoteTestSite(lr); }
// (A2) The tail-check probe (Session 150): the decider's last check before the gap and the pair
// assignment, flat sub_825305A0 (PE 0x825353A0), a real entry inside the .pdata fragment that
// starts at PE 0x82535078, with 5 direct `bl` callers — one of them the decider's (bl PE 0x82691300,
// return address flat 0x8268C504). Every decider path that reaches the gap passes it: the table
// selection and both bypass branches join before it, so unlike check B it cannot be skipped by a
// bypass. At the decider's call r31 is the struct, r30 the table base, r28/r29 the final selection
// (from the table, or carried in through a bypass), r3 = d, r4 = a, and the stack arg [r1+144] is
// still readable. The result decides what happens next (1 = on to the gap and the pair, anything
// else = return), and the pair line after it is the outcome — together they are the hold-vs-counter
// data the check-B probe was meant to collect. Announce and first-seen sit before the LR filter,
// log-only, the original always runs.
inline constexpr uint32_t kTailCheckEntry = 0x825305A0u;        // the tail-check (flat; PE 0x825353A0)
inline constexpr uint32_t kTailCheckDeciderSite = 0x8268C504u;  // the decider's `bl` tail-check return address (flat)
inline bool IsTailCheckDeciderSite(uint32_t lr) { return lr == kTailCheckDeciderSite; }
inline std::string TailCheckText(uint32_t lr, uint32_t struct_ptr, uint32_t d, uint32_t a, uint32_t d_move,
                                 uint32_t a_move, uint32_t r28, uint32_t r29, uint32_t stack_arg, uint32_t r30,
                                 uint32_t result) {
  return "decider tail-check from " + Hex(lr) + ": struct=" + Hex(struct_ptr) + " d=" + Hex(d) + " a=" + Hex(a) +
         " d_move=" + std::to_string(d_move) + " a_move=" + std::to_string(a_move) + " r28=" + std::to_string(r28) +
         " r29=" + std::to_string(r29) + " stack=" + Hex(stack_arg) + " r30=" + Hex(r30) + " -> " +
         std::to_string(result);
}
inline std::string TailCheckAnnounceText() {
  return "decider tail-check probe on (S150): every decider pass logs its final r28/r29 and the tail-check result; callers are first-seen logged before the filter";
}
inline std::string TailCheckFirstSeenText(uint32_t lr) {
  return "decider tail-check first seen from " + Hex(lr);
}
// Shares NoteTestSite's set, like check B above: caller return addresses never coincide.
inline bool NoteTailCheckSite(uint32_t lr) { return NoteTestSite(lr); }
// Session 154 (the strike hunt): session 068 proved the manual strike counters never pass the
// decider — 523/772 installs through four sites that share one eligibility predicate, flat
// sub_8256E478 (PE 0x82573278; r3 = attacker, r4 = reverser, r5 = mode), and 444/457 through a
// move switch whose caller is flat sub_824F5000 (PE 0x824F9E00; r3 = reverser, r4 = attacker,
// r5 = candidate move). The 523 sites also require the paired value function flat sub_82550920
// (PE 0x82555720; r3 = char, r4 = mode) to return anything but -1. What no log has shown yet is
// whether a failed strike window reaches any of these gates at all, and if it does, which one
// refuses — so all three are log-only probes here, announce and first-seen before any filter,
// original always called. No return is flipped: forcing the predicate before that evidence
// exists could install a counter from a state the game had ruled ineligible.
inline constexpr uint32_t kStrikePredicateEntry = 0x8256E478u;  // eligibility predicate (flat; PE 0x82573278)
inline constexpr uint32_t kStrike523Site1 = 0x824F24F0u;
inline constexpr uint32_t kStrike523Site2 = 0x82680BACu;
inline constexpr uint32_t kStrike523Site3 = 0x826BE07Cu;
inline constexpr uint32_t kStrike523Site4 = 0x826BE26Cu;
inline bool IsStrike523Site(uint32_t lr) {
  return lr == kStrike523Site1 || lr == kStrike523Site2 || lr == kStrike523Site3 || lr == kStrike523Site4;
}
inline std::string StrikePredicateText(uint32_t lr, uint32_t attacker, uint32_t com_attacker, uint32_t attacker_move,
                                       uint32_t reverser, uint32_t com_reverser, uint32_t reverser_move,
                                       uint32_t mode, uint32_t clock, uint32_t result) {
  return "strike predicate from " + Hex(lr) + ": attacker=" + Hex(attacker) +
         " com_attacker=" + std::to_string(com_attacker) + " attacker_move=" + std::to_string(attacker_move) +
         " reverser=" + Hex(reverser) + " com_reverser=" + std::to_string(com_reverser) +
         " reverser_move=" + std::to_string(reverser_move) + " mode=" + std::to_string(mode) +
         " clk=" + std::to_string(clock) + " -> " + std::to_string(result);
}
inline std::string StrikePredicateAnnounceText() {
  return "strike predicate probe on (S154): callers are first-seen logged before the filter; human-involved and 523-site calls log attacker/reverser, mode and the original result";
}
inline std::string StrikePredicateFirstSeenText(uint32_t lr) {
  return "strike predicate first seen from " + Hex(lr);
}
inline bool NoteStrikePredicateSite(uint32_t lr) { return NoteTestSite(lr); }
inline constexpr uint32_t kStrikePairValueEntry = 0x82550920u;  // paired value function (flat; PE 0x82555720)
inline std::string StrikePairValueText(uint32_t lr, uint32_t ch, uint32_t com, uint32_t move, uint32_t mode,
                                       uint32_t clock, int32_t result) {
  return "strike pair-value from " + Hex(lr) + ": char=" + Hex(ch) + " com=" + std::to_string(com) +
         " char_move=" + std::to_string(move) + " mode=" + std::to_string(mode) + " clk=" + std::to_string(clock) +
         " -> " + std::to_string(result);
}
inline std::string StrikePairValueAnnounceText() {
  return "strike pair-value probe on (S154): callers are first-seen logged before the filter; human calls log the value the 523 sites gate on (-1 refuses)";
}
inline std::string StrikePairValueFirstSeenText(uint32_t lr) {
  return "strike pair-value first seen from " + Hex(lr);
}
inline bool NoteStrikePairValueSite(uint32_t lr) { return NoteTestSite(lr); }
inline constexpr uint32_t kStrikeSwitchCallerEntry = 0x824F5000u;  // 444/457 switch caller (flat; PE 0x824F9E00)
inline std::string StrikeSwitchCallerText(uint32_t lr, uint32_t reverser, uint32_t com_reverser,
                                          uint32_t reverser_move, uint32_t attacker, uint32_t com_attacker,
                                          uint32_t attacker_move, uint32_t candidate, uint32_t clock,
                                          uint32_t result) {
  return "strike switch-caller from " + Hex(lr) + ": reverser=" + Hex(reverser) +
         " com_reverser=" + std::to_string(com_reverser) + " reverser_move=" + std::to_string(reverser_move) +
         " attacker=" + Hex(attacker) + " com_attacker=" + std::to_string(com_attacker) +
         " attacker_move=" + std::to_string(attacker_move) + " candidate=" + std::to_string(candidate) +
         " clk=" + std::to_string(clock) + " -> " + std::to_string(result);
}
inline std::string StrikeSwitchCallerAnnounceText() {
  return "strike switch-caller probe on (S154): callers are first-seen logged before the filter; human-involved calls log reverser/attacker, the candidate move and the original result";
}
inline std::string StrikeSwitchCallerFirstSeenText(uint32_t lr) {
  return "strike switch-caller first seen from " + Hex(lr);
}
inline bool NoteStrikeSwitchCallerSite(uint32_t lr) { return NoteTestSite(lr); }
// Session 157 (the upstream strike hunt): session 070 closed the beta.8 question from the other
// side — the eligibility predicate said the human reverser was eligible 131 times in five bursts
// during CPU strike moves, with no RT edge, no validity NONZERO and no pair in any of them, and
// the binary hunt shows why the gates are the wrong place to look: the four 523 sites, the
// 444/451/457 switch and the 207 fragment all sit inside event-driven hit-resolution evaluators
// that take a struct ([struct+256] attacker, [struct+272] defender/reverser, [struct+292] move)
// and return 1 = handled / 0 = keep walking the chain, and none of those functions calls the
// interaction test at all. The window decision is therefore which sub-evaluator claims the hit
// first, made before or outside the gates beta.8 probed. Three evaluator entries are probed here,
// log-only, announce and first-seen before any filter, original always called, result captured in
// a local and never written back (the beta.8 predicate pattern):
//   523B entry flat sub_82680A20 (PE 0x82685820, INTERIOR, own prologue, 1 direct bl caller in the
//     decider phase, return address flat 0x8268B120; r3 = struct, proven by the caller's
//     `mr r3, r31` and the body's [r3+272] reads).
//   523A function flat sub_824F1DA0 (PE 0x824F6BA0, INTERIOR, own prologue, 1 direct bl caller,
//     return address flat 0x82684590). This one does NOT take the struct: r3 is a char, r4 an
//     index into the 9-slot character table at 0x836F38D0 (the body loads table[r4] as the other
//     char; the caller passes [defender+1220] there), and r5 is the caller's [struct+288] flag.
//     The probe reads the same table slot, guarded to the table's 9 entries, so both chars and
//     their human/CPU readings are on the line without inventing a struct the call never carried.
//   Sub-evaluator chain head flat sub_82686BE8 (PE 0x8268B9E8, INTERIOR, own prologue, 3 direct
//     bl callers; r3 = struct, proven by the body's [r3+292]/[r3+272]/[r3+256] reads). Its body
//     is the "try each sub-evaluator, nonzero = handled" chain, so its result on a failed human
//     strike hit names whether some other claim took the hit before the counter could.
// The 523C/523D function (PE 0x826C2550, flat 0x826BD750) is deliberately NOT hooked: it is
// GAP-after in .pdata, so its emitted symbol is unproven until codegen/link, and listing it risks
// the split-function failure the manifest warns about. It joins only if a later round proves the
// emit whole. No evaluator return is ever forced: a forced 1 would report "handled" with no pair
// installed and leave the interaction state stuck.
inline constexpr uint32_t kStrikeEvaluator523BEntry = 0x82680A20u;   // 523B evaluator (flat; PE 0x82685820)
inline constexpr uint32_t kStrikeEvaluator523AEntry = 0x824F1DA0u;   // 523A/207 function (flat; PE 0x824F6BA0)
inline constexpr uint32_t kStrikeEvaluatorChainEntry = 0x82686BE8u;  // sub-evaluator chain (flat; PE 0x8268B9E8)
inline constexpr uint32_t kCharTable = 0x836F38D0u;                 // 9-slot character table (the 523A index base)
inline constexpr uint32_t kCharTableSlots = 9;
// One burst, for the validity dedup and the predicate-burst window below: calls of the same shape
// within this many frames of the last logged one are one burst (the beta.8 predicate bursts ran
// 0.2-1.4 s; 120 frames is 2 s at 60 fps, 4 s at the 30 fps lock — frames, like the edge window).
inline constexpr uint32_t kStrikeBurstFrames = 120;
enum class StrikeEvaluator { k523B = 0, k523A = 1, kChain = 2 };
inline const char* StrikeEvaluatorLabel(StrikeEvaluator kind) {
  switch (kind) {
    case StrikeEvaluator::k523B: return "523b";
    case StrikeEvaluator::k523A: return "523a";
    case StrikeEvaluator::kChain: return "chain";
  }
  return "?";
}
inline std::string StrikeEvaluatorText(const char* label, uint32_t lr, uint32_t struct_ptr, uint32_t attacker,
                                       uint32_t com_attacker, uint32_t attacker_move, uint32_t defender,
                                       uint32_t com_defender, uint32_t defender_move, uint32_t move, uint32_t clock,
                                       uint32_t result) {
  return std::string("strike evaluator ") + label + " from " + Hex(lr) + ": struct=" + Hex(struct_ptr) +
         " attacker=" + Hex(attacker) + " com_attacker=" + std::to_string(com_attacker) +
         " attacker_move=" + std::to_string(attacker_move) + " defender=" + Hex(defender) +
         " com_defender=" + std::to_string(com_defender) + " defender_move=" + std::to_string(defender_move) +
         " move=" + std::to_string(move) + " clk=" + std::to_string(clock) + " -> " + std::to_string(result);
}
inline std::string StrikeEvaluator523AText(uint32_t lr, uint32_t ch, uint32_t com_ch, uint32_t ch_move, uint32_t index,
                                           uint32_t index_char, uint32_t com_index, uint32_t index_move, uint32_t flag,
                                           uint32_t clock, uint32_t result) {
  return "strike evaluator 523a from " + Hex(lr) + ": char=" + Hex(ch) + " com_char=" + std::to_string(com_ch) +
         " char_move=" + std::to_string(ch_move) + " index=" + std::to_string(index) +
         " index_char=" + Hex(index_char) + " com_index=" + std::to_string(com_index) +
         " index_move=" + std::to_string(index_move) + " flag=" + std::to_string(flag) +
         " clk=" + std::to_string(clock) + " -> " + std::to_string(result);
}
inline std::string StrikeEvaluatorAnnounceText(StrikeEvaluator kind) {
  return std::string("strike evaluator ") + StrikeEvaluatorLabel(kind) +
         " probe on (S157): callers are first-seen logged before the filter; human-involved calls log both chars, the move and the original result";
}
inline std::string StrikeEvaluatorFirstSeenText(StrikeEvaluator kind, uint32_t lr) {
  return std::string("strike evaluator ") + StrikeEvaluatorLabel(kind) + " first seen from " + Hex(lr);
}
inline bool NoteStrikeEvaluatorSite(uint32_t lr) { return NoteTestSite(lr); }
// Session 157: one validity call in full — the fields the first-seen/example lines never carried
// (both chars with human/CPU and current moves, the clock, and whether the call landed inside a
// predicate-eligibility burst). Session 070 left two shapes indistinguishable: validity called
// during an eligible burst and returning 0, or validity never called there at all. This line,
// deduped per burst in the session, is the sample that separates them; a result-0 line with
// a = human just before a class-II counter pair (444/451/207/524) is the other deciding sample.
inline std::string ValidityDetailText(uint32_t lr, uint32_t a, uint32_t com_a, uint32_t a_move, uint32_t d,
                                      uint32_t com_d, uint32_t d_move, uint32_t b, uint32_t c, uint32_t e,
                                      uint32_t clock, uint32_t result, bool in_window, uint32_t edge_age,
                                      bool predicate_burst) {
  return "82655818 validity detail from " + Hex(lr) + ": a=" + Hex(a) + " com_a=" + std::to_string(com_a) +
         " a_move=" + std::to_string(a_move) + " d=" + Hex(d) + " com_d=" + std::to_string(com_d) +
         " d_move=" + std::to_string(d_move) + " b=" + std::to_string(b) + " c=" + std::to_string(c) +
         " e=" + Hex(e) + " clk=" + std::to_string(clock) + " -> " + std::to_string(result) +
         (in_window ? " (edge+" + std::to_string(edge_age) + "f)" : " (no edge)") +
         " predicate_burst=" + (predicate_burst ? "1" : "0");
}
// Session 164 (the narrow strike force): this reopens the validity site S144 closed, and the
// difference has to stay explicit. S144 proved a validity flip cannot drive the decider's
// counter/hold choice — the decider never reads the test result or [struct+0x120], and the pair
// is assigned before the validity phase runs in the same invocation. That proof is not touched
// here, and this force does not claim to move the decider. What S163 added is a different,
// narrower observation from the beta.1 phone log: at b=0 c=0 the validity result and the strike
// routing line up without exception (nonzero b0c0 count equals the 523B count, the chain only
// ever follows a validity 0, 523B only ever follows a validity 1), and a fresh RT edge is what
// separates a human validity 1 from a 0. So the one shape flipped here is that strike-routing
// shape only — caller flat 0x8267D350, b=0, c=0, result 0, a human, d CPU — as an efficacy
// test: if the routing was common cause rather than cause (the S144 reading), the force lines
// will show attempts that still take the hit, and the kill switch below turns it off without a
// rebuild. Every other validity shape (b/c nonzero, a CPU, d human) keeps the original result
// exactly, and the grapple paths are untouched. Roles 4/5/6/10 are the referee types
// (char+3720; the director's SlotChar refuses the same set), so neither side may be one. While
// the CPU PASSIVE cheat is on, a CPU slot's COM word is written to 0 and reads as human, so a
// com_a of 0 cannot be trusted and the force stays off entirely; the grapple force is not
// affected by that guard.
inline constexpr uint32_t kCharRoleOff = 3720;  // char+3720 = role (4/5/6/10 are the referee types)
inline bool IsRefereeRole(uint32_t role) { return role == 4 || role == 5 || role == 6 || role == 10; }
struct StrikeValidityForceInputs {
  uint32_t lr = 0;
  uint32_t b = 0;
  uint32_t c = 0;
  uint32_t result = 0;
  uint32_t com_a = 0;   // 0 = human; 0xFFFFFFFF = unreadable, never human
  uint32_t com_d = 0;   // nonzero = CPU; 0xFFFFFFFF = unreadable, never CPU either
  uint32_t role_a = 0;
  uint32_t role_d = 0;
  bool auto_reverse = false;
  bool kill_switch = false;   // wwe2k14_strike_validity_force, default on
  bool cpu_passive = false;   // the CPU PASSIVE cheat (its slots read as human)
};
inline bool StrikeValidityForce(const StrikeValidityForceInputs& in) {
  return IsValiditySite(in.lr) && in.b == 0 && in.c == 0 && in.result == 0 && in.com_a == 0 &&
         in.com_d != 0 && in.com_d != 0xFFFFFFFFu && !IsRefereeRole(in.role_a) && !IsRefereeRole(in.role_d) &&
         in.auto_reverse && in.kill_switch && !in.cpu_passive;
}
inline std::string StrikeValidityForcedText(uint32_t a, uint32_t a_move, uint32_t d, uint32_t d_move,
                                            uint32_t clock) {
  return "auto reverse strike forced: a=" + Hex(a) + " (human) reverses d=" + Hex(d) +
         " a_move=" + std::to_string(a_move) + " d_move=" + std::to_string(d_move) + " clock " +
         std::to_string(clock);
}
// Session 166 (the 42040 hold probe): session 081 forced seven strike windows and six became
// counters; the seventh (attacker move 42040, outside the 38000-38999 / 40000-40499 strike
// ranges the game's own predicate uses) installed only the 772/772 hold pair from caller flat
// 0x8225B80C, with no 523B evaluator or decider line after it. The offline trace puts that pair
// at the head of the dispatcher the validity result enables (flat sub_8268A3A8, PE 0x8268F1A8):
// a distance check (the tail-check function, return address flat 0x8268A410), an equal
// state-byte check, then the hold entry below (flat sub_8225B630, PE 0x82260430; r3/r4 the two
// chars, r5 the attacker move, r6 its variant byte, r7 a flag) — and a nonzero hold return
// ends the dispatcher before the 523B gate and the decider further down the same body. What
// the log cannot yet separate is why the six counters got past the head: the distance check
// refusing, the state bytes differing, or the hold entry itself returning 0. This probe is
// log-only and names exactly that: every hold-entry call and the dispatcher's distance check
// log both chars, human/CPU, the move and the original result, so one normal match lines each
// forced window up with the gate that decided it. No return is flipped anywhere here; forcing
// the hold entry to 0 would drop into alternative branches whose outcomes (starter moves, a
// 540 setter, the counter) are not proven for this move class.
inline constexpr uint32_t kHoldEntry = 0x8225B630u;           // the 772/772 hold entry (flat; PE 0x82260430)
inline constexpr uint32_t kHoldDispatcherSite = 0x8268A44Cu;  // the dispatcher's `bl` hold return address (flat)
inline constexpr uint32_t kDispatcherTailCheckSite = 0x8268A410u;  // the dispatcher's distance-check return (flat)
inline bool IsHoldDispatcherSite(uint32_t lr) { return lr == kHoldDispatcherSite; }
inline bool IsDispatcherTailCheckSite(uint32_t lr) { return lr == kDispatcherTailCheckSite; }
inline std::string HoldEntryText(uint32_t lr, uint32_t a, uint32_t com_a, uint32_t a_move, uint32_t b,
                                 uint32_t com_b, uint32_t b_move, uint32_t move, uint32_t variant, uint32_t flag,
                                 uint32_t clock, uint32_t result) {
  return "strike hold entry from " + Hex(lr) + ": a=" + Hex(a) + " com_a=" + std::to_string(com_a) +
         " a_move=" + std::to_string(a_move) + " b=" + Hex(b) + " com_b=" + std::to_string(com_b) +
         " b_move=" + std::to_string(b_move) + " move=" + std::to_string(move) +
         " variant=" + std::to_string(variant) + " flag=" + std::to_string(flag) +
         " clk=" + std::to_string(clock) + " -> " + std::to_string(result);
}
inline std::string HoldEntryAnnounceText() {
  return "strike hold probe on (S166): callers are first-seen logged before the filter; human-involved calls log both chars, the move and the original result, log-only";
}
inline std::string HoldEntryFirstSeenText(uint32_t lr) { return "strike hold entry first seen from " + Hex(lr); }
inline bool NoteHoldEntrySite(uint32_t lr) { return NoteTestSite(lr); }
inline std::string DispatcherTailCheckText(uint32_t lr, uint32_t a, uint32_t com_a, uint32_t a_move, uint32_t b,
                                           uint32_t com_b, uint32_t b_move, uint32_t clock, uint32_t result) {
  return "strike dispatcher distance from " + Hex(lr) + ": a=" + Hex(a) + " com_a=" + std::to_string(com_a) +
         " a_move=" + std::to_string(a_move) + " b=" + Hex(b) + " com_b=" + std::to_string(com_b) +
         " b_move=" + std::to_string(b_move) + " clk=" + std::to_string(clock) + " -> " +
         std::to_string(result);
}
// First-seen notes for the gate (round 3): true the first time a gate caller is seen, false after.
// Shares NoteTestSite's set: a gate caller (a return address of `bl sub_8254E608`) can never coincide with
// a test caller (a return address of `bl sub_82655818`), so the shared set keeps the per-caller first-seen
// meaning for both — and keeps the selftest's one-match plant working (a second copy of the same return
// statement would make the plant match twice).
inline bool NoteGateSite(uint32_t lr) { return NoteTestSite(lr); }
// A gate call: the caller, the partner char, its human/CPU reading, the result the game acts on, and whether
// the hook flipped a 0 to a 1 (Session 120, toggle on, dispatcher site, partner human).
inline std::string GateCallText(uint32_t lr, uint32_t partner, uint32_t com, uint32_t result, bool forced) {
  return "8254E608 gate from " + Hex(lr) + ": partner=" + Hex(partner) + " com=" + std::to_string(com) +
         " -> " + std::to_string(result) + (forced ? " forced=1" : "");
}
// Session 137 (beta.2, the CPU block): the line for a blocked CPU reversal — the mirror of the forced line
// in src/reversal_probe.h, with (cpu) in place of (human). The handler form names the victim d; the counter
// site's test is called with d=0, so its form names the site instead. One grep for "auto reverse blocked:"
// finds both.
inline std::string BlockedText(uint32_t a, uint32_t d, uint32_t clock) {
  return "auto reverse blocked: a=" + Hex(a) + " (cpu) reverses d=" + Hex(d) + " clock " + std::to_string(clock);
}
inline std::string CounterBlockedText(uint32_t a, uint32_t clock) {
  return "auto reverse blocked: a=" + Hex(a) + " (cpu) site 0x825D5F30 clock " + std::to_string(clock);
}
// Session 122 (the strike probe): one RT press edge — the trigger as the game sees it (0-255) and the match
// clock, so a phone run can name the move that starts right after the user presses RT. The caller logs only
// rising edges (released -> pressed), so holding RT costs no lines.
inline std::string RTEdgeText(int rt, uint32_t clock) {
  return "RT edge: rt=" + std::to_string(rt) + " clk=" + std::to_string(clock);
}
// Case 3 (handler case 3 -> sub_82671568) assigns a 79x move: 795/797/799/796+772, 798/772, 789/790, 785/786,
// 782/783 (analysis §2.3). 793 is the single-move path (sub_824F37B0), so it never appears in a pair assign —
// a handler NONZERO with no 362/772 and no 79x pair after it is an "other" outcome, not a missed case 3.
inline bool IsCase3Move(uint32_t move) {
  switch (move) {
    case 782: case 783: case 785: case 786: case 789: case 790: case 793:
    case 795: case 796: case 797: case 798: case 799: return true;
    default: return false;
  }
}
inline bool IsCase3Pair(uint32_t move_x, uint32_t move_y) { return IsCase3Move(move_x) || IsCase3Move(move_y); }
inline bool IsReversalPair(uint32_t move_x, uint32_t move_y) { return move_x == 362 && move_y == 772; }
// The grapple-lock step nested inside a 362/772 assignment (772/772, caller 0x8254E7A0): it exits — and logs —
// before the 362/772 pair, so a pending handler NONZERO survives it and is consumed by the pair after.
inline bool IsLockPair(uint32_t move_x, uint32_t move_y) { return move_x == 772 && move_y == 772; }
// (B) The pair-block probe (S143, log-only in beta.4; the real skip from Session 147): the counter-pair
// families, from the 47-kind X/772 census (S143 §3, Lampiran C) and the phone-proven members. Family A
// is reverser-first (the decider + the strike fragments): the first char IS the reverser, so a CPU first
// char is a CPU counter. Family B is attacker-first (the handler path): the first char is the one being
// reversed, so a HUMAN first char means the reverser is CPU. A raw `com_a != 0 -> skip` guard would
// discard all 11 forced user reversals in session 056 (362/772 a=Taker), so the guard is per family.
// Never blocked: the lock/hold 772/772 and the normal grapple dispatcher pair 323/772. Any other X/772
// pair is unclassified (logged, no decision) so the phone test can classify it. Pairs whose second move
// is not 772 are not counter pairs at all. Session 064 (beta.4) classified three more from phone data
// (S145): 208 (the same strike-fragment caller as 207, sessions 054-064), 523 (three manual user
// counters, reverser-first) and 524 (523's sibling, same dispatcher move) join family A; 172 leans
// family B on one sample and stays unclassified until a second one. Session 066 (beta.6) added 451
// (S150): the same strike switch as 444/457 (caller flat 0x824F08B8, incoming move 901 -> 451), the
// registers are never swapped per case, so it is reverser-first like its siblings. 560 stays
// unclassified: its site is the general interaction dispatcher and the pair appears in both
// directions with no reversal window, so it is probably not a counter at all.
enum class PairBlockFamily { kFamilyA, kFamilyB, kNever, kUnclassified, kNotCounter };
inline PairBlockFamily ClassifyPair(uint32_t move_x, uint32_t move_y) {
  if (move_y != 772) return PairBlockFamily::kNotCounter;
  if (move_x == 772 || move_x == 323) return PairBlockFamily::kNever;  // lock/hold; normal grapple dispatcher pair
  if (move_x == 595 || move_x == 596 || move_x == 207 || move_x == 444 || move_x == 451 || move_x == 457)
    return PairBlockFamily::kFamilyA;  // reverser-first: decider + strike fragments
  if (move_x == 208 || move_x == 523 || move_x == 524)
    return PairBlockFamily::kFamilyA;  // reverser-first, classified from the beta.4 phone data (S145)
  if (IsReversalPair(move_x, move_y) || IsCase3Pair(move_x, move_y))
    return PairBlockFamily::kFamilyB;  // attacker-first: handler path (362 + case-3 79x)
  return PairBlockFamily::kUnclassified;  // any other X/772: logged, no decision
}
// Would the pair-block skip this pair? Family A skips a CPU first char; family B skips a HUMAN first
// char (its reverser is CPU); never/unclassified never skip. With AUTO REVERSE on the hook acts on
// this (Session 147); with it off the same decision is only logged (would-skip / would-keep).
inline bool PairBlockWouldSkip(PairBlockFamily family, uint32_t com_a) {
  switch (family) {
    case PairBlockFamily::kFamilyA: return com_a != 0;
    case PairBlockFamily::kFamilyB: return com_a == 0;
    default: return false;
  }
}
// The fields every pair-block line carries, so the would-skip, would-keep, unclassified and skipped
// lines can be matched against each other (and against the beta.4 log) field for field.
inline std::string PairBlockFields(PairBlockFamily family, uint32_t move_x, uint32_t move_y, uint32_t a, uint32_t com_a,
                                   uint32_t caller, uint32_t move_a, uint32_t move_b) {
  std::string s = "moves " + std::to_string(move_x) + "/" + std::to_string(move_y) + " a=" + Hex(a) +
                  " com_a=" + std::to_string(com_a);
  if (family == PairBlockFamily::kFamilyA) s += " family A";
  if (family == PairBlockFamily::kFamilyB) s += " family B";
  s += " caller " + Hex(caller) + " move_a=" + std::to_string(move_a) + " move_b=" + std::to_string(move_b);
  return s;
}
inline std::string PairBlockText(PairBlockFamily family, uint32_t move_x, uint32_t move_y, uint32_t a, uint32_t com_a,
                                 uint32_t caller, uint32_t move_a, uint32_t move_b) {
  std::string s = "pair block ";
  if (family == PairBlockFamily::kUnclassified) {
    s += "unclassified: ";
  } else {
    s += PairBlockWouldSkip(family, com_a) ? "would skip: " : "would keep: ";
  }
  return s + PairBlockFields(family, move_x, move_y, a, com_a, caller, move_a, move_b);
}
// Session 147 (beta.5): the pair assignment was actually skipped (AUTO REVERSE on, guard met) — the
// original never ran, so there is no pair-assign line for this pair; this line replaces it, with the
// match clock so repeated skips of the same pair (the game re-installing it) are visible as such.
inline std::string PairBlockSkippedText(PairBlockFamily family, uint32_t move_x, uint32_t move_y, uint32_t a,
                                        uint32_t com_a, uint32_t caller, uint32_t move_a, uint32_t move_b, uint32_t clock) {
  return "pair block skipped: " + PairBlockFields(family, move_x, move_y, a, com_a, caller, move_a, move_b) +
         " clock " + std::to_string(clock);
}

// Session 164 (the grapple-freeze watchdog): sessions 068, 075 and 079 froze the same way — a
// grapple, a pair-block skip of the CPU counter (444/772, then 595/772), then no move and no pair
// assign at all while the game, the renderer, the audio and the match clock kept running, with a
// SIGNATURE COMEBACK prompt on screen; only a match restart recovered it. Panel and crowd changes
// were present in 068 and absent in 075/079, so they are not the trigger on their own. The log
// never recorded the state the grapple/comeback sequence was left in, so this probe only watches:
// it arms on grapple activity (move 100, the 323/772 grapple pair, any pair-block skip), and when
// no move starts and no pair is assigned for over ten seconds of wall time while the match clock
// is still advancing, it dumps the last move, the last pair, the last skip, the cheat switches
// and both wrestlers' readable state once per silent episode, then logs one recovered line when
// activity resumes. Wall time, not frames: the match clock's rate follows the frame-rate lock, so
// a frame count would make "ten seconds" a guess. The clock must also have advanced since the
// last activity and still be moving at the dump, so a long pause menu (clock stopped) cannot
// fire it. Log-only: no hook changes its original call, nothing is written to the game.
// Session 166 (the watchdog, sharpened): the beta.2 phone run dumped nine episodes at the
// ten-second line and every one recovered on its own, the longest after 13.5 s - ordinary
// play (a wrestler down, a slow get-up) is silent that long, so a dump there says nothing.
// The watchdog is two-tier now. Past kFreezeSilenceMs the silence is only counted (a quiet
// episode, with its length kept for the summary) and both wrestlers' state is snapshotted;
// the dump itself waits for kFreezeDumpMs, well past anything beta.2 saw recover, and it
// says whether the pose stood still since the snapshot (same running move and state id for
// both chars: pose_still=1 is the frozen-pose signature, pose_still=0 a long quiet spell
// that still moved). The summary keeps the quiet count and the longest quiet silence, so
// the beta.2 comparison stays readable without nine dump lines a match.
inline constexpr uint64_t kFreezeSilenceMs = 10000;     // a quiet episode: counted, snapshotted, not dumped
inline constexpr uint64_t kFreezeDumpMs = 20000;        // the dump line: past every beta.2 self-recovery
inline constexpr uint32_t kFreezeClockAdvance = 300;    // match-clock frames since the last activity
inline constexpr uint64_t kFreezeClockFreshMs = 2000;   // the clock moved within this long at the dump
inline constexpr uint64_t kFreezeSkipThrottleMs = 2000; // identical post-skip state lines inside this window
inline constexpr uint32_t kGrappleMove = 100;           // the grapple move that opened every freeze sequence
// One wrestler's readable state, from the fields the existing probes already read safely: the
// running move id ([[char+0x1C]] halfword), the [char+0x4C4] state id the handler line logs, and
// the decider's two inputs [char+0x164] / [char+0x3A4] (Session 144). All reads, all guarded.
struct FreezeCharState {
  uint32_t ch = 0, move = 0, state = 0, f164 = 0, f3a4 = 0;
};
// The five cheat switches as they stand at the dump (src/cheats.h atomics, read by the tick).
struct FreezeCheats {
  bool finisher = false, signature = false, passive = false, omg = false, auto_reverse = false;
};
inline std::string FreezeCharStateText(const char* label, const FreezeCharState& s) {
  return std::string(label) + "=" + Hex(s.ch) + " " + label + "_move=" + std::to_string(s.move) + " " + label +
         "4c4=" + Hex(s.state) + " " + label + "164=" + Hex(s.f164) + " " + label + "3a4=" + Hex(s.f3a4);
}
inline std::string FreezeCheatsText(const FreezeCheats& c) {
  return std::string("cheats finisher=") + (c.finisher ? "1" : "0") + " signature=" + (c.signature ? "1" : "0") +
         " passive=" + (c.passive ? "1" : "0") + " omg=" + (c.omg ? "1" : "0") +
         " auto_reverse=" + (c.auto_reverse ? "1" : "0");
}
inline std::string FreezeAnnounceText() {
  return "freeze-watch probe on (S164, sharpened S166): grapple/pair-skip activity arms a silent-move watchdog; "
         "over 10 s with no move or pair assign is counted as a quiet episode, over 20 s while the match clock "
         "advances dumps the last move/pair/skip, both chars' state and whether the pose stood still, once per "
         "episode, log-only";
}
// The state right after a pair-block skip: the skipped line itself names only the first char, so
// this adds the second char and both chars' state, which is the sequence a freeze grows out of.
// Identical repeats inside the throttle window are counted as suppressed instead of logged.
inline std::string FreezePostSkipText(uint32_t move_x, uint32_t move_y, uint32_t com_a, uint32_t caller,
                                      uint32_t clock, const FreezeCharState& a, const FreezeCharState& b,
                                      uint32_t suppressed) {
  return "freeze-watch post-skip state: moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
         " com_a=" + std::to_string(com_a) + " caller " + Hex(caller) + " clk=" + std::to_string(clock) + " " +
         FreezeCharStateText("a", a) + " " + FreezeCharStateText("b", b) +
         " suppressed=" + std::to_string(suppressed);
}
inline std::string FreezeRecoveredText(uint32_t episode, uint64_t silence_ms, uint32_t clock,
                                       const std::string& by) {
  return "freeze-watch recovered: episode " + std::to_string(episode) +
         " silence_ms=" + std::to_string(silence_ms) + " clk=" + std::to_string(clock) + " by " + by;
}

// One handler test call: a/d are the call's r3/r6 (the two wrestlers), b is r4 (kind flag), result is r3 after
// the original (0/1). rt is the right trigger as the game sees it (0-255, -1 = no pad); com_a/com_d are
// sub_825A0B50(a)/(d) (0 = human); p24 is the byte at [[a+0x24]] (p24_ok false = the pointer was not readable);
// d28/a4c4/d4c4 are the [d+0x28]/[a+0x4C4]/[d+0x4C4] words; clock is frames since the bell; forced is true
// when the hook flipped the original's 0 to 1 (Session 119, toggle on, reverser human) — then result is 1.
struct HandlerEvent {
  uint32_t a = 0, d = 0, b = 0, result = 0;
  int rt = -1;
  uint32_t com_a = 0, com_d = 0;
  uint8_t p24 = 0;
  bool p24_ok = false;
  uint32_t d28 = 0, a4c4 = 0, d4c4 = 0;
  uint32_t clock = 0;
  bool forced = false;
};
// One char's move table (Q8): holder = [[char+0xC4C]+0x28], count = [holder+0], base = [holder+4].
// ok false = the chain was not readable at some step (the values are 0 then).
struct HolderInfo {
  uint32_t holder = 0, count = 0, base = 0;
  bool ok = false;
};

inline std::string HandlerCallText(const HandlerEvent& ev) {
  std::string s = "82655818 handler from " + Hex(kHandlerSite) + ": a=" + Hex(ev.a) + " d=" + Hex(ev.d) +
                  " b=" + std::to_string(ev.b) + " -> " + std::to_string(ev.result) + " rt=" + std::to_string(ev.rt) +
                  " com_a=" + std::to_string(ev.com_a) + " com_d=" + std::to_string(ev.com_d) + " p24=" +
                  (ev.p24_ok ? Hex(ev.p24, 2) : std::string("xx")) + " d28=" + Hex(ev.d28) + " a4c4=" + Hex(ev.a4c4) +
                  " d4c4=" + Hex(ev.d4c4) + " clk=" + std::to_string(ev.clock);
  if (ev.forced) s += " forced=1";  // only on a forced call: an unforced line stays byte-identical to S118
  return s;
}
inline std::string HolderText(uint32_t ch, const HolderInfo& info) {
  if (!info.ok) return "reversal probe char " + Hex(ch) + ": holder unreadable";
  return "reversal probe char " + Hex(ch) + ": holder " + Hex(info.holder) + " count " + std::to_string(info.count) +
         " base " + Hex(info.base);
}

// The per-match state of the Session 118 trace. The hook owns one (function-local static) and feeds it every
// handler test call and every pair assignment; the match clock marks match boundaries — it resets to 0 at each
// bell, so a clock smaller than the last one seen is a new match. All methods lock internally (the two hooks
// share this state); the host test drives one single-threaded.
struct ProbeSession {
  // The liveness header, once per process (the first handler call proves the probe runs).
  std::string Announce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (announced_) return "";
    announced_ = true;
    return "reversal probe handler trace on (S119): every call from 0x825517B0 incl. return 0, with RT + human/CPU + holder; "
           "AUTO REVERSE flips a 0 to a 1 for a human reverser while its toggle is on (forced=1, one [director] line each)";
  }
  // The match boundary: call with the clock before each handler call. When the clock shows a new match, returns
  // the previous match's summary line ("" otherwise) and resets the counters for the new match. A clock of 0
  // (before the bell) is ignored — it must not mask the boundary the next grapple reveals.
  std::string CheckBoundary(uint32_t clock) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (clock == 0) return "";
    if (last_clock_ > 0 && clock < last_clock_) {
      std::string summary = SummaryLocked();
      ResetLocked();
      last_clock_ = clock;
      return summary;
    }
    last_clock_ = clock;
    return "";
  }
  // One handler test call (return 0 included). Counts it, records a pending NONZERO for the pair correlation,
  // and returns the per-call line. A forced call is a NONZERO by construction (the flip sets result to 1).
  std::string HandlerCall(const HandlerEvent& ev) {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++calls_;
    if (ev.forced) ++forced_;
    if (ev.result != 0) {
      ++nonzero_;
      if (pending_) ++out_none_;  // the previous NONZERO never got its pair (replaced, not lost: counted)
      pending_ = true;
      pending_a_ = ev.a;
      pending_d_ = ev.d;
    }
    if (ev.rt > 0) {
      ++rt_gt0_;
      if (prev_rt_ <= 0) ++rt_presses_;  // an edge as the probe sees it (first sight of rt > 0 counts)
    }
    prev_rt_ = ev.rt;
    return HandlerCallText(ev);
  }
  // One pair assignment (every hit). A pending handler NONZERO is consumed by the pair after it, except the
  // nested 772/772 lock step, which it survives. Returns the outcome line when a pending NONZERO is consumed.
  std::string PairAssign(uint32_t move_x, uint32_t move_y, uint32_t lr) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (IsCase3Pair(move_x, move_y)) ++case3_pairs_;
    if (!pending_) return "";
    if (IsLockPair(move_x, move_y)) return "";  // the nested lock step: the outcome pair comes next
    const uint32_t a = pending_a_, d = pending_d_;
    pending_ = false;
    if (IsReversalPair(move_x, move_y)) {
      ++out_362_;
      return "82655818 handler outcome 362/772 (case 0/4/5) caller " + Hex(lr) + " for NONZERO a=" + Hex(a) +
             " d=" + Hex(d);
    }
    if (IsCase3Pair(move_x, move_y)) {
      ++out_79x_;
      return "82655818 handler outcome 79x (case 3) moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
             " caller " + Hex(lr) + " for NONZERO a=" + Hex(a) + " d=" + Hex(d);
    }
    ++out_other_;
    return "82655818 handler outcome OTHER moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
           " caller " + Hex(lr) + " for NONZERO a=" + Hex(a) + " d=" + Hex(d);
  }
  // Session 147 (beta.5, the pair block for real): a counter pair the hook skipped — the original
  // never ran, so no pair was assigned. A pending handler NONZERO is consumed here exactly as in
  // PairAssign (the nested 772/772 lock step is never skipped, so it needs no special case), so the
  // outcome accounting stays 1:1 instead of the pending NONZERO being consumed by some later pair.
  std::string PairAssignSkipped(uint32_t move_x, uint32_t move_y, uint32_t lr) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!pending_) return "";
    const uint32_t a = pending_a_, d = pending_d_;
    pending_ = false;
    ++out_skipped_;
    return "82655818 handler outcome SKIPPED moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
           " caller " + Hex(lr) + " for NONZERO a=" + Hex(a) + " d=" + Hex(d);
  }
  // Session 130 (beta.8, the validity-site liveness probe): one test call from the validity
  // site (lr 0x8267D350). Counts it (total, nonzero, per (b, c) window) and returns the log
  // line for it, or "" when it needs none. The line is bounded three ways: a first-seen line
  // once per (b, c, result) combination ever (the set is NOT reset at the boundary, like
  // NoteTestSite); a result-0 example line for the first three result-0 calls per match that
  // are not already a first-seen line; nothing else. The NONZERO line itself is logged by
  // the hook (every hit, as before), so this method never logs one. The RT proximity comes
  // from the session's edge window (read-only: the tick records edges, this only reads them).
  std::string ValidityCall(uint32_t b, uint32_t c, uint32_t result, uint32_t a, uint32_t d, uint32_t e,
                           uint32_t clock) {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++validity_calls_;
    if (result != 0) ++validity_nonzero_;
    auto& window = validity_windows_[std::make_pair(b, c)];
    ++window.first;
    if (result != 0) ++window.second;
    const bool in_window = InWindowLocked(clock);
    const uint32_t edge_age = in_window ? clock - last_edge_clock_ : 0;
    if (validity_seen_.emplace(b, c, result).second)
      return ValidityFirstSeenText(b, c, result, a, d, e, in_window, edge_age);
    if (result == 0 && validity_zero_examples_ < 3) {
      ++validity_zero_examples_;
      return ValidityZeroText(b, c, a, d, e, clock, in_window, edge_age);
    }
    return "";
  }
  // One char's move table, once per char per match (the cache clears at the boundary). Returns the holder
  // line the first time, "" after.
  std::string Holder(uint32_t ch, const HolderInfo& info) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!holders_.emplace(ch, info).second) return "";
    return HolderText(ch, info);
  }
  // Session 124 (beta.7, the post-edge window): the match clock of the last RT edge the cheats tick
  // recorded, 0 when none yet. (The S123 spec said this field already existed — it did not; only the
  // ProbeSession type did. It is added here, with the window methods below.)
  void NoteEdge(uint32_t clock) {
    const std::lock_guard<std::mutex> lock(mutex_);
    last_edge_clock_ = clock;
  }
  // True when clock is within kEdgeWindowFrames after the last edge. The clock resets to 0 at each bell, so
  // an edge from the previous match can never open a window in the next one (clock < last_edge_clock_).
  bool InEdgeWindow(uint32_t clock) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return InWindowLocked(clock);
  }
  // Frames since the last edge (0 outside the window), for the window marker on the log line.
  uint32_t EdgeAge(uint32_t clock) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return InWindowLocked(clock) ? clock - last_edge_clock_ : 0;
  }
  uint32_t last_edge_clock() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return last_edge_clock_;
  }
  // The per-match summary, from the counters as they stand now. A pending NONZERO still open counts as
  // "none" (its pair never arrived before the summary). The holder list is the chars seen this match.
  std::string Summary() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return SummaryLocked();
  }
  // Counters, for the host test.
  uint32_t calls() const { return calls_; }
  uint32_t nonzero() const { return nonzero_; }
  uint32_t forced() const { return forced_; }
  uint32_t rt_presses() const { return rt_presses_; }
  uint32_t out_362() const { return out_362_; }
  uint32_t out_79x() const { return out_79x_; }
  uint32_t out_other() const { return out_other_; }
  uint32_t out_none() const { return out_none_ + (pending_ ? 1 : 0); }
  uint32_t case3_pairs() const { return case3_pairs_; }
  // Session 130: the validity-site counters (per match; the first-seen set is per process).
  uint32_t validity_calls() const { return validity_calls_; }
  uint32_t validity_nonzero() const { return validity_nonzero_; }
  uint32_t validity_zero_examples() const { return validity_zero_examples_; }
  // Calls / nonzero for one (b, c) window (0, 0 when the window never ran).
  std::pair<uint32_t, uint32_t> validity_window(uint32_t b, uint32_t c) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = validity_windows_.find(std::make_pair(b, c));
    return it == validity_windows_.end() ? std::pair<uint32_t, uint32_t>{0, 0} : it->second;
  }
  // Session 144 (beta.4): the pair-block probe counts (per match), the decider-input count and the
  // new-site count. PairBlockNote takes the classification and the would-skip decision the hook made;
  // an unclassified pair counts separately (no decision). Session 147 (beta.5): the decider-input
  // count becomes the check-B count (the decider-entry hook never fired and is gone), and actual
  // skips count separately from would-skips — with AUTO REVERSE on a would-skip pair is skipped and
  // counted here, with it off it is counted as would-skip above. The check-B announce is once per
  // process, like Announce() — it is NOT reset at the match boundary.
  void PairBlockNote(PairBlockFamily family, bool would_skip) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (family == PairBlockFamily::kUnclassified) {
      ++pair_unclass_;
      return;
    }
    if (would_skip) ++pair_skip_; else ++pair_keep_;
  }
  void PairBlockSkippedNote() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++pair_skipped_;
  }
  void CheckBNote() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++check_b_inputs_;
  }
  void TailCheckNote() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++tail_check_inputs_;
  }
  void NewSiteNote() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++new_site_;
  }
  // Session 154: the strike-gate counters. The predicate count that matters is a human reverser
  // refused (result 0) at one of the four 523 sites — that is the only shape a later force could
  // flip — so it is counted apart from raw calls.
  void StrikePredicateNote(bool human_involved, bool site_523, bool human_reverser, uint32_t result, uint32_t mode,
                           uint32_t clock) {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++strike_predicate_calls_;
    if (human_involved) ++strike_predicate_human_;
    if (site_523 && human_reverser && result == 0) ++strike_predicate_523_human_zero_;
    // Session 157: a mode-1 call that finds the human reverser eligible opens (or extends) the
    // eligibility burst the validity detail is judged against — session 070's five bursts were
    // exactly this shape, with no validity line inside any of them.
    if (mode == 1 && human_reverser && result != 0) last_predicate_burst_clock_ = clock;
  }
  // Session 157: one validity call with its human/CPU readings, counted every hit and logged at
  // most once per burst per (lr, a, d, b, c, result) shape, and only when a human is involved —
  // the deciding samples are a human-a result 0 inside a predicate burst (the window that never
  // opened) and a human-a result 0 just before a class-II pair. Returns the detail line or "".
  std::string ValidityDetail(uint32_t lr, uint32_t a, uint32_t com_a, uint32_t a_move, uint32_t d, uint32_t com_d,
                             uint32_t d_move, uint32_t b, uint32_t c, uint32_t e, uint32_t result, uint32_t clock) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const bool human_a = com_a == 0;
    const bool human_involved = human_a || com_d == 0;
    const bool predicate_burst = last_predicate_burst_clock_ != 0 && clock >= last_predicate_burst_clock_ &&
                                 (clock - last_predicate_burst_clock_) <= kStrikeBurstFrames;
    if (human_a) {
      ++validity_human_a_;
      if (result == 0) {
        ++validity_human_a_zero_;
        if (predicate_burst) ++validity_zero_predicate_burst_;
      }
    }
    if (!human_involved) return "";
    const auto key = std::make_tuple(lr, a, d, b, c, result);
    const auto it = validity_detail_seen_.find(key);
    if (it != validity_detail_seen_.end() && clock >= it->second && (clock - it->second) <= kStrikeBurstFrames) {
      ++validity_detail_suppressed_;
      return "";
    }
    validity_detail_seen_[key] = clock;
    const bool in_window = InWindowLocked(clock);
    return ValidityDetailText(lr, a, com_a, a_move, d, com_d, d_move, b, c, e, clock, result, in_window,
                              in_window ? clock - last_edge_clock_ : 0, predicate_burst);
  }
  // Session 157: one evaluator entry call. Handled-human (a human involved and the original
  // returned nonzero) is counted apart: on a failed human strike hit, a handled chain with no
  // counter pair is the other claim that took the hit first.
  // Session 164: one narrow strike force at the validity site. Counted per match so the
  // summary says how many attempts the force made; the pair lines after each force line say
  // whether an attempt became a counter.
  void StrikeValidityForcedNote() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++strike_validity_forced_;
  }
  void StrikeEvaluatorNote(StrikeEvaluator kind, bool human_involved, uint32_t result) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const int i = static_cast<int>(kind);
    ++strike_evaluator_calls_[i];
    if (human_involved) {
      ++strike_evaluator_human_[i];
      if (result != 0) ++strike_evaluator_handled_human_[i];
    }
  }
  std::string StrikeEvaluatorAnnounce(StrikeEvaluator kind) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const int i = static_cast<int>(kind);
    if (strike_evaluator_announced_[i]) return "";
    strike_evaluator_announced_[i] = true;
    return StrikeEvaluatorAnnounceText(kind);
  }
  void StrikePairValueNote(bool human, int32_t result) {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++strike_pair_value_calls_;
    if (human) {
      ++strike_pair_value_human_;
      if (result == -1) ++strike_pair_value_human_minus1_;
    }
  }
  void StrikeSwitchCallerNote(bool human_involved) {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++strike_switch_caller_calls_;
    if (human_involved) ++strike_switch_caller_human_;
  }
  std::string CheckBAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (check_b_announced_) return "";
    check_b_announced_ = true;
    return CheckBAnnounceText();
  }
  std::string TailCheckAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (tail_check_announced_) return "";
    tail_check_announced_ = true;
    return TailCheckAnnounceText();
  }
  std::string HoldEntryAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (hold_entry_announced_) return "";
    hold_entry_announced_ = true;
    return HoldEntryAnnounceText();
  }
  std::string StrikePredicateAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (strike_predicate_announced_) return "";
    strike_predicate_announced_ = true;
    return StrikePredicateAnnounceText();
  }
  std::string StrikePairValueAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (strike_pair_value_announced_) return "";
    strike_pair_value_announced_ = true;
    return StrikePairValueAnnounceText();
  }
  std::string StrikeSwitchCallerAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (strike_switch_caller_announced_) return "";
    strike_switch_caller_announced_ = true;
    return StrikeSwitchCallerAnnounceText();
  }
  // Session 164 (the grapple-freeze watchdog): the announce is once per process and the tick
  // calls it before any filter, so a silent log means the tick never ran, not that the watchdog
  // was filtered out. The activity notes below are fed by the move-start and pair-assign hooks
  // (every hit, original always called exactly as before); each returns the recovered line when
  // it ends a dumped silent episode, "" otherwise. A clock smaller than the last activity clock
  // is a new match: an open episode closes silently there (a restart is not a recovery) and the
  // watchdog disarms until the new match's first grapple or skip.
  std::string FreezeAnnounce() {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (freeze_announced_) return "";
    freeze_announced_ = true;
    return FreezeAnnounceText();
  }
  std::string FreezeNoteMove(uint64_t now_ms, uint32_t clock, const char* fn, uint32_t move, uint32_t ch,
                             uint32_t target, uint32_t lr) {
    const std::lock_guard<std::mutex> lock(mutex_);
    std::string recovered = FreezeActivityLocked(now_ms, clock, "move " + std::to_string(move));
    freeze_last_move_fn_ = fn;
    freeze_last_move_ = move;
    freeze_last_move_ch_ = ch;
    freeze_last_move_target_ = target;
    freeze_last_move_lr_ = lr;
    freeze_last_move_clock_ = clock;
    freeze_last_move_ms_ = now_ms;
    freeze_has_move_ = true;
    if (move == kGrappleMove) FreezeArmLocked();
    return recovered;
  }
  // One pair assignment, assigned or skipped. A skip and the 323/772 grapple pair arm the
  // watchdog; every pair counts as activity either way. com_a is only known for classified
  // pairs (the hook reads it for the block decision); com_known says whether to trust it.
  std::string FreezeNotePair(uint64_t now_ms, uint32_t clock, uint32_t a, uint32_t b, uint32_t move_x,
                             uint32_t move_y, uint32_t lr, bool skipped, bool com_known, uint32_t com_a) {
    const std::lock_guard<std::mutex> lock(mutex_);
    std::string recovered =
        FreezeActivityLocked(now_ms, clock, "pair " + std::to_string(move_x) + "/" + std::to_string(move_y));
    freeze_last_pair_a_ = a;
    freeze_last_pair_b_ = b;
    freeze_last_pair_x_ = move_x;
    freeze_last_pair_y_ = move_y;
    freeze_last_pair_lr_ = lr;
    freeze_last_pair_clock_ = clock;
    freeze_last_pair_ms_ = now_ms;
    freeze_last_pair_skipped_ = skipped;
    freeze_has_pair_ = true;
    if (skipped) {
      freeze_last_skip_a_ = a;
      freeze_last_skip_b_ = b;
      freeze_last_skip_x_ = move_x;
      freeze_last_skip_y_ = move_y;
      freeze_last_skip_lr_ = lr;
      freeze_last_skip_clock_ = clock;
      freeze_last_skip_ms_ = now_ms;
      freeze_last_skip_com_a_ = com_known ? com_a : 0;
      freeze_has_skip_ = true;
    }
    if (skipped || (move_x == 323 && move_y == 772)) FreezeArmLocked();
    return recovered;
  }
  // The post-skip state line, throttled: the same (a, b, moves) inside kFreezeSkipThrottleMs
  // is counted, not logged, and the count rides on the next line that does log. A different
  // pair always logs, so the run-up to a freeze stays readable without a spam burst when the
  // game re-installs the same counter pair repeatedly.
  std::string FreezePostSkip(uint64_t now_ms, uint32_t clock, uint32_t com_a, uint32_t caller,
                             const FreezeCharState& a, const FreezeCharState& b) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const bool same = freeze_skip_logged_ && a.ch == freeze_skip_log_a_ && b.ch == freeze_skip_log_b_ &&
                      freeze_last_skip_x_ == freeze_skip_log_x_ && freeze_last_skip_y_ == freeze_skip_log_y_;
    if (same && now_ms >= freeze_skip_log_ms_ && (now_ms - freeze_skip_log_ms_) < kFreezeSkipThrottleMs) {
      ++freeze_skip_suppressed_;
      ++freeze_skip_suppressed_total_;
      return "";
    }
    const uint32_t suppressed = freeze_skip_suppressed_;
    freeze_skip_suppressed_ = 0;
    freeze_skip_logged_ = true;
    freeze_skip_log_a_ = a.ch;
    freeze_skip_log_b_ = b.ch;
    freeze_skip_log_x_ = freeze_last_skip_x_;
    freeze_skip_log_y_ = freeze_last_skip_y_;
    freeze_skip_log_ms_ = now_ms;
    return FreezePostSkipText(freeze_last_skip_x_, freeze_last_skip_y_, com_a, caller, clock, a, b, suppressed);
  }
  // The two chars whose state the dump reads: the last pair's, or the last move's char/target
  // when no pair has run yet. (0, 0) before any activity; the tick's guarded reads turn that
  // into zeros, never a wild deref.
  std::pair<uint32_t, uint32_t> FreezeChars() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (freeze_has_pair_) return {freeze_last_pair_a_, freeze_last_pair_b_};
    if (freeze_has_move_) return {freeze_last_move_ch_, freeze_last_move_target_};
    return {0, 0};
  }
  // One tick of the watchdog (the cheats tick calls it once a frame, before its idle return).
  // Returns the dump line once per dumped episode, "" otherwise. Every gate must hold: armed
  // by grapple/skip activity, in a match (clock nonzero, not rewound past the last activity),
  // the clock advanced at least kFreezeClockAdvance frames since that activity, and the clock
  // still moving (changed within kFreezeClockFreshMs) - the last two keep a pause menu or a
  // stopped clock from firing it. Session 166: past kFreezeSilenceMs the episode is quiet
  // (counted once, both chars snapshotted, no line); only past kFreezeDumpMs does it dump,
  // with pose_still saying whether the snapshot's move/state pair survived unchanged.
  std::string FreezeTick(uint64_t now_ms, uint32_t clock, const FreezeCheats& cheats,
                         const FreezeCharState& a, const FreezeCharState& b) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (clock != freeze_tick_clock_) {
      freeze_tick_clock_ = clock;
      freeze_clock_changed_ms_ = now_ms;
    }
    if (!freeze_armed_ || freeze_episode_open_ || clock == 0) return "";
    if (clock < freeze_last_activity_clock_) return "";  // a new match; activity there re-arms
    if (now_ms < freeze_last_activity_ms_ || (now_ms - freeze_last_activity_ms_) <= kFreezeSilenceMs) return "";
    if ((clock - freeze_last_activity_clock_) < kFreezeClockAdvance) return "";
    if (now_ms < freeze_clock_changed_ms_ || (now_ms - freeze_clock_changed_ms_) > kFreezeClockFreshMs) return "";
    if (!freeze_quiet_open_) {  // the quiet tier: count it and take the pose snapshot, no line
      freeze_quiet_open_ = true;
      ++freeze_quiet_;
      freeze_quiet_a_ = a;
      freeze_quiet_b_ = b;
      freeze_quiet_ms_ = now_ms;
    }
    if ((now_ms - freeze_last_activity_ms_) <= kFreezeDumpMs) return "";
    freeze_episode_open_ = true;
    ++freeze_episodes_;
    const uint64_t silence_ms = now_ms - freeze_last_activity_ms_;
    const bool pose_still = a.ch == freeze_quiet_a_.ch && b.ch == freeze_quiet_b_.ch &&
                            a.move == freeze_quiet_a_.move && b.move == freeze_quiet_b_.move &&
                            a.state == freeze_quiet_a_.state && b.state == freeze_quiet_b_.state;
    std::string s = "freeze-watch dump: episode " + std::to_string(freeze_episodes_) +
                    " silence_ms=" + std::to_string(silence_ms) + " clk=" + std::to_string(clock) +
                    " clock_advance=" + std::to_string(clock - freeze_last_activity_clock_) +
                    " pose_still=" + (pose_still ? "1" : "0") +
                    " pose_snapshot_age_ms=" + std::to_string(now_ms - freeze_quiet_ms_) + " last_move=";
    if (freeze_has_move_) {
      s += std::to_string(freeze_last_move_) + " by " + freeze_last_move_fn_ + " char=" + Hex(freeze_last_move_ch_) +
           " target=" + Hex(freeze_last_move_target_) + " caller=" + Hex(freeze_last_move_lr_) +
           " clk=" + std::to_string(freeze_last_move_clock_) +
           " age_ms=" + std::to_string(now_ms - freeze_last_move_ms_);
    } else {
      s += "none";
    }
    s += " last_pair=";
    if (freeze_has_pair_) {
      s += std::to_string(freeze_last_pair_x_) + "/" + std::to_string(freeze_last_pair_y_) +
           " a=" + Hex(freeze_last_pair_a_) + " b=" + Hex(freeze_last_pair_b_) +
           " caller=" + Hex(freeze_last_pair_lr_) + " skipped=" + (freeze_last_pair_skipped_ ? "1" : "0") +
           " clk=" + std::to_string(freeze_last_pair_clock_) +
           " age_ms=" + std::to_string(now_ms - freeze_last_pair_ms_);
    } else {
      s += "none";
    }
    s += " last_skip=";
    if (freeze_has_skip_) {
      s += std::to_string(freeze_last_skip_x_) + "/" + std::to_string(freeze_last_skip_y_) +
           " a=" + Hex(freeze_last_skip_a_) + " b=" + Hex(freeze_last_skip_b_) +
           " com_a=" + std::to_string(freeze_last_skip_com_a_) + " caller=" + Hex(freeze_last_skip_lr_) +
           " clk=" + std::to_string(freeze_last_skip_clock_) +
           " age_ms=" + std::to_string(now_ms - freeze_last_skip_ms_);
    } else {
      s += "none";
    }
    s += " " + FreezeCheatsText(cheats) + " " + FreezeCharStateText("a", a) + " " + FreezeCharStateText("b", b);
    return s;
  }
  // Session 164 counters, for the host test.
  uint32_t freeze_episodes() const { return freeze_episodes_; }
  uint32_t freeze_recovered() const { return freeze_recovered_; }
  uint32_t freeze_quiet() const { return freeze_quiet_; }
  uint64_t freeze_longest_silence_ms() const { return freeze_longest_silence_ms_; }
  uint32_t freeze_skip_suppressed() const { return freeze_skip_suppressed_total_; }
  bool freeze_armed() const { return freeze_armed_; }
  // Counters, for the host test (Session 144 + 147).
  uint32_t pair_would_skip() const { return pair_skip_; }
  uint32_t pair_would_keep() const { return pair_keep_; }
  uint32_t pair_unclassified() const { return pair_unclass_; }
  uint32_t pair_skipped() const { return pair_skipped_; }
  uint32_t check_b_inputs() const { return check_b_inputs_; }
  uint32_t tail_check_inputs() const { return tail_check_inputs_; }
  uint32_t new_site() const { return new_site_; }
  uint32_t out_skipped() const { return out_skipped_; }
  uint32_t strike_predicate_calls() const { return strike_predicate_calls_; }
  uint32_t strike_predicate_human() const { return strike_predicate_human_; }
  uint32_t strike_predicate_523_human_zero() const { return strike_predicate_523_human_zero_; }
  uint32_t strike_pair_value_calls() const { return strike_pair_value_calls_; }
  uint32_t strike_pair_value_human() const { return strike_pair_value_human_; }
  uint32_t strike_pair_value_human_minus1() const { return strike_pair_value_human_minus1_; }
  uint32_t strike_switch_caller_calls() const { return strike_switch_caller_calls_; }
  uint32_t strike_switch_caller_human() const { return strike_switch_caller_human_; }
  // Session 157 counters, for the host test.
  uint32_t strike_validity_forced() const { return strike_validity_forced_; }
  uint32_t validity_human_a() const { return validity_human_a_; }
  uint32_t validity_human_a_zero() const { return validity_human_a_zero_; }
  uint32_t validity_zero_predicate_burst() const { return validity_zero_predicate_burst_; }
  uint32_t validity_detail_suppressed() const { return validity_detail_suppressed_; }
  uint32_t strike_evaluator_calls(StrikeEvaluator kind) const {
    return strike_evaluator_calls_[static_cast<int>(kind)];
  }
  uint32_t strike_evaluator_human(StrikeEvaluator kind) const {
    return strike_evaluator_human_[static_cast<int>(kind)];
  }
  uint32_t strike_evaluator_handled_human(StrikeEvaluator kind) const {
    return strike_evaluator_handled_human_[static_cast<int>(kind)];
  }

 private:
  std::string SummaryLocked() const {
    std::string s = "reversal probe match summary: handler calls " + std::to_string(calls_) + ", nonzero " +
                    std::to_string(nonzero_) + ", rt>0 " + std::to_string(rt_gt0_) + ", rt presses " +
                    std::to_string(rt_presses_) + ", forced " + std::to_string(forced_) + ", outcomes 362/772 " +
                    std::to_string(out_362_) + ", case3 " + std::to_string(out_79x_) + ", other " +
                    std::to_string(out_other_) + ", none " + std::to_string(out_none_ + (pending_ ? 1 : 0)) +
                    (out_skipped_ ? ", skipped " + std::to_string(out_skipped_) : "") + ValiditySummaryLocked() +
                    ProbeSummaryLocked() + FreezeSummaryLocked() + "; chars:";
    if (holders_.empty()) return s + " none";
    for (const auto& [ch, info] : holders_) {
      s += " " + Hex(ch) + " holder ";
      s += info.ok ? Hex(info.holder) + " count " + std::to_string(info.count) + " base " + Hex(info.base)
                   : std::string("unreadable");
      s += ";";
    }
    return s;
  }
  // Session 130: the validity segment of the summary ("; validity calls N, nonzero M" plus one
  // "b{b}c{c} calls/nonzero" per window that ran, in (b, c) order). Empty when the site never ran,
  // so a match without a validity call keeps the summary byte-identical to before.
  std::string ValiditySummaryLocked() const {
    if (validity_calls_ == 0) return "";
    std::string s = "; validity calls " + std::to_string(validity_calls_) + ", nonzero " + std::to_string(validity_nonzero_) +
                    ", human-a " + std::to_string(validity_human_a_) + ", human-a-zero " +
                    std::to_string(validity_human_a_zero_) + ", validity-zero-predicate-burst " +
                    std::to_string(validity_zero_predicate_burst_) + ", detail-suppressed " +
                    std::to_string(validity_detail_suppressed_) +
                    (strike_validity_forced_ ? ", strike-forced " + std::to_string(strike_validity_forced_) : "");
    for (const auto& [window, counts] : validity_windows_) {
      s += " b" + std::to_string(window.first) + "c" + std::to_string(window.second) + " " +
           std::to_string(counts.first) + "/" + std::to_string(counts.second);
    }
    return s;
  }
  // Session 144 + 147: the probe segment ("; pair block would-skip N, would-keep M, unclassified K,
  // skipped S; check-b inputs C; new site S"). Empty when the probes never ran, so a match without
  // them keeps the summary byte-identical to before.
  std::string ProbeSummaryLocked() const {
    if (pair_skip_ == 0 && pair_keep_ == 0 && pair_unclass_ == 0 && pair_skipped_ == 0 && check_b_inputs_ == 0 &&
        tail_check_inputs_ == 0 && new_site_ == 0 && strike_predicate_calls_ == 0 &&
        strike_pair_value_calls_ == 0 && strike_switch_caller_calls_ == 0 &&
        strike_evaluator_calls_[0] == 0 && strike_evaluator_calls_[1] == 0 && strike_evaluator_calls_[2] == 0)
      return "";
    return "; pair block would-skip " + std::to_string(pair_skip_) + ", would-keep " + std::to_string(pair_keep_) +
           ", unclassified " + std::to_string(pair_unclass_) + ", skipped " + std::to_string(pair_skipped_) +
           "; check-b inputs " + std::to_string(check_b_inputs_) +
           "; tail-check inputs " + std::to_string(tail_check_inputs_) + "; new site " + std::to_string(new_site_) +
           "; strike predicate calls " + std::to_string(strike_predicate_calls_) + " human " +
           std::to_string(strike_predicate_human_) + " 523-human-zero " +
           std::to_string(strike_predicate_523_human_zero_) + "; strike pair-value calls " +
           std::to_string(strike_pair_value_calls_) + " human " + std::to_string(strike_pair_value_human_) +
           " human-minus1 " + std::to_string(strike_pair_value_human_minus1_) + "; strike switch-caller calls " +
           std::to_string(strike_switch_caller_calls_) + " human " + std::to_string(strike_switch_caller_human_) +
           StrikeEvaluatorSummaryLocked();
  }
  // Session 157: the evaluator segment, one "label calls N human H handled-human X" per entry.
  std::string StrikeEvaluatorSummaryLocked() const {
    std::string s;
    for (int i = 0; i < 3; ++i) {
      s += "; strike evaluator ";
      s += StrikeEvaluatorLabel(static_cast<StrikeEvaluator>(i));
      s += " calls " + std::to_string(strike_evaluator_calls_[i]) + " human " +
           std::to_string(strike_evaluator_human_[i]) + " handled-human " +
           std::to_string(strike_evaluator_handled_human_[i]);
    }
    return s;
  }
  // Session 164: the freeze-watch segment. Empty when the watchdog never armed this match, so
  // a match with no grapple/skip keeps the summary byte-identical to before.
  std::string FreezeSummaryLocked() const {
    if (!freeze_armed_ever_ && freeze_episodes_ == 0) return "";
    return "; freeze-watch episodes " + std::to_string(freeze_episodes_) + " recovered " +
           std::to_string(freeze_recovered_) + " quiet " + std::to_string(freeze_quiet_) +
           " longest_silence_ms " + std::to_string(freeze_longest_silence_ms_) +
           " skip-state-suppressed " + std::to_string(freeze_skip_suppressed_total_);
  }
  // Session 164: one move/pair activity. Ends a dumped episode with the recovered line, and
  // always moves the silence baseline. A rewound clock is a new match: the open episode (if
  // any) closes without a recovered line and the watchdog disarms; the counters stay for the
  // boundary summary, like every other per-match counter here.
  std::string FreezeActivityLocked(uint64_t now_ms, uint32_t clock, const std::string& by) {
    std::string recovered;
    if (freeze_quiet_open_) {  // Session 166: the quiet spell's full length, for the summary
      freeze_quiet_open_ = false;
      if (now_ms >= freeze_last_activity_ms_ &&
          (now_ms - freeze_last_activity_ms_) > freeze_longest_silence_ms_)
        freeze_longest_silence_ms_ = now_ms - freeze_last_activity_ms_;
    }
    if (freeze_has_activity_ && clock < freeze_last_activity_clock_) {
      freeze_episode_open_ = false;
      freeze_armed_ = false;
    } else if (freeze_episode_open_) {
      freeze_episode_open_ = false;
      ++freeze_recovered_;
      recovered = FreezeRecoveredText(freeze_episodes_,
                                      now_ms >= freeze_last_activity_ms_ ? now_ms - freeze_last_activity_ms_ : 0,
                                      clock, by);
    }
    freeze_has_activity_ = true;
    freeze_last_activity_ms_ = now_ms;
    freeze_last_activity_clock_ = clock;
    return recovered;
  }
  void FreezeArmLocked() {
    freeze_armed_ = true;
    freeze_armed_ever_ = true;
  }
  void ResetLocked() {
    calls_ = nonzero_ = forced_ = rt_gt0_ = rt_presses_ = 0;
    out_362_ = out_79x_ = out_other_ = out_none_ = out_skipped_ = case3_pairs_ = 0;
    validity_calls_ = validity_nonzero_ = validity_zero_examples_ = 0;
    pair_skip_ = pair_keep_ = pair_unclass_ = pair_skipped_ = check_b_inputs_ = tail_check_inputs_ = new_site_ = 0;
    strike_predicate_calls_ = strike_predicate_human_ = strike_predicate_523_human_zero_ = 0;
    strike_pair_value_calls_ = strike_pair_value_human_ = strike_pair_value_human_minus1_ = 0;
    strike_switch_caller_calls_ = strike_switch_caller_human_ = 0;
    validity_human_a_ = validity_human_a_zero_ = validity_zero_predicate_burst_ = validity_detail_suppressed_ = 0;
    strike_validity_forced_ = 0;
    validity_detail_seen_.clear();
    last_predicate_burst_clock_ = 0;
    strike_evaluator_calls_[0] = strike_evaluator_calls_[1] = strike_evaluator_calls_[2] = 0;
    strike_evaluator_human_[0] = strike_evaluator_human_[1] = strike_evaluator_human_[2] = 0;
    strike_evaluator_handled_human_[0] = strike_evaluator_handled_human_[1] =
        strike_evaluator_handled_human_[2] = 0;
    freeze_armed_ = freeze_armed_ever_ = freeze_episode_open_ = freeze_has_activity_ = false;
    freeze_has_move_ = freeze_has_pair_ = freeze_has_skip_ = freeze_skip_logged_ = false;
    freeze_episodes_ = freeze_recovered_ = freeze_skip_suppressed_ = freeze_skip_suppressed_total_ = 0;
    freeze_quiet_ = 0;
    freeze_longest_silence_ms_ = 0;
    freeze_quiet_open_ = false;
    freeze_quiet_ms_ = 0;
    freeze_quiet_a_ = FreezeCharState{};
    freeze_quiet_b_ = FreezeCharState{};
    freeze_last_activity_ms_ = freeze_last_move_ms_ = freeze_last_pair_ms_ = freeze_last_skip_ms_ = 0;
    freeze_last_activity_clock_ = freeze_last_move_clock_ = freeze_last_pair_clock_ = freeze_last_skip_clock_ = 0;
    freeze_tick_clock_ = 0;
    freeze_clock_changed_ms_ = 0;
    validity_windows_.clear();  // the per-match windows reset; validity_seen_ does NOT (per process)
    pending_ = false;
    pending_a_ = pending_d_ = 0;
    prev_rt_ = 0;
    last_edge_clock_ = 0;  // a new match starts with no edge yet (Session 124)
    holders_.clear();
  }
  // Session 124: the post-edge window test, lock already held. last_edge_clock_ == 0 means no edge yet.
  bool InWindowLocked(uint32_t clock) const {
    return last_edge_clock_ != 0 && clock >= last_edge_clock_ && (clock - last_edge_clock_) <= kEdgeWindowFrames;
  }
  mutable std::mutex mutex_;
  bool announced_ = false;
  uint32_t last_clock_ = 0;
  uint32_t last_edge_clock_ = 0;
  uint32_t calls_ = 0, nonzero_ = 0, forced_ = 0, rt_gt0_ = 0, rt_presses_ = 0;
  uint32_t out_362_ = 0, out_79x_ = 0, out_other_ = 0, out_none_ = 0, out_skipped_ = 0, case3_pairs_ = 0;
  // Session 130: the validity-site counters (per match) and the per-(b, c) windows. The first-seen
  // set is per process, NOT reset at the match boundary (like NoteTestSite's set): which windows
  // exist is a property of the site, not of one match.
  uint32_t validity_calls_ = 0, validity_nonzero_ = 0, validity_zero_examples_ = 0;
  std::map<std::pair<uint32_t, uint32_t>, std::pair<uint32_t, uint32_t>> validity_windows_;
  std::set<std::tuple<uint32_t, uint32_t, uint32_t>> validity_seen_;
  // Session 144 + 147 (beta.4 + beta.5): the pair-block / check-B / new-site counters (per match;
  // reset at the boundary) and the check-B announce flag (per process, like announced_ — NOT reset).
  uint32_t pair_skip_ = 0, pair_keep_ = 0, pair_unclass_ = 0, pair_skipped_ = 0, check_b_inputs_ = 0,
           tail_check_inputs_ = 0, new_site_ = 0;
  bool check_b_announced_ = false;
  bool tail_check_announced_ = false;
  bool hold_entry_announced_ = false;  // Session 166: per process, like the other announces
  // Session 154: the strike-gate counters (per match) and announce flags (per process).
  uint32_t strike_predicate_calls_ = 0, strike_predicate_human_ = 0, strike_predicate_523_human_zero_ = 0;
  uint32_t strike_pair_value_calls_ = 0, strike_pair_value_human_ = 0, strike_pair_value_human_minus1_ = 0;
  uint32_t strike_switch_caller_calls_ = 0, strike_switch_caller_human_ = 0;
  bool strike_predicate_announced_ = false;
  bool strike_pair_value_announced_ = false;
  bool strike_switch_caller_announced_ = false;
  // Session 157: validity-detail counters + per-burst dedup (per match), the last eligibility
  // burst clock (per match), and the evaluator counters (per match) with announce flags (per
  // process, like the S154 ones — NOT reset at the boundary).
  uint32_t validity_human_a_ = 0, validity_human_a_zero_ = 0, validity_zero_predicate_burst_ = 0,
           validity_detail_suppressed_ = 0;
  uint32_t strike_validity_forced_ = 0;  // Session 164: narrow strike forces this match
  std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>, uint32_t> validity_detail_seen_;
  uint32_t last_predicate_burst_clock_ = 0;
  uint32_t strike_evaluator_calls_[3] = {0, 0, 0};
  uint32_t strike_evaluator_human_[3] = {0, 0, 0};
  uint32_t strike_evaluator_handled_human_[3] = {0, 0, 0};
  bool strike_evaluator_announced_[3] = {false, false, false};
  // Session 164 (the grapple-freeze watchdog): per-match state, reset at the boundary; the
  // announce flag is per process, like the others. Times are wall milliseconds from the hooks'
  // steady clock; clocks are match-clock frames.
  bool freeze_announced_ = false;
  bool freeze_armed_ = false, freeze_armed_ever_ = false, freeze_episode_open_ = false;
  bool freeze_has_activity_ = false, freeze_has_move_ = false, freeze_has_pair_ = false, freeze_has_skip_ = false;
  uint64_t freeze_last_activity_ms_ = 0, freeze_clock_changed_ms_ = 0;
  uint32_t freeze_last_activity_clock_ = 0, freeze_tick_clock_ = 0;
  std::string freeze_last_move_fn_;
  uint32_t freeze_last_move_ = 0, freeze_last_move_ch_ = 0, freeze_last_move_target_ = 0, freeze_last_move_lr_ = 0;
  uint32_t freeze_last_move_clock_ = 0;
  uint64_t freeze_last_move_ms_ = 0;
  uint32_t freeze_last_pair_a_ = 0, freeze_last_pair_b_ = 0, freeze_last_pair_x_ = 0, freeze_last_pair_y_ = 0;
  uint32_t freeze_last_pair_lr_ = 0, freeze_last_pair_clock_ = 0;
  uint64_t freeze_last_pair_ms_ = 0;
  bool freeze_last_pair_skipped_ = false;
  uint32_t freeze_last_skip_a_ = 0, freeze_last_skip_b_ = 0, freeze_last_skip_x_ = 0, freeze_last_skip_y_ = 0;
  uint32_t freeze_last_skip_lr_ = 0, freeze_last_skip_clock_ = 0, freeze_last_skip_com_a_ = 0;
  uint64_t freeze_last_skip_ms_ = 0;
  bool freeze_skip_logged_ = false;
  uint32_t freeze_skip_log_a_ = 0, freeze_skip_log_b_ = 0, freeze_skip_log_x_ = 0, freeze_skip_log_y_ = 0;
  uint64_t freeze_skip_log_ms_ = 0;
  uint32_t freeze_skip_suppressed_ = 0, freeze_skip_suppressed_total_ = 0;
  uint32_t freeze_episodes_ = 0, freeze_recovered_ = 0;
  // Session 166: the quiet tier - episodes past ten seconds that never reached the dump
  // line, the longest such silence, and the pose snapshot taken as the tier opened.
  uint32_t freeze_quiet_ = 0;
  uint64_t freeze_longest_silence_ms_ = 0;
  bool freeze_quiet_open_ = false;
  uint64_t freeze_quiet_ms_ = 0;
  FreezeCharState freeze_quiet_a_, freeze_quiet_b_;
  bool pending_ = false;
  uint32_t pending_a_ = 0, pending_d_ = 0;
  int prev_rt_ = 0;
  std::map<uint32_t, HolderInfo> holders_;
};

}  // namespace wwe2k14::reversal_probe
