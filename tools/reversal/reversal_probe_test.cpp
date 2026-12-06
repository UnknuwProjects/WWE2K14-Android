// The unit of src/reversal_probe_core.h (pure: no SDK, no game). Built and run by tools/reversal/reversal_probe_selftest.py.
#include <cstdint>
#include <cstdio>
#include <string>

#include "reversal_probe_core.h"

using namespace wwe2k14::reversal_probe;

static int fails = 0, passes = 0;
static void Check(bool ok, const std::string& what) {
  (ok ? passes : fails)++;
  if (!ok) std::printf("FAIL: %s\n", what.c_str());
}

static bool Has(const std::string& t, const char* s) { return t.find(s) != std::string::npos; }

int main() {
  // the constants as read from the disc XEX (default.xex, title 545408B2)
  Check(kReversalMove == 1250, "the reversal move is 1250 (0x4E2)");
  Check(kExecutorSite1 == 0x826049E4u && kExecutorSite2 == 0x82604B1Cu,
        "the executor's two return addresses (bl sub_8265A618 at 0x826049E0 and 0x82604B18, func 0x82602DE0)");
  Check(kStateA28Off == 0x28 && kStateA24Off == 0x24 && kStateB4C4Off == 0x4C4 && kStateTimerOff == 0x38 && kStateModeOff == 0xA1B,
        "the state match's fields (sub_825DB0C0: [B+0x4C4] == [A+0x28], [A+0x24] == the act, timer [A+0x38], mode [B+0xA1B])");
  Check(kStateTimer == 30, "the match's timer value is 30 (0x1E)");

  // the filters: only the reversal's own sites are logged, nothing else
  Check(IsExecutorReversalSite(0x826049E4u) && IsExecutorReversalSite(0x82604B1Cu), "both executor sites pass");
  Check(!IsExecutorReversalSite(0x826049E0u) && !IsExecutorReversalSite(0x82604B18u) && !IsExecutorReversalSite(0x82605728u),
        "the bl itself, and another sub_8265A618 caller (the chooser, 0x82605728), do not pass");
  Check(IsReversalMove(1250) && !IsReversalMove(1251) && !IsReversalMove(0) && !IsReversalMove(2101),
        "only move 1250 passes (not 1251, not 0, not the ring-break act 2101)");
  Check(IsStateMatch(1) && IsStateMatch(2) && !IsStateMatch(0), "a nonzero state-match result passes, 0 does not");

  // the log lines: exact text, so a phone log can be matched by eye
  const std::string site = ExecutorSiteText(0x826049E4u, 0x10000000u, 0x20000000u, 0x3u, 0x4u, 0x5u, 1);
  Check(site == "8265A618 from executor 0x826049E4: a=0x10000000 b=0x20000000 c=0x00000003 d=0x00000004 e=0x00000005 -> 1",
        "the executor-site line");
  Check(Has(ExecutorSiteText(0x82604B1Cu, 0, 0, 0, 0, 0, 0), "0x82604B1C") && Has(ExecutorSiteText(0x82604B1Cu, 0, 0, 0, 0, 0, 0), "-> 0"),
        "the second site's line names it and shows a 0 result");
  const std::string start = MoveStartText("8253BE40", 0x10000000u, 0x20000000u, 0x7u, 0x82604A2Cu);
  Check(start == "move 1250 started by 8253BE40: char 0x10000000 target 0x20000000 variant 0x00000007 caller 0x82604A2C",
        "the move-start line (8253BE40, with the variant byte)");
  Check(Has(MoveStartText("8253BEC8", 0x10000000u, 0x20000000u, 0, 0x826BEE78u), "started by 8253BEC8") &&
            Has(MoveStartText("8253BEC8", 0x10000000u, 0x20000000u, 0, 0x826BEE78u), "variant 0x00000000"),
        "the 8253BEC8 line names it and shows variant 0");
  const std::string match = StateMatchText(0x10000000u, 0x20000000u, 0x7u, 0x8u, 0x7u, 1, 30, 2);
  Check(match == "825DB0C0 match: A 0x10000000 A+28 0x00000007 A+24 0x00000008 B 0x20000000 B+4C4 0x00000007 -> 1 (timer 30, mode 2)",
        "the state-match line (the compared fields equal, timer 30, mode 2)");
  Check(Has(StateMatchText(0x10000000u, 0x20000000u, 0, 0, 0, 2, 30, 1), "-> 2") &&
            Has(StateMatchText(0x10000000u, 0x20000000u, 0, 0, 0, 2, 30, 1), "mode 1"),
        "a result-2 match shows 2 and mode 1");

  std::printf("%d passed, %d failed\n", passes, fails);
  return fails == 0 ? 0 : 1;
}
