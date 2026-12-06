// wwe2k14 - the reversal probe's core (the Auto Reverse hunt): the constants, the filters and the log lines for the probe that
// names the game's reversal decision from a phone match. Pure: no SDK, no game. Host-tested by tools/reversal/reversal_probe_test.cpp.
// The hooks are src/reversal_probe.h; the one includer is src/situation_director.h.
//
// What the static hunt proved, from the disc XEX (default.xex, title 545408B2, disassembled locally — the XEX decrypts with the
// retail key, session key at security-info +0x150, basic-block decompression; see work/auto-reverse-report.md for the method):
//   REVERSAL MOVE  1250 (0x4E2): the move the game starts for a reversal. Started by sub_8253BEC8 (the move in r5) and by
//                   sub_8253BE40 (the move in r5, a variant byte in r6). Both are the game's general "start a move" entries, so the
//                   probe only logs when the move is 1250.
//   EXECUTOR        the follow-up executor, func 0x82602DE0, starts move 1250 at two sites (0x82604A08 and 0x82604B40) when the
//                   interaction test sub_8265A618 returns nonzero (bl at 0x826049E0 and 0x82604B18, so the return addresses the
//                   probe watches are 0x826049E4 and 0x82604B1C). sub_8265A618 has 47 direct callers; the probe only logs its two
//                   executor calls, so an ordinary match stays quiet.
//   STATE MATCH     sub_825DB0C0 (one caller: sub_8265A618) matches two structs: [B+0x4C4] must equal [A+0x28] and [A+0x24] must
//                   equal the act at [[A+0x20]+0x1C]. On a match it writes a 30-frame timer to [A+0x38] and a mode byte (1, 2 or 3)
//                   to [B+0xA1B], and returns 1 or 2; otherwise 0. The probe logs only a match (a nonzero return).
//   NOT THE TARGET  sub_82554150 (named once in src/omg_wish_core.h:141) is a find-the-nearest-opponent helper: it scans the 9-slot
//                   character table (0x836F38D0) for an opponent in the same place (char+70) within range and writes a value 1..6 to
//                   [char+0x92F]; it reads no button and decides no reversal. sub_825FCEB8 (the OMG hook's test) sets the candidate's
//                   reversed flag [cand+0x28] = 1 at +0x3B4, but only in the ring-break follow-up's pass, not in a normal reversal.
// What the phone trace must answer: when a reversal fires, which of these sites runs, with which characters, and which state-match
// fields hold — that names the function the Auto Reverse cheat hooks. The exact procedure is work/auto-reverse-report.md.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace wwe2k14::reversal_probe {

// The reversal move (0x4E2), as read at every site that starts or tests it (0x824382C0, 0x82535B78, 0x82535CB4, 0x8253A59C,
// 0x8269107C, 0x825593B4, 0x825593EC, 0x82602000, 0x82604A08, 0x82604B40, 0x826BEE2C).
inline constexpr uint32_t kReversalMove = 1250;
// The executor's two reversal sites (func 0x82602DE0): the return addresses after its two `bl sub_8265A618`.
inline constexpr uint32_t kExecutorSite1 = 0x826049E4u;  // bl at 0x826049E0, move 1250 started at 0x82604A08
inline constexpr uint32_t kExecutorSite2 = 0x82604B1Cu;  // bl at 0x82604B18, move 1250 started at 0x82604B40
// The state match's fields (sub_825DB0C0): A is r3, B is r4.
inline constexpr uint32_t kStateA28Off = 0x28;    // [A+0x28] must equal [B+0x4C4]
inline constexpr uint32_t kStateA24Off = 0x24;    // [A+0x24] must equal the act at [[A+0x20]+0x1C]
inline constexpr uint32_t kStateB4C4Off = 0x4C4;  // [B+0x4C4]
inline constexpr uint32_t kStateTimerOff = 0x38;  // [A+0x38] = 30 on a match (0x1E)
inline constexpr uint32_t kStateModeOff = 0xA1B;  // [B+0xA1B] = 1, 2 or 3 on a match
inline constexpr uint32_t kStateTimer = 30;       // the match's timer value (0x1E)

inline std::string Hex(uint32_t v) {
  char buf[11];
  std::snprintf(buf, sizeof buf, "0x%08X", v);
  return buf;
}

// Only the executor's two reversal calls are logged: sub_8265A618 has 47 direct callers, and the rest are other interactions.
inline bool IsExecutorReversalSite(uint32_t lr) { return lr == kExecutorSite1 || lr == kExecutorSite2; }
// Only move 1250 is logged: sub_8253BEC8 / sub_8253BE40 start every move, and 1250 is the reversal.
inline bool IsReversalMove(uint32_t move) { return move == kReversalMove; }
// Only a match is logged: sub_825DB0C0 returns 0 when the two structs do not line up.
inline bool IsStateMatch(uint32_t result) { return result != 0; }

// The executor's test at a reversal site: a..e are the call's r3..r7, result is r3 after the original.
inline std::string ExecutorSiteText(uint32_t lr, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t result) {
  return "8265A618 from executor " + Hex(lr) + ": a=" + Hex(a) + " b=" + Hex(b) + " c=" + Hex(c) + " d=" + Hex(d) + " e=" + Hex(e) +
         " -> " + std::to_string(result);
}
// A reversal move started: fn is "8253BEC8" or "8253BE40", ch is r3, target is r4, variant is r6 (8253BE40 only, else 0).
inline std::string MoveStartText(const char* fn, uint32_t ch, uint32_t target, uint32_t variant, uint32_t lr) {
  return std::string("move 1250 started by ") + fn + ": char " + Hex(ch) + " target " + Hex(target) + " variant " + Hex(variant) +
         " caller " + Hex(lr);
}
// The state match: a28 / a24 / b4c4 are the compared fields, timer is [A+0x38] and mode is [B+0xA1B] after the original.
inline std::string StateMatchText(uint32_t a, uint32_t b, uint32_t a28, uint32_t a24, uint32_t b4c4, uint32_t result, uint32_t timer,
                                  uint32_t mode) {
  return "825DB0C0 match: A " + Hex(a) + " A+28 " + Hex(a28) + " A+24 " + Hex(a24) + " B " + Hex(b) + " B+4C4 " + Hex(b4c4) +
         " -> " + std::to_string(result) + " (timer " + std::to_string(timer) + ", mode " + std::to_string(mode) + ")";
}

}  // namespace wwe2k14::reversal_probe
