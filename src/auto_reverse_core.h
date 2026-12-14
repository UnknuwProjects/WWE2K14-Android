// wwe2k14 - Auto Reverse: the site constants, the pair classification and the force guards.
// Pure: no SDK, no game. Host-tested by tools/reversal/auto_reverse_test.cpp.
// The hooks are src/auto_reverse.h; the one includer is src/situation_director.h.
//
// Addresses are codegen VAs (flat mapping: VA = image base + file offset). The hunt read them
// off the disc image through its PE section table, which is 0x4E00 too high for .text, so each
// address here is the hunt's address minus 0x4E00.
//
// What the phone traces proved, and what this file keeps:
//   The handler's call to the interaction test is the game's grapple reversal window, so a 0
//   there is flipped to 1 for a human reverser while AUTO REVERSE is on. The dispatcher's
//   grapple gate is flipped the same way, because CPU grapples on a passive player never
//   create a handler. The mirror block flips a 1 to 0 for a CPU reverser at the handler and
//   at the single-char counter site, and a classified CPU counter pair is skipped outright
//   in the pair assignment. The strike force is narrower: a validity-site 0 is flipped only
//   for the exact b=0, c=0 strike-routing shape (see StrikeValidityForce below).
#pragma once

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

namespace wwe2k14::auto_reverse {

inline std::string Hex(uint32_t v) {
  char buf[11];
  std::snprintf(buf, sizeof buf, "0x%08X", v);
  return buf;
}

// The handler's `bl sub_82655818` return address (flat). The handler only calls the test
// while its gate is open and its timer has passed the threshold, so the call itself is the
// reversal window; no trigger press is read (a human reversal never carries one).
inline constexpr uint32_t kHandlerSite = 0x825517B0u;
inline bool IsHandlerSite(uint32_t lr) { return lr == kHandlerSite; }
// The dispatcher's `bl sub_8254E608` return address (flat): the grapple reversal gate the
// dispatcher asks before assigning 362/772.
inline constexpr uint32_t kDispatcherGateSite = 0x826BE770u;
inline bool IsDispatcherGateSite(uint32_t lr) { return lr == kDispatcherGateSite; }
// The validity caller's `bl sub_82655818` return address (flat), inside the validity caller
// reached through the decider's validity phase.
inline constexpr uint32_t kValiditySite = 0x8267D350u;
inline bool IsValiditySite(uint32_t lr) { return lr == kValiditySite; }
// The single-char counter site's `bl sub_82655818` return address (flat). On a nonzero test
// it installs the 595/772 counter pair through the single-char setter, so a 1 flipped to 0
// for a CPU reverser takes its zero path and no counter is installed.
inline constexpr uint32_t kCounterSite = 0x825D5F30u;
inline bool IsCounterSite(uint32_t lr) { return lr == kCounterSite; }
// The match clock, frames since the bell; it resets to 0 at each bell, so a smaller clock
// than the last one seen marks a new match for the summary below.
inline constexpr uint32_t kMatchClock = 0x836F3928u;

// The line for a blocked CPU reversal: the handler form names the victim, the counter-site
// form names the site (its test is called with no victim). One grep finds both.
inline std::string BlockedText(uint32_t a, uint32_t d, uint32_t clock) {
  return "auto reverse blocked: a=" + Hex(a) + " (cpu) reverses d=" + Hex(d) + " clock " + std::to_string(clock);
}
inline std::string CounterBlockedText(uint32_t a, uint32_t clock) {
  return "auto reverse blocked: a=" + Hex(a) + " (cpu) site 0x825D5F30 clock " + std::to_string(clock);
}

// Case 3 (handler case 3) assigns a 79x move: 795/797/799/796+772, 798/772, 789/790, 785/786,
// 782/783. 793 is the single-move path, so it never appears in a pair assignment; it stays
// in the set because the classification was proven with it there.
inline bool IsCase3Move(uint32_t move) {
  switch (move) {
    case 782: case 783: case 785: case 786: case 789: case 790: case 793:
    case 795: case 796: case 797: case 798: case 799: return true;
    default: return false;
  }
}
inline bool IsCase3Pair(uint32_t move_x, uint32_t move_y) { return IsCase3Move(move_x) || IsCase3Move(move_y); }
inline bool IsReversalPair(uint32_t move_x, uint32_t move_y) { return move_x == 362 && move_y == 772; }

// The counter-pair families, from the X/772 census and the phone-proven members. Family A is
// reverser-first (the decider and the strike fragments): the first char is the reverser, so
// a CPU first char is a CPU counter. Family B is attacker-first (the handler path): the
// first char is the one being reversed, so a human first char means the reverser is CPU.
// A raw `com_a != 0 -> skip` guard would discard the forced user reversals (362/772 with a
// CPU first char), so the guard is per family. Never blocked: the lock/hold 772/772 and the
// normal grapple dispatcher pair 323/772. Any other X/772 pair is unclassified and passes
// through untouched; pairs whose second move is not 772 are not counter pairs at all.
// 208/523/524 join family A from phone data (reverser-first); 451 joins it as the same
// strike switch as 444/457, whose registers are never swapped per case. 172 and 560 stay
// unclassified: one sample each, and 560 appears in both directions with no reversal window.
enum class PairBlockFamily { kFamilyA, kFamilyB, kNever, kUnclassified, kNotCounter };
inline PairBlockFamily ClassifyPair(uint32_t move_x, uint32_t move_y) {
  if (move_y != 772) return PairBlockFamily::kNotCounter;
  if (move_x == 772 || move_x == 323) return PairBlockFamily::kNever;  // lock/hold; normal grapple dispatcher pair
  if (move_x == 595 || move_x == 596 || move_x == 207 || move_x == 444 || move_x == 451 || move_x == 457)
    return PairBlockFamily::kFamilyA;  // reverser-first: decider + strike fragments
  if (move_x == 208 || move_x == 523 || move_x == 524)
    return PairBlockFamily::kFamilyA;  // reverser-first, classified from phone data
  if (IsReversalPair(move_x, move_y) || IsCase3Pair(move_x, move_y))
    return PairBlockFamily::kFamilyB;  // attacker-first: handler path (362 + case-3 79x)
  return PairBlockFamily::kUnclassified;  // any other X/772: no decision
}
// Would the pair block skip this pair? Family A skips a CPU first char; family B skips a
// human first char (its reverser is CPU); never/unclassified never skip.
inline bool PairBlockWouldSkip(PairBlockFamily family, uint32_t com_a) {
  switch (family) {
    case PairBlockFamily::kFamilyA: return com_a != 0;
    case PairBlockFamily::kFamilyB: return com_a == 0;
    default: return false;
  }
}
// A counter pair that was actually skipped (AUTO REVERSE on, guard met): the original never
// ran, so no pair was assigned. The match clock makes repeated skips of the same pair (the
// game re-installing it) visible as such.
inline std::string PairBlockSkippedText(PairBlockFamily family, uint32_t move_x, uint32_t move_y, uint32_t a,
                                        uint32_t com_a, uint32_t caller, uint32_t move_a, uint32_t move_b,
                                        uint32_t clock) {
  std::string s = "pair block skipped: moves " + std::to_string(move_x) + "/" + std::to_string(move_y) +
                  " a=" + Hex(a) + " com_a=" + std::to_string(com_a);
  if (family == PairBlockFamily::kFamilyA) s += " family A";
  if (family == PairBlockFamily::kFamilyB) s += " family B";
  s += " caller " + Hex(caller) + " move_a=" + std::to_string(move_a) + " move_b=" + std::to_string(move_b);
  return s + " clock " + std::to_string(clock);
}

// The narrow strike force. A validity flip cannot drive the decider's counter/hold choice
// (the decider never reads the test result, and the pair is assigned before the validity
// phase runs), and this force does not claim to move the decider. What the phone log showed
// is narrower: at b=0, c=0 the validity result and the strike routing line up without
// exception, and a fresh trigger edge is what separates a human validity 1 from a 0. So the
// one shape flipped here is that strike-routing shape only: this caller, b=0, c=0, result 0,
// a human, d CPU, neither a referee role, AUTO REVERSE on, the kill switch on, and CPU
// PASSIVE off (its slots read as human, so a human reading cannot be trusted while it is
// on). Every other validity shape keeps the original result exactly, and the grapple paths
// are untouched. Roles 4/5/6/10 are the referee types (char+3720).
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

// The per-match counters behind the one summary line: grapple forces (handler + gate), pair
// skips and strike forces. The summary is logged at the next match boundary and only when a
// counter moved, so a match with AUTO REVERSE off (or unused) stays silent. All methods lock
// internally (the hooks share this state); the host test drives one single-threaded.
struct Session {
  void NoteForced() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++forced_;
  }
  void NoteSkipped() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++skipped_;
  }
  void NoteStrikeForced() {
    const std::lock_guard<std::mutex> lock(mutex_);
    ++strike_forced_;
  }
  // Call with the match clock before a feature decision. When the clock shows a new match,
  // returns the previous match's summary line ("" when nothing was counted) and resets the
  // counters. A clock of 0 (before the bell) is ignored: it must not mask the boundary the
  // next call reveals.
  std::string CheckBoundary(uint32_t clock) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (clock == 0) return "";
    if (last_clock_ > 0 && clock < last_clock_) {
      std::string summary = SummaryLocked();
      forced_ = skipped_ = strike_forced_ = 0;
      last_clock_ = clock;
      return summary;
    }
    last_clock_ = clock;
    return "";
  }
  std::string Summary() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return SummaryLocked();
  }
  uint32_t forced() const { return forced_; }
  uint32_t skipped() const { return skipped_; }
  uint32_t strike_forced() const { return strike_forced_; }

 private:
  std::string SummaryLocked() const {
    if (forced_ == 0 && skipped_ == 0 && strike_forced_ == 0) return "";
    return "auto reverse match summary: forced " + std::to_string(forced_) + ", skipped " +
           std::to_string(skipped_) + ", strike-forced " + std::to_string(strike_forced_);
  }
  mutable std::mutex mutex_;
  uint32_t forced_ = 0, skipped_ = 0, strike_forced_ = 0;
  uint32_t last_clock_ = 0;
};

}  // namespace wwe2k14::auto_reverse
