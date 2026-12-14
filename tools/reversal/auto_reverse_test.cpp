// The unit of src/auto_reverse_core.h (pure: no SDK, no game).
// Built and run by tools/reversal/auto_reverse_selftest.py.
#include <cstdint>
#include <cstdio>
#include <string>

#include "auto_reverse_core.h"

using namespace wwe2k14::auto_reverse;

static int fails = 0, passes = 0;
static void Check(bool ok, const std::string& what) {
  (ok ? passes : fails)++;
  if (!ok) std::printf("FAIL: %s\n", what.c_str());
}

static bool Has(const std::string& t, const char* s) { return t.find(s) != std::string::npos; }

int main() {
  // The site constants are codegen VAs (flat mapping); each filter passes its own site only.
  Check(kHandlerSite == 0x825517B0u && IsHandlerSite(0x825517B0u) && !IsHandlerSite(0x8267D350u) &&
            !IsHandlerSite(0x825D5F30u),
        "only the handler site is a handler site");
  Check(kDispatcherGateSite == 0x826BE770u && IsDispatcherGateSite(0x826BE770u) &&
            !IsDispatcherGateSite(0x825517B0u),
        "only the dispatcher gate site is a dispatcher gate site");
  Check(kValiditySite == 0x8267D350u && IsValiditySite(0x8267D350u) && !IsValiditySite(0x825517B0u),
        "only the validity site is a validity site");
  Check(kCounterSite == 0x825D5F30u && IsCounterSite(0x825D5F30u) && !IsCounterSite(0x825517B0u) &&
            !IsCounterSite(0x8267D350u),
        "only the counter site is a counter site");
  Check(kMatchClock == 0x836F3928u, "the match clock address");

  // The blocked lines, exact text.
  Check(BlockedText(0x45577710u, 0x456BAF10u, 3810) ==
            "auto reverse blocked: a=0x45577710 (cpu) reverses d=0x456BAF10 clock 3810",
        "the handler blocked line");
  Check(CounterBlockedText(0x45577710u, 3810) ==
            "auto reverse blocked: a=0x45577710 (cpu) site 0x825D5F30 clock 3810",
        "the counter-site blocked line");

  // The pair classification: family A reverser-first, family B attacker-first, the
  // never-blocked pairs, unclassified X/772, and non-counter pairs.
  Check(ClassifyPair(595, 772) == PairBlockFamily::kFamilyA && ClassifyPair(596, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(207, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(444, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(451, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(457, 772) == PairBlockFamily::kFamilyA,
        "the decider and strike-fragment pairs are family A");
  Check(ClassifyPair(208, 772) == PairBlockFamily::kFamilyA && ClassifyPair(523, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(524, 772) == PairBlockFamily::kFamilyA,
        "208/523/524 are family A (phone-proven reverser-first)");
  Check(ClassifyPair(362, 772) == PairBlockFamily::kFamilyB && ClassifyPair(795, 772) == PairBlockFamily::kFamilyB &&
            ClassifyPair(782, 772) == PairBlockFamily::kFamilyB &&
            ClassifyPair(789, 772) == PairBlockFamily::kFamilyB,
        "362/772 and the case-3 79x pairs are family B");
  Check(ClassifyPair(772, 772) == PairBlockFamily::kNever && ClassifyPair(323, 772) == PairBlockFamily::kNever,
        "the lock/hold and the grapple dispatcher pair are never blocked");
  Check(ClassifyPair(172, 772) == PairBlockFamily::kUnclassified &&
            ClassifyPair(560, 772) == PairBlockFamily::kUnclassified,
        "172 and 560 stay unclassified");
  Check(ClassifyPair(595, 771) == PairBlockFamily::kNotCounter &&
            ClassifyPair(362, 362) == PairBlockFamily::kNotCounter,
        "a pair whose second move is not 772 is not a counter pair");
  Check(IsCase3Move(782) && IsCase3Move(799) && !IsCase3Move(362) && !IsCase3Move(781),
        "the case-3 move set");
  Check(IsReversalPair(362, 772) && !IsReversalPair(772, 362), "the reversal pair is 362/772 in that order");

  // The per-family skip decision: A skips CPU, B skips human, the rest never skip. The
  // forced user reversal shape (362/772, CPU first char) is kept.
  Check(PairBlockWouldSkip(PairBlockFamily::kFamilyA, 1) && !PairBlockWouldSkip(PairBlockFamily::kFamilyA, 0),
        "family A skips a CPU first char only");
  Check(PairBlockWouldSkip(PairBlockFamily::kFamilyB, 0) && !PairBlockWouldSkip(PairBlockFamily::kFamilyB, 1),
        "family B skips a human first char only");
  Check(!PairBlockWouldSkip(PairBlockFamily::kNever, 0) && !PairBlockWouldSkip(PairBlockFamily::kNever, 1) &&
            !PairBlockWouldSkip(PairBlockFamily::kUnclassified, 0) &&
            !PairBlockWouldSkip(PairBlockFamily::kUnclassified, 1) &&
            !PairBlockWouldSkip(PairBlockFamily::kNotCounter, 0),
        "never, unclassified and non-counter pairs never skip");
  Check(!PairBlockWouldSkip(ClassifyPair(362, 772), 1), "the forced user reversal (362/772, CPU first) is kept");
  Check(PairBlockSkippedText(PairBlockFamily::kFamilyA, 595, 772, 0x45577710u, 1, 0x8268C514u, 809, 42071, 3810) ==
            "pair block skipped: moves 595/772 a=0x45577710 com_a=1 family A caller 0x8268C514 move_a=809 "
            "move_b=42071 clock 3810",
        "the skipped line (family A)");
  Check(Has(PairBlockSkippedText(PairBlockFamily::kFamilyB, 362, 772, 0x456BAF10u, 0, 0x825517F8u, 100, 100, 200),
            "family B"),
        "the skipped line names family B");

  // The narrow strike force: the exact shape passes, every single deviation fails.
  StrikeValidityForceInputs in;
  in.lr = kValiditySite;
  in.b = 0;
  in.c = 0;
  in.result = 0;
  in.com_a = 0;  // human reverser
  in.com_d = 1;  // CPU attacker
  in.role_a = 0;
  in.role_d = 0;
  in.auto_reverse = true;
  in.kill_switch = true;
  in.cpu_passive = false;
  Check(StrikeValidityForce(in), "the exact b=0 c=0 strike shape forces");
  {
    StrikeValidityForceInputs v = in;
    v.lr = kHandlerSite;
    Check(!StrikeValidityForce(v), "another caller never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.b = 1;
    Check(!StrikeValidityForce(v), "b nonzero never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.c = 1;
    Check(!StrikeValidityForce(v), "c nonzero never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.result = 1;
    Check(!StrikeValidityForce(v), "a natural 1 is left alone");
  }
  {
    StrikeValidityForceInputs v = in;
    v.com_a = 1;
    Check(!StrikeValidityForce(v), "a CPU reverser never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.com_a = 0xFFFFFFFFu;
    Check(!StrikeValidityForce(v), "an unreadable reverser never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.com_d = 0;
    Check(!StrikeValidityForce(v), "a human attacker never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.com_d = 0xFFFFFFFFu;
    Check(!StrikeValidityForce(v), "an unreadable attacker never forces");
  }
  for (uint32_t role : {4u, 5u, 6u, 10u}) {
    StrikeValidityForceInputs v = in;
    v.role_a = role;
    Check(!StrikeValidityForce(v), "a referee reverser never forces");
    v = in;
    v.role_d = role;
    Check(!StrikeValidityForce(v), "a referee attacker never forces");
  }
  Check(IsRefereeRole(4) && IsRefereeRole(5) && IsRefereeRole(6) && IsRefereeRole(10) && !IsRefereeRole(0) &&
            !IsRefereeRole(3),
        "the referee role set");
  Check(kCharRoleOff == 3720, "the role field offset");
  {
    StrikeValidityForceInputs v = in;
    v.auto_reverse = false;
    Check(!StrikeValidityForce(v), "AUTO REVERSE off never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.kill_switch = false;
    Check(!StrikeValidityForce(v), "the kill switch off never forces");
  }
  {
    StrikeValidityForceInputs v = in;
    v.cpu_passive = true;
    Check(!StrikeValidityForce(v), "CPU PASSIVE on never forces");
  }
  Check(StrikeValidityForcedText(0x456BAF10u, 50480, 0x45577710u, 20600, 11583) ==
            "auto reverse strike forced: a=0x456BAF10 (human) reverses d=0x45577710 a_move=50480 d_move=20600 "
            "clock 11583",
        "the strike forced line");

  // The match summary: silent when nothing fired, one line at the boundary otherwise, and
  // the counters reset for the new match. A clock of 0 is not a boundary.
  {
    Session s;
    Check(s.CheckBoundary(0).empty() && s.CheckBoundary(100).empty(), "no boundary before or at the first clock");
    Check(s.Summary().empty(), "a match with nothing counted has no summary");
    Check(s.CheckBoundary(50).empty(), "a silent match stays silent at the boundary");
    s.NoteForced();
    s.NoteForced();
    s.NoteSkipped();
    s.NoteStrikeForced();
    Check(s.forced() == 2 && s.skipped() == 1 && s.strike_forced() == 1, "the counters count");
    Check(s.Summary() == "auto reverse match summary: forced 2, skipped 1, strike-forced 1", "the summary line");
    Check(s.CheckBoundary(3000).empty(), "the clock advancing inside the match is not a boundary");
    Check(s.CheckBoundary(200) == "auto reverse match summary: forced 2, skipped 1, strike-forced 1",
          "the boundary returns the previous match's summary");
    Check(s.forced() == 0 && s.skipped() == 0 && s.strike_forced() == 0 && s.Summary().empty(),
          "the counters reset for the new match");
    Check(s.CheckBoundary(0).empty() && s.CheckBoundary(250).empty(),
          "a clock of 0 does not mask the next boundary");
  }

  std::printf("auto_reverse_test: %d passed, %d failed\n", passes, fails);
  return fails == 0 ? 0 : 1;
}
