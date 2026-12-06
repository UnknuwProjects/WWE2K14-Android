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
  // the constants are codegen VAs (flat mapping: VA = image base + file offset) — the hunt read them off the disc XEX
  // (default.xex, title 545408B2) through its PE section table, which is 0x4E00 too high for .text, so each constant here
  // is the hunt's address minus 0x4E00 (work/v067-readdress-report.md)
  Check(kReversalMove == 1250, "the reversal move is 1250 (0x4E2)");
  Check(kExecutorSite1 == 0x825FFBE4u && kExecutorSite2 == 0x825FFD1Cu,
        "the executor's two return addresses (bl sub_82655818 at 0x825FFBE0 and 0x825FFD18, entry 0x825FBFD8)");

  // the filters: only the reversal's own sites are logged, nothing else
  Check(IsExecutorReversalSite(0x825FFBE4u) && IsExecutorReversalSite(0x825FFD1Cu), "both executor sites pass");
  Check(!IsExecutorReversalSite(0x825FFBE0u) && !IsExecutorReversalSite(0x825FFD18u) && !IsExecutorReversalSite(0x82600928u),
        "the bl itself, and another sub_82655818 caller (the chooser, 0x82600928), do not pass");
  Check(IsReversalMove(1250) && !IsReversalMove(1251) && !IsReversalMove(0) && !IsReversalMove(2101),
        "only move 1250 passes (not 1251, not 0, not the ring-break act 2101)");

  // the log lines: exact text, so a phone log can be matched by eye
  const std::string site = ExecutorSiteText(0x825FFBE4u, 0x10000000u, 0x20000000u, 0x3u, 0x4u, 0x5u, 1);
  Check(site == "82655818 from executor 0x825FFBE4: a=0x10000000 b=0x20000000 c=0x00000003 d=0x00000004 e=0x00000005 -> 1",
        "the executor-site line");
  Check(Has(ExecutorSiteText(0x825FFD1Cu, 0, 0, 0, 0, 0, 0), "0x825FFD1C") && Has(ExecutorSiteText(0x825FFD1Cu, 0, 0, 0, 0, 0, 0), "-> 0"),
        "the second site's line names it and shows a 0 result");
  const std::string start = MoveStartText("82537040", 0x10000000u, 0x20000000u, 0x7u, 0x825FFC2Cu);
  Check(start == "move 1250 started by 82537040: char 0x10000000 target 0x20000000 variant 0x00000007 caller 0x825FFC2C",
        "the move-start line (82537040, with the variant byte)");
  Check(Has(MoveStartText("825370C8", 0x10000000u, 0x20000000u, 0, 0x826BA078u), "started by 825370C8") &&
            Has(MoveStartText("825370C8", 0x10000000u, 0x20000000u, 0, 0x826BA078u), "variant 0x00000000"),
        "the 825370C8 line names it and shows variant 0");

  // the widened probe (round 4): first-seen notes for every test site and every move, so one phone match shows what
  // runs at all (the hunt's executor model did not fire: work/reversal-probe-dead-report.md). A site or a move is
  // noted once; the same site through the other entry, or the same move with another value, is a new note.
  Check(NoteTestSite(0x82600928u) && !NoteTestSite(0x82600928u) && NoteTestSite(0x825FFBE4u),
        "a test site is noted once (the executor site included)");
  Check(NoteMoveStart("82537040", 2101) && !NoteMoveStart("82537040", 2101) && NoteMoveStart("825370C8", 2101) &&
            NoteMoveStart("82537040", 1250),
        "a move start is noted once per (entry, move)");
  const std::string first_site = TestSiteFirstSeenText(0x82600928u, 0x10000000u, 0x20000000u, 0x3u, 0x4u, 0x5u, 0);
  Check(first_site == "82655818 first seen from 0x82600928: a=0x10000000 b=0x20000000 c=0x00000003 d=0x00000004 e=0x00000005 -> 0",
        "the test-site first-seen line");
  const std::string first_move = MoveFirstSeenText("825370C8", 2101, 0x10000000u, 0x20000000u, 0, 0x826BA078u);
  Check(first_move == "move 2101 first seen by 825370C8: char 0x10000000 target 0x20000000 variant 0x00000000 caller 0x826BA078",
        "the move first-seen line");

  // the refined probe (round 5): every nonzero test return, and every paired-move assignment (work/auto-reverse-round2-report.md).
  // The nonzero site is 0x825517B0 (the return address after the bl at 0x825517AC); the pair-assign caller is 0x825517F8
  // (the return address after the bl to sub_824EEAB8 at 0x825517F4, in the same site's nonzero path).
  const std::string nonzero = NonzeroTestText(0x825517B0u, 0x10000000u, 0x20000000u, 0x3u, 0x4u, 0x5u, 1);
  Check(nonzero == "82655818 NONZERO from 0x825517B0: a=0x10000000 b=0x20000000 c=0x00000003 d=0x00000004 e=0x00000005 -> 1",
        "the nonzero test-return line");
  Check(Has(NonzeroTestText(0x825541A8u, 0, 0, 0, 0, 0, 2), "0x825541A8") && Has(NonzeroTestText(0x825541A8u, 0, 0, 0, 0, 0, 2), "-> 2"),
        "the nonzero line names the site and shows a 2 result");
  const std::string pair = PairAssignText(0x10000000u, 0x20000000u, 362, 772, 0x825517F8u);
  Check(pair == "pair assign 824EEAB8: a=0x10000000 b=0x20000000 moves 362/772 caller 0x825517F8",
        "the paired-move assignment line (moves 362/772, the leading reversal candidate)");
  Check(Has(PairAssignText(0x10000000u, 0x20000000u, 332, 333, 0x82554134u), "moves 332/333") &&
            Has(PairAssignText(0x10000000u, 0x20000000u, 332, 333, 0x82554134u), "caller 0x82554134"),
        "the pair line shows another pair and its caller");

  std::printf("%d passed, %d failed\n", passes, fails);
  return fails == 0 ? 0 : 1;
}
