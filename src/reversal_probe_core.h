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
#pragma once

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <set>
#include <string>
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
// A paired-move assignment: sub_824EEAB8 assigns a move to each of two wrestlers (the move in r5 to the first, the
// move in r6 to the second). Logged on every hit (round 5): the two wrestlers, the two moves, and the caller.
inline std::string PairAssignText(uint32_t a, uint32_t b, uint32_t move_x, uint32_t move_y, uint32_t lr) {
  return "pair assign 824EEAB8: a=" + Hex(a) + " b=" + Hex(b) + " moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
         " caller " + Hex(lr);
}

}  // namespace wwe2k14::reversal_probe
