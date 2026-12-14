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

  // Session 118 (the pre-build Auto Reverse probe): the handler site, the case-3 moves, the per-call line,
  // the holder line, and the session (correlation + per-match summary).
  Check(IsHandlerSite(0x825517B0u) && !IsHandlerSite(0x825541A8u) && !IsHandlerSite(0x8267D350u),
        "only the handler site (0x825517B0) is a handler site");
  Check(kHandlerPairSite == 0x82551894u, "the handler pair-assign site is 0x82551894 (case 0/4/5)");
  Check(IsCase3Move(782) && IsCase3Move(783) && IsCase3Move(785) && IsCase3Move(786) && IsCase3Move(789) &&
            IsCase3Move(790) && IsCase3Move(793) && IsCase3Move(795) && IsCase3Move(796) && IsCase3Move(797) &&
            IsCase3Move(798) && IsCase3Move(799),
        "every 79x move of case 3 passes (782..799 as listed in analysis 2.3)");
  Check(!IsCase3Move(362) && !IsCase3Move(772) && !IsCase3Move(781) && !IsCase3Move(784) && !IsCase3Move(800) &&
            !IsCase3Move(323) && !IsCase3Move(815),
        "no other move passes (not 362/772, not the gaps 781/784/800, not 323/815)");
  Check(IsCase3Pair(795, 772) && IsCase3Pair(782, 783) && !IsCase3Pair(362, 772) && !IsCase3Pair(323, 772) &&
            !IsCase3Pair(772, 772),
        "a case-3 pair passes, a reversal / grapple / lock pair does not");
  Check(IsReversalPair(362, 772) && !IsReversalPair(772, 362) && !IsReversalPair(362, 771),
        "only 362/772 is the reversal pair");
  Check(IsLockPair(772, 772) && !IsLockPair(362, 772), "only 772/772 is the lock step");

  const HandlerEvent ev{0x456BAF10u, 0x45577710u, 1, 0, 0, 0, 1, 0x00, true, 0, 0x1234u, 0x5678u, 3804};
  Check(HandlerCallText(ev) == "82655818 handler from 0x825517B0: a=0x456BAF10 d=0x45577710 b=1 -> 0 rt=0 com_a=0 "
                               "com_d=1 p24=0x00 d28=0x00000000 a4c4=0x00001234 d4c4=0x00005678 clk=3804",
        "the handler per-call line (return 0, RT 0, human a, CPU d)");
  HandlerEvent ev_rt = ev;
  ev_rt.result = 1;
  ev_rt.rt = 255;
  ev_rt.p24_ok = false;
  Check(Has(HandlerCallText(ev_rt), "-> 1 rt=255") && Has(HandlerCallText(ev_rt), "p24=xx"),
        "the handler line shows a nonzero result, RT 255, and an unreadable p24 as xx");
  HandlerEvent ev_nopad = ev;
  ev_nopad.rt = -1;
  Check(Has(HandlerCallText(ev_nopad), "rt=-1"), "the handler line shows rt=-1 when there is no pad");
  const HolderInfo holder_ok{0x12345678u, 839, 0x87654321u, true};
  Check(HolderText(0x456BAF10u, holder_ok) == "reversal probe char 0x456BAF10: holder 0x12345678 count 839 base 0x87654321",
        "the holder line (count/base for Q8)");
  Check(HolderText(0x456BAF10u, HolderInfo{}) == "reversal probe char 0x456BAF10: holder unreadable",
        "the holder line says unreadable when the chain breaks");

  // the session: one match, two handler calls (one nonzero with RT), two chars, lock step then 362/772.
  ProbeSession s;
  Check(Has(s.Announce(), "S119") && s.Announce().empty(), "the liveness header fires once");
  Check(s.CheckBoundary(0).empty(), "a clock of 0 (before the bell) is ignored, not a boundary");
  Check(s.CheckBoundary(100).empty(), "the first clock of the match is not a boundary");
  const HandlerEvent c1{0x456BAF10u, 0x45577710u, 1, 0, 0, 0, 1, 0x00, true, 0, 0, 0, 3804};
  const HandlerEvent c2{0x45577710u, 0x456BAF10u, 1, 1, 255, 1, 0, 0x00, true, 0, 0, 0, 3810};
  Check(Has(s.HandlerCall(c1), "-> 0 rt=0") && Has(s.HandlerCall(c2), "-> 1 rt=255"),
        "the session logs both handler calls (return 0, then nonzero with RT)");
  Check(Has(s.Holder(0x456BAF10u, HolderInfo{0x33333333u, 839, 0x44444444u, true}), "holder 0x33333333") &&
            s.Holder(0x456BAF10u, HolderInfo{0x33333333u, 839, 0x44444444u, true}).empty() &&
            Has(s.Holder(0x45577710u, HolderInfo{0x11111111u, 839, 0x22222222u, true}), "holder 0x11111111"),
        "each char's holder is logged once per match");
  Check(s.PairAssign(772, 772, 0x8254E7A0u).empty(), "the nested lock step does not consume the pending NONZERO");
  const std::string outcome = s.PairAssign(362, 772, 0x82551894u);
  Check(outcome == "82655818 handler outcome 362/772 (case 0/4/5) caller 0x82551894 for NONZERO a=0x45577710 d=0x456BAF10",
        "the pending NONZERO is consumed by the 362/772 pair after the lock step");
  Check(s.calls() == 2 && s.nonzero() == 1 && s.rt_presses() == 1 && s.out_362() == 1 && s.out_79x() == 0 &&
            s.out_other() == 0 && s.out_none() == 0,
        "the session counters after the reversal (2 calls, 1 nonzero, 1 RT press, 1 outcome 362/772)");
  Check(s.CheckBoundary(3810).empty(), "the clock advances within the match (last handler clock)");
  const std::string summary = s.CheckBoundary(200);
  Check(Has(summary, "reversal probe match summary:") &&
            Has(summary, "handler calls 2, nonzero 1, rt>0 1, rt presses 1") &&
            Has(summary, "rt presses 1, forced 0, outcomes 362/772 1") &&
            Has(summary, "outcomes 362/772 1, case3 0, other 0, none 0") &&
            Has(summary, "0x45577710 holder 0x11111111 count 839 base 0x22222222") &&
            Has(summary, "0x456BAF10 holder 0x33333333 count 839 base 0x44444444"),
        "the boundary flushes the previous match's summary (counters + both holders)");
  Check(s.calls() == 0 && s.CheckBoundary(300).empty(), "the counters reset for the new match");

  // Session 119 (Auto Reverse, the force): a forced call is a NONZERO with rt=0 (no press — that is the point
  // of the force) and a human reverser (com_a=0); the line marks it forced=1, the session counts it, and the
  // pair after it is the outcome like any other NONZERO. Session 134: the reverser is a (test r3), not d —
  // the fixture below used to read a=Taker/d=Cena with com_d=0, the exact shape of the beta.4–beta.9 bug
  // (the force helped the CPU); it now reads a=Cena/d=Taker with com_a=0.
  const HandlerEvent f1{0x456BAF10u, 0x45577710u, 1, 1, 0, 0, 1, 0x00, true, 0, 0, 0, 3810, true};
  Check(Has(HandlerCallText(f1), "-> 1 rt=0") && Has(HandlerCallText(f1), "com_a=0") &&
            Has(HandlerCallText(f1), "forced=1"),
        "the forced handler line (nonzero, no RT, human reverser, forced=1)");
  Check(!Has(HandlerCallText(ev), "forced="), "an unforced line carries no forced marker (S118 lines unchanged)");
  ProbeSession sf;
  sf.Announce();
  sf.CheckBoundary(100);
  Check(Has(sf.HandlerCall(f1), "forced=1"), "the forced session: the NONZERO is logged as forced");
  Check(sf.forced() == 1 && sf.nonzero() == 1 && sf.rt_presses() == 0,
        "the forced counters (1 forced, 1 nonzero, 0 RT presses)");
  Check(sf.PairAssign(362, 772, 0x82551894u) ==
            "82655818 handler outcome 362/772 (case 0/4/5) caller 0x82551894 for NONZERO a=0x456BAF10 d=0x45577710",
        "the forced NONZERO is consumed by the 362/772 pair after it");
  Check(sf.out_362() == 1 && Has(sf.Summary(), "forced 1, outcomes 362/772 1"),
        "the summary counts the forced reversal (forced 1, outcomes 362/772 1)");
  ProbeSession sf2;
  sf2.Announce();
  sf2.CheckBoundary(100);
  sf2.HandlerCall(f1);               // clk 3810
  sf2.CheckBoundary(3810);           // the match clock advances (no boundary)
  const std::string fsummary = sf2.CheckBoundary(200);  // a smaller clock is a new match
  Check(Has(fsummary, "forced 1") && sf2.forced() == 0, "the forced counter resets for the new match");

  // Session 122 (the strike probe): the RT press edge and the every-hit base-move start — the two lines one
  // phone match uses to name the strike reversal's move and caller (AUTO-REVERSE-ROUND4-REPORT.md section 6).
  Check(RTEdgeText(255, 3804) == "RT edge: rt=255 clk=3804", "the RT edge line (trigger 255, match clock 3804)");
  Check(RTEdgeText(0, 0) == "RT edge: rt=0 clk=0", "the RT edge line shows 0 values as 0");
  const std::string every = MoveStartEveryHitText("82537040", 102, 0x10000000u, 0x20000000u, 0x7u, 0x826A4010u);
  Check(every == "move 102 started by 82537040: char 0x10000000 target 0x20000000 variant 0x00000007 caller 0x826A4010",
        "the every-hit base-move line (strike 102, with the variant byte)");
  Check(Has(MoveStartEveryHitText("825370C8", 740, 0x10000000u, 0x20000000u, 0, 0x826BA078u), "move 740 started by 825370C8") &&
            Has(MoveStartEveryHitText("825370C8", 740, 0x10000000u, 0x20000000u, 0, 0x826BA078u), "variant 0x00000000"),
        "the every-hit line names the move and the entry, and shows variant 0");

  // case 3, other, and none outcomes.
  ProbeSession s3;
  s3.Announce();
  s3.CheckBoundary(100);
  const HandlerEvent n3{0x456BAF10u, 0x45577710u, 1, 1, 255, 0, 1, 0, true, 0, 0, 0, 4000};
  Check(Has(s3.HandlerCall(n3), "-> 1"), "case-3 session: the NONZERO is logged");
  Check(s3.PairAssign(795, 772, 0x8266C800u) ==
            "82655818 handler outcome 79x (case 3) moves 795/772 caller 0x8266C800 for NONZERO a=0x456BAF10 d=0x45577710",
        "a 79x pair after the NONZERO is the case-3 outcome");
  Check(s3.out_79x() == 1 && s3.case3_pairs() == 1, "the case-3 counters");
  ProbeSession so;
  so.Announce();
  so.CheckBoundary(100);
  Check(Has(so.HandlerCall(n3), "-> 1"), "other session: the NONZERO is logged");
  Check(Has(so.PairAssign(323, 772, 0x826BE9E4u), "OTHER moves 323/772") && so.out_other() == 1,
        "an unexpected pair after the NONZERO is the other outcome");
  ProbeSession sn;
  sn.Announce();
  sn.CheckBoundary(100);
  sn.HandlerCall(n3);
  sn.HandlerCall(n3);
  Check(sn.out_none() == 2, "a NONZERO replaced before its pair counts as none (plus the still-pending one)");
  Check(Has(sn.PairAssign(362, 772, 0x82551894u), "362/772"), "the second NONZERO is consumed by its pair");
  Check(sn.out_none() == 1 && sn.out_362() == 1, "only the replaced NONZERO stays none");
  Check(Has(sn.Summary(), "none 1"), "the summary counts the replaced NONZERO as none");

  // Session 124 (beta.7, the post-edge window): the tick records each RT edge's match clock into the
  // session, and a move that starts within 120 frames after it is logged every hit whatever its id. The
  // window line reuses the every-hit text plus the frame distance from the edge (frames, not ms: the clock
  // counts frames and the frame rate varies). The caller below is the real return address after branch A's
  // `bl` to the third starter (call at PE 0x825DA9F0, return flat 0x825D5BF4) — the third starter's first
  // live site. The fn label is the flat name (Session 125: the PE name links nothing).
  const std::string window = MoveStartEdgeWindowText("82537280", 51311, 0x10000000u, 0x20000000u, 0x0u, 0x825D5BF4u, 105);
  Check(window == "move 51311 started by 82537280: char 0x10000000 target 0x20000000 variant 0x00000000 caller 0x825D5BF4 (edge+105f)",
        "the edge-window line (a 50k move through the third starter, 105 frames after the edge)");
  ProbeSession sw;
  Check(!sw.InEdgeWindow(1000) && sw.EdgeAge(1000) == 0, "no window before any edge");
  sw.NoteEdge(1000);
  Check(sw.last_edge_clock() == 1000, "the edge clock is recorded");
  Check(sw.InEdgeWindow(1000) && sw.InEdgeWindow(1120) && !sw.InEdgeWindow(1121) && !sw.InEdgeWindow(999),
        "the window is 120 frames after the edge, inclusive (1000..1120)");
  Check(sw.EdgeAge(1050) == 50 && sw.EdgeAge(1121) == 0, "the frame distance from the edge (0 outside)");
  sw.NoteEdge(5000);
  Check(sw.InEdgeWindow(5050) && !sw.InEdgeWindow(1120), "a newer edge replaces the old window");
  ProbeSession sw2;
  sw2.Announce();
  sw2.CheckBoundary(100);
  sw2.NoteEdge(3804);
  sw2.CheckBoundary(3900);  // the match clock advances (no boundary)
  Check(sw2.InEdgeWindow(3850), "the window is open inside the match");
  const std::string wsummary = sw2.CheckBoundary(200);  // a smaller clock is a new match
  Check(Has(wsummary, "reversal probe match summary:") && !sw2.InEdgeWindow(250) && sw2.last_edge_clock() == 0,
        "the window closes at the match boundary (edge clock reset)");

  // Session 130 (beta.8, the validity-site liveness probe): the validity site is counted on
  // every call (total, nonzero, per (b, c) window), first-seen once per (b, c, result) ever,
  // and the first three result-0 examples per match — no force. The NONZERO line is unchanged.
  Check(IsValiditySite(0x8267D350u) && !IsValiditySite(0x825517B0u) && !IsValiditySite(0x825FFBE4u),
        "only the validity site (0x8267D350) is a validity site");
  Check(kValiditySite == 0x8267D350u, "the validity site is the validity caller's return address (flat)");
  const std::string vfirst = ValidityFirstSeenText(0, 0, 1, 0x10000000u, 0x20000000u, 0x5u, true, 12);
  Check(vfirst == "82655818 validity first seen b=0 c=0 -> 1: a=0x10000000 d=0x20000000 e=0x00000005 (edge+12f)",
        "the validity first-seen line (grapple window, nonzero, 12 frames after the edge)");
  Check(Has(ValidityFirstSeenText(1, 1, 0, 0x10000000u, 0x20000000u, 0x5u, false, 0), "b=1 c=1 -> 0") &&
            Has(ValidityFirstSeenText(1, 1, 0, 0x10000000u, 0x20000000u, 0x5u, false, 0), "(no edge)"),
        "the validity first-seen line shows a strike window, a 0 result, and no edge");
  const std::string vzero = ValidityZeroText(0, 0, 0x10000000u, 0x20000000u, 0x5u, 3804, true, 47);
  Check(vzero == "82655818 validity 0 example b=0 c=0: a=0x10000000 d=0x20000000 e=0x00000005 clk=3804 (edge+47f)",
        "the validity result-0 example line (grapple window, clock, 47 frames after the edge)");
  ProbeSession sv;
  sv.Announce();
  sv.CheckBoundary(100);
  sv.NoteEdge(3800);
  sv.CheckBoundary(3812);  // the match clock advances (no boundary)
  // Each ValidityCall below runs once and its line is kept: the call counts, so calling it
  // twice in one check would move the counters and the example cap.
  const std::string v1 = sv.ValidityCall(0, 0, 1, 0x10000000u, 0x20000000u, 0x5u, 3812);
  Check(Has(v1, "validity first seen b=0 c=0 -> 1") && Has(v1, "(edge+12f)"),
        "the first grapple NONZERO is a first-seen line with its edge distance");
  Check(sv.ValidityCall(0, 0, 1, 0x10000000u, 0x20000000u, 0x5u, 3813).empty(),
        "the second grapple NONZERO is counted, not logged again");
  Check(Has(sv.ValidityCall(1, 1, 0, 0x10000000u, 0x20000000u, 0x5u, 3814), "validity first seen b=1 c=1 -> 0"),
        "the first strike 0 is a first-seen line");
  Check(Has(sv.ValidityCall(0, 0, 0, 0x10000000u, 0x20000000u, 0x5u, 3815), "validity first seen b=0 c=0 -> 0"),
        "the first grapple 0 is a first-seen line (a new (b, c, result) combination)");
  Check(Has(sv.ValidityCall(0, 0, 0, 0x10000000u, 0x20000000u, 0x5u, 3816), "validity 0 example b=0 c=0") &&
            Has(sv.ValidityCall(0, 0, 0, 0x10000000u, 0x20000000u, 0x5u, 3817), "validity 0 example b=0 c=0"),
        "the first two repeat grapple 0s are logged as result-0 examples");
  const std::string v7 = sv.ValidityCall(0, 0, 0, 0x10000000u, 0x20000000u, 0x5u, 4000);
  Check(Has(v7, "validity 0 example b=0 c=0") && Has(v7, "(no edge)"),
        "the third result-0 example is logged, and outside the window it says no edge");
  Check(sv.ValidityCall(0, 0, 0, 0x10000000u, 0x20000000u, 0x5u, 4001).empty(),
        "the fourth result-0 example in a match is counted, not logged (cap 3)");
  Check(sv.validity_calls() == 8 && sv.validity_nonzero() == 2 && sv.validity_zero_examples() == 3,
        "the validity counters (8 calls, 2 nonzero, 3 result-0 examples)");
  Check(sv.validity_window(0, 0) == std::make_pair(7u, 2u) && sv.validity_window(1, 1) == std::make_pair(1u, 0u) &&
            sv.validity_window(0, 1) == std::make_pair(0u, 0u),
        "the per-window validity counts (grapple 7/2, strike 1/0, an unseen window 0/0)");
  Check(Has(sv.Summary(), "validity calls 8, nonzero 2") && Has(sv.Summary(), "b0c0 7/2") &&
            Has(sv.Summary(), "b1c1 1/0"),
        "the summary carries the validity counters and the per-window split");
  sv.CheckBoundary(4001);  // the match clock advances (no boundary)
  const std::string vsummary = sv.CheckBoundary(200);  // a smaller clock is a new match
  Check(Has(vsummary, "validity calls 8, nonzero 2") && sv.validity_calls() == 0 && sv.validity_nonzero() == 0 &&
            sv.validity_zero_examples() == 0,
        "the boundary flushes the validity counters and resets them for the new match");
  Check(sv.ValidityCall(0, 0, 1, 0x10000000u, 0x20000000u, 0x5u, 250).empty(),
        "the (b, c, result) first-seen set survives the boundary (per process, like NoteTestSite)");

  // Session 137 (beta.2, the CPU block): the counter site gates on the test result and installs 595/772
  // through the single-char setter, so a 1 with a CPU reverser is flipped to 0 there just like at the
  // handler. The blocked line mirrors the forced line, with (cpu) in place of (human); the counter site's
  // test is called with d=0, so its form names the site instead of a victim.
  Check(IsCounterSite(0x825D5F30u) && !IsCounterSite(0x825517B0u) && !IsCounterSite(0x8267D350u),
        "only the counter site (0x825D5F30) is a counter site");
  Check(kCounterSite == 0x825D5F30u, "the counter site is the single-char counter site's return address (flat)");
  Check(BlockedText(0x45577710u, 0x456BAF10u, 3810) ==
            "auto reverse blocked: a=0x45577710 (cpu) reverses d=0x456BAF10 clock 3810",
        "the blocked handler line (CPU reverser, victim, clock)");
  Check(CounterBlockedText(0x45577710u, 3810) ==
            "auto reverse blocked: a=0x45577710 (cpu) site 0x825D5F30 clock 3810",
        "the blocked counter-site line (CPU reverser, site, clock)");

  // Session 144 (beta.4) + Session 147 (beta.5): the new site, the check-B line, and the pair-block
  // classification with its real skip. The probes fire on ordinary play — check B on every decider
  // evaluation that reaches it (holds and failed windows included), the pair block on every counter
  // pair (a CPU counter against the user needs no manual reversal from the user), the new site
  // whenever it runs — so no line here is gated on the user succeeding at a manual reversal.
  Check(IsNewSite(0x8254EB44u) && !IsNewSite(0x8254EB58u) && !IsNewSite(0x8267D350u),
        "only the new site (0x8254EB44) is a new site");
  Check(IsNewSiteGate(0x8254EB58u) && !IsNewSiteGate(0x8254EB44u),
        "only the new site's gate (0x8254EB58) is a new-site gate");
  Check(IsNewSitePair(0x8254EB90u) && !IsNewSitePair(0x8254EB44u),
        "only the new site's pair-assign (0x8254EB90) is a new-site pair");
  Check(kNewSite == 0x8254EB44u && kNewSiteGate == 0x8254EB58u && kNewSitePair == 0x8254EB90u,
        "the new-site constants (test LR, gate LR, pair-assign LR, all flat)");
  Check(NewSiteText(0x8254EB44u, 0x10000000u, 1, 1, 0, 1, 1) ==
            "82655818 new site from 0x8254EB44: a=0x10000000 b=0x00000001 c=0x00000001 d=0x00000000 e=0x00000001 -> 1",
        "the new-site line (every hit, 0 included)");
  Check(Has(NewSiteText(0x8254EB44u, 0x10000000u, 1, 1, 0, 1, 0), "-> 0"),
        "the new-site line shows a 0 result too (the site runs and the game refuses)");
  Check(kCheckBEntry == 0x8254ABD8u, "check B is flat sub_8254ABD8 (PE 0x8254F9D8)");
  Check(IsCheckBDeciderSite(0x8268C454u) && IsCheckBDeciderSite(0x8268C484u) &&
            !IsCheckBDeciderSite(0x824EEF80u) && !IsCheckBDeciderSite(0x8253ECC4u) &&
            !IsCheckBDeciderSite(0x827903D8u) && !IsCheckBDeciderSite(0x8268C71Cu),
        "only the decider's two check-B return addresses pass the filter (not the other three callers)");
  Check(CheckBInputText(0x8268C454u, 0x11111111u, 0x45577710u, 0x456BAF10u, 42071, 809, 0x22222222u, 0x33333333u) ==
            "decider check-b from 0x8268C454: struct=0x11111111 d=0x45577710 a=0x456BAF10 d_move=42071 a_move=809 "
            "stack=0x22222222 r30=0x33333333",
        "the check-B line (caller, d/a moves, stack arg, table base)");
  Check(Has(CheckBAnnounceText(), "S150") && Has(CheckBAnnounceText(), "decider check-b probe on") &&
            Has(CheckBAnnounceText(), "before the decider filter"),
        "the check-B announce names the round and the liveness-before-filter rule (S150)");
  Check(CheckBFirstSeenText(0x824EEF80u) == "decider check-b first seen from 0x824EEF80",
        "the check-B first-seen line names the caller (any caller, not only the decider's)");
  // Session 150: the tail-check probe — the point every decider path passes (table selection and both
  // bypass branches join before it), so its line carries the final r28/r29 and the result.
  Check(kTailCheckEntry == 0x825305A0u, "the tail-check is flat sub_825305A0 (PE 0x825353A0)");
  Check(IsTailCheckDeciderSite(0x8268C504u) && !IsTailCheckDeciderSite(0x82657B20u) &&
            !IsTailCheckDeciderSite(0x8267E084u) && !IsTailCheckDeciderSite(0x8268A410u) &&
            !IsTailCheckDeciderSite(0x8268AD28u) && !IsTailCheckDeciderSite(0x8268C454u),
        "only the decider's tail-check return address passes the filter (not the other four callers)");
  Check(TailCheckText(0x8268C504u, 0x11111111u, 0x45577710u, 0x456BAF10u, 809, 809, 809, 0, 0x22222222u,
                      0x33333333u, 1) ==
            "decider tail-check from 0x8268C504: struct=0x11111111 d=0x45577710 a=0x456BAF10 d_move=809 "
            "a_move=809 r28=809 r29=0 stack=0x22222222 r30=0x33333333 -> 1",
        "the tail-check line (caller, d/a moves, final r28/r29, stack arg, table base, result)");
  Check(Has(TailCheckText(0x8268C504u, 0x11111111u, 0x45577710u, 0x456BAF10u, 809, 809, 809, 0, 0x22222222u,
                          0x33333333u, 0),
            "-> 0"),
        "the tail-check line shows a 0 result too (the decider refused before the pair)");
  Check(Has(TailCheckAnnounceText(), "S150") && Has(TailCheckAnnounceText(), "decider tail-check probe on") &&
            Has(TailCheckAnnounceText(), "before the filter"),
        "the tail-check announce names the round and the liveness-before-filter rule");
  Check(TailCheckFirstSeenText(0x82657B20u) == "decider tail-check first seen from 0x82657B20",
        "the tail-check first-seen line names the caller (any caller, not only the decider's)");
  // Session 154: the strike-gate probes — the eligibility predicate behind the four 523/772
  // sites, the paired value function those sites also gate on, and the 444/457 switch caller.
  // Log-only: no return is flipped until a phone match shows which gate refuses a human reverser.
  Check(kStrikePredicateEntry == 0x8256E478u, "the strike predicate is flat sub_8256E478 (PE 0x82573278)");
  Check(IsStrike523Site(0x824F24F0u) && IsStrike523Site(0x82680BACu) && IsStrike523Site(0x826BE07Cu) &&
            IsStrike523Site(0x826BE26Cu) && !IsStrike523Site(0x826BE138u) && !IsStrike523Site(0x826C5EC8u) &&
            !IsStrike523Site(0x8257611Cu),
        "only the four 523/772 return addresses are 523 sites (not 522/525/helper callers)");
  Check(StrikePredicateText(0x82680BACu, 0x45577710u, 1, 20600, 0x456BAF10u, 0, 50480, 0, 11583, 0) ==
            "strike predicate from 0x82680BAC: attacker=0x45577710 com_attacker=1 attacker_move=20600 "
            "reverser=0x456BAF10 com_reverser=0 reverser_move=50480 mode=0 clk=11583 -> 0",
        "the strike predicate line (attacker/reverser roles, mode, clock, original result)");
  Check(Has(StrikePredicateAnnounceText(), "S154") && Has(StrikePredicateAnnounceText(), "before the filter"),
        "the strike predicate announce names the round and the liveness-before-filter rule");
  Check(StrikePredicateFirstSeenText(0x8257611Cu) == "strike predicate first seen from 0x8257611C",
        "the strike predicate first-seen line names the caller (any caller, not only a 523 site)");
  Check(kStrikePairValueEntry == 0x82550920u, "the strike pair-value is flat sub_82550920 (PE 0x82555720)");
  Check(StrikePairValueText(0x82680B90u, 0x456BAF10u, 0, 50480, 0, 11583, -1) ==
            "strike pair-value from 0x82680B90: char=0x456BAF10 com=0 char_move=50480 mode=0 clk=11583 -> -1",
        "the strike pair-value line (the -1 the 523 sites refuse on)");
  Check(Has(StrikePairValueAnnounceText(), "S154") && Has(StrikePairValueAnnounceText(), "before the filter"),
        "the strike pair-value announce names the round and the liveness-before-filter rule");
  Check(StrikePairValueFirstSeenText(0x82680B90u) == "strike pair-value first seen from 0x82680B90",
        "the strike pair-value first-seen line names the caller");
  Check(kStrikeSwitchCallerEntry == 0x824F5000u,
        "the strike switch caller is flat sub_824F5000 (PE 0x824F9E00)");
  Check(StrikeSwitchCallerText(0x826BDED0u, 0x456BAF10u, 0, 805, 0x45577710u, 1, 20600, 822, 9000, 1) ==
            "strike switch-caller from 0x826BDED0: reverser=0x456BAF10 com_reverser=0 reverser_move=805 "
            "attacker=0x45577710 com_attacker=1 attacker_move=20600 candidate=822 clk=9000 -> 1",
        "the strike switch-caller line (reverser/attacker roles, candidate move, clock, result)");
  Check(Has(StrikeSwitchCallerAnnounceText(), "S154") &&
            Has(StrikeSwitchCallerAnnounceText(), "before the filter"),
        "the strike switch-caller announce names the round and the liveness-before-filter rule");
  Check(StrikeSwitchCallerFirstSeenText(0x826BDED0u) == "strike switch-caller first seen from 0x826BDED0",
        "the strike switch-caller first-seen line names the caller");
  // The pair-block families (S143): family A is reverser-first (decider + strike fragments), family B is
  // attacker-first (handler path). The lock/hold and the dispatcher grapple pair are never blocked; any
  // other X/772 pair is unclassified; a pair whose second move is not 772 is not a counter pair at all.
  Check(ClassifyPair(595, 772) == PairBlockFamily::kFamilyA && ClassifyPair(596, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(207, 772) == PairBlockFamily::kFamilyA && ClassifyPair(444, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(451, 772) == PairBlockFamily::kFamilyA && ClassifyPair(457, 772) == PairBlockFamily::kFamilyA,
        "family A: 595, 596, 207, 444, 451, 457 over 772 (451 = the 444/457 strike switch, S150)");
  Check(ClassifyPair(208, 772) == PairBlockFamily::kFamilyA && ClassifyPair(523, 772) == PairBlockFamily::kFamilyA &&
            ClassifyPair(524, 772) == PairBlockFamily::kFamilyA,
        "family A, classified from the beta.4 phone data: 208, 523, 524 over 772");
  Check(ClassifyPair(362, 772) == PairBlockFamily::kFamilyB && ClassifyPair(795, 772) == PairBlockFamily::kFamilyB &&
            ClassifyPair(782, 772) == PairBlockFamily::kFamilyB && ClassifyPair(799, 772) == PairBlockFamily::kFamilyB,
        "family B: 362 and the case-3 79x moves over 772");
  Check(ClassifyPair(772, 772) == PairBlockFamily::kNever && ClassifyPair(323, 772) == PairBlockFamily::kNever,
        "never blocked: the lock/hold 772/772 and the dispatcher grapple pair 323/772");
  Check(ClassifyPair(560, 772) == PairBlockFamily::kUnclassified && ClassifyPair(815, 772) == PairBlockFamily::kUnclassified &&
            ClassifyPair(172, 772) == PairBlockFamily::kUnclassified && ClassifyPair(361, 772) == PairBlockFamily::kUnclassified,
        "unclassified: the other X/772 pairs (560, 815, 172, 361) carry no decision");
  Check(ClassifyPair(262, 263) == PairBlockFamily::kNotCounter && ClassifyPair(100, 200) == PairBlockFamily::kNotCounter &&
            ClassifyPair(362, 771) == PairBlockFamily::kNotCounter && ClassifyPair(595, 771) == PairBlockFamily::kNotCounter,
        "not a counter pair: a pair whose second move is not 772");
  // The would-skip decision is per family: A skips a CPU first char, B skips a HUMAN first char (its
  // reverser is CPU); never/unclassified never skip. A raw com_a guard would discard the forced user
  // reversals (362/772 a=Taker, family B, first char CPU) — the per-family guard is the S143 correction.
  Check(PairBlockWouldSkip(PairBlockFamily::kFamilyA, 1) && !PairBlockWouldSkip(PairBlockFamily::kFamilyA, 0),
        "family A would skip a CPU first char and keep a human one");
  Check(PairBlockWouldSkip(PairBlockFamily::kFamilyB, 0) && !PairBlockWouldSkip(PairBlockFamily::kFamilyB, 1),
        "family B would skip a human first char (its reverser is CPU) and keep a CPU one");
  Check(!PairBlockWouldSkip(PairBlockFamily::kNever, 1) && !PairBlockWouldSkip(PairBlockFamily::kNever, 0) &&
            !PairBlockWouldSkip(PairBlockFamily::kUnclassified, 1) && !PairBlockWouldSkip(PairBlockFamily::kUnclassified, 0),
        "never and unclassified never skip, whatever the first char is");
  Check(PairBlockText(PairBlockFamily::kFamilyA, 595, 772, 0x45577710u, 1, 0x8268C71Cu, 100, 200) ==
            "pair block would skip: moves 595/772 a=0x45577710 com_a=1 family A caller 0x8268C71C move_a=100 move_b=200",
        "the would-skip line for a CPU counter (family A, first char CPU)");
  Check(PairBlockText(PairBlockFamily::kFamilyA, 595, 772, 0x456BAF10u, 0, 0x8268C71Cu, 100, 200) ==
            "pair block would keep: moves 595/772 a=0x456BAF10 com_a=0 family A caller 0x8268C71C move_a=100 move_b=200",
        "the would-keep line for a human counter (family A, first char human)");
  Check(PairBlockText(PairBlockFamily::kFamilyB, 362, 772, 0x45577710u, 0, 0x82551894u, 100, 200) ==
            "pair block would skip: moves 362/772 a=0x45577710 com_a=0 family B caller 0x82551894 move_a=100 move_b=200",
        "the would-skip line for a CPU reversal through the handler path (family B, first char human)");
  Check(PairBlockText(PairBlockFamily::kFamilyB, 362, 772, 0x456BAF10u, 1, 0x82551894u, 100, 200) ==
            "pair block would keep: moves 362/772 a=0x456BAF10 com_a=1 family B caller 0x82551894 move_a=100 move_b=200",
        "the would-keep line for a forced user reversal (family B, first char CPU — the S143 correction)");
  Check(PairBlockText(PairBlockFamily::kUnclassified, 560, 772, 0x45577710u, 1, 0x8268C71Cu, 100, 200) ==
            "pair block unclassified: moves 560/772 a=0x45577710 com_a=1 caller 0x8268C71C move_a=100 move_b=200",
        "the unclassified line carries no family and no decision");
  // Session 147 (beta.5): the skipped line — the pair assignment never ran, so this line replaces the
  // pair-assign line for that pair, with the match clock so repeated skips are visible as such.
  Check(PairBlockSkippedText(PairBlockFamily::kFamilyA, 595, 772, 0x45577710u, 1, 0x8268C71Cu, 809, 809, 1234) ==
            "pair block skipped: moves 595/772 a=0x45577710 com_a=1 family A caller 0x8268C71C move_a=809 move_b=809 clock 1234",
        "the skipped line for a CPU counter (family A, first char CPU, with the clock)");
  Check(PairBlockSkippedText(PairBlockFamily::kFamilyB, 362, 772, 0x456BAF10u, 0, 0x82551894u, 100, 200, 55) ==
            "pair block skipped: moves 362/772 a=0x456BAF10 com_a=0 family B caller 0x82551894 move_a=100 move_b=200 clock 55",
        "the skipped line for a CPU reversal through the handler path (family B, first char human)");
  // The session counts the probe lines per match and carries them in the summary; the check-B
  // announce fires once per process and survives the boundary. A skipped pair consumes a pending
  // handler NONZERO as its outcome, so the accounting stays 1:1.
  ProbeSession s147;
  s147.Announce();
  s147.CheckBoundary(100);
  Check(Has(s147.CheckBAnnounce(), "S150") && s147.CheckBAnnounce().empty(), "the check-B announce fires once");
  Check(Has(s147.TailCheckAnnounce(), "S150") && s147.TailCheckAnnounce().empty(),
        "the tail-check announce fires once");
  Check(Has(s147.StrikePredicateAnnounce(), "S154") && s147.StrikePredicateAnnounce().empty(),
        "the strike predicate announce fires once");
  Check(Has(s147.StrikePairValueAnnounce(), "S154") && s147.StrikePairValueAnnounce().empty(),
        "the strike pair-value announce fires once");
  Check(Has(s147.StrikeSwitchCallerAnnounce(), "S154") && s147.StrikeSwitchCallerAnnounce().empty(),
        "the strike switch-caller announce fires once");
  s147.CheckBNote();
  s147.CheckBNote();
  s147.TailCheckNote();
  s147.NewSiteNote();
  s147.PairBlockNote(PairBlockFamily::kFamilyA, true);
  s147.PairBlockNote(PairBlockFamily::kFamilyA, false);
  s147.PairBlockNote(PairBlockFamily::kFamilyB, true);
  s147.PairBlockNote(PairBlockFamily::kUnclassified, false);
  s147.PairBlockSkippedNote();
  s147.StrikePredicateNote(true, true, true, 0, 0, 100);    // the one shape a later force could flip
  s147.StrikePredicateNote(true, true, true, 1, 0, 100);    // human reverser, predicate already allows
  s147.StrikePredicateNote(true, false, false, 0, 0, 100);  // human attacker, CPU reverser: never counted as flippable
  s147.StrikePairValueNote(true, -1);
  s147.StrikePairValueNote(true, 523);
  s147.StrikePairValueNote(false, -1);
  s147.StrikeSwitchCallerNote(true);
  s147.StrikeSwitchCallerNote(false);
  Check(s147.strike_predicate_calls() == 3 && s147.strike_predicate_human() == 3 &&
            s147.strike_predicate_523_human_zero() == 1 && s147.strike_pair_value_calls() == 3 &&
            s147.strike_pair_value_human() == 2 && s147.strike_pair_value_human_minus1() == 1 &&
            s147.strike_switch_caller_calls() == 2 && s147.strike_switch_caller_human() == 1,
        "the S154 strike-gate counters (only a human reverser refused at a 523 site is flippable)");
  Check(s147.check_b_inputs() == 2 && s147.tail_check_inputs() == 1 && s147.new_site() == 1 &&
            s147.pair_would_skip() == 2 &&
            s147.pair_would_keep() == 1 && s147.pair_unclassified() == 1 && s147.pair_skipped() == 1,
        "the S147 counters (2 check-B inputs, 1 new site, 2 would-skip, 1 would-keep, 1 unclassified, 1 skipped)");
  Check(Has(s147.Summary(), "pair block would-skip 2, would-keep 1, unclassified 1, skipped 1") &&
            Has(s147.Summary(), "check-b inputs 2") && Has(s147.Summary(), "tail-check inputs 1") &&
            Has(s147.Summary(), "new site 1") &&
            Has(s147.Summary(), "strike predicate calls 3 human 3 523-human-zero 1") &&
            Has(s147.Summary(), "strike pair-value calls 3 human 2 human-minus1 1") &&
            Has(s147.Summary(), "strike switch-caller calls 2 human 1"),
        "the summary carries the S147 segment plus the S150 and S154 counts");
  const HandlerEvent k1{0x45577710u, 0x456BAF10u, 1, 1, 0, 1, 0, 0x00, true, 0, 0, 0, 4000};
  Check(Has(s147.HandlerCall(k1), "-> 1"), "the skipped-outcome session: the NONZERO is logged");
  Check(s147.PairAssignSkipped(362, 772, 0x82551894u) ==
            "82655818 handler outcome SKIPPED moves 362/772 caller 0x82551894 for NONZERO a=0x45577710 d=0x456BAF10",
        "a skipped pair consumes the pending NONZERO as its outcome");
  Check(s147.out_skipped() == 1 && s147.out_none() == 0 && Has(s147.Summary(), "none 0, skipped 1"),
        "the summary counts the skipped outcome");
  Check(s147.PairAssignSkipped(595, 772, 0x8268C71Cu).empty(),
        "a skipped pair with no pending NONZERO logs no outcome");
  const std::string s147summary = s147.CheckBoundary(50);  // a smaller clock is a new match
  Check(Has(s147summary, "pair block would-skip 2") && s147.check_b_inputs() == 0 && s147.new_site() == 0 &&
            s147.pair_would_skip() == 0 && s147.pair_would_keep() == 0 && s147.pair_unclassified() == 0 &&
            s147.pair_skipped() == 0 && s147.out_skipped() == 0 && s147.strike_predicate_calls() == 0 &&
            s147.strike_pair_value_calls() == 0 && s147.strike_switch_caller_calls() == 0,
        "the boundary flushes the S147 counters and resets them for the new match");
  Check(s147.CheckBAnnounce().empty(), "the check-B announce does not repeat after the boundary (per process)");
  Check(s147.StrikePredicateAnnounce().empty() && s147.StrikePairValueAnnounce().empty() &&
            s147.StrikeSwitchCallerAnnounce().empty(),
        "the S154 announces do not repeat after the boundary (per process)");
  ProbeSession s147q;
  Check(Has(s147q.Summary(), "reversal probe match summary:") && !Has(s147q.Summary(), "pair block") &&
            !Has(s147q.Summary(), "check-b"),
        "a match without any probe line keeps the summary byte-identical to before");

  // Session 157 (the upstream strike hunt): the evaluator entries and the validity detail.
  // Session 070 left the deciding samples missing — a validity result 0 inside an eligibility
  // burst, and which sub-evaluator claimed a failed human strike hit — so these lines and
  // counters are pinned here. Log-only: no return is flipped in this round.
  Check(kStrikeEvaluator523BEntry == 0x82680A20u, "the 523B evaluator is flat sub_82680A20 (PE 0x82685820)");
  Check(kStrikeEvaluator523AEntry == 0x824F1DA0u, "the 523A function is flat sub_824F1DA0 (PE 0x824F6BA0)");
  Check(kStrikeEvaluatorChainEntry == 0x82686BE8u, "the chain head is flat sub_82686BE8 (PE 0x8268B9E8)");
  Check(kCharTable == 0x836F38D0u && kCharTableSlots == 9 && kStrikeBurstFrames == 120,
        "the character table and the burst window (9 slots, 120 frames)");
  Check(StrikeEvaluatorText("523b", 0x8268B120u, 0x11111111u, 0x45577710u, 1, 319, 0x456BAF10u, 0, 20630, 319,
                            9000, 0) ==
            "strike evaluator 523b from 0x8268B120: struct=0x11111111 attacker=0x45577710 com_attacker=1 "
            "attacker_move=319 defender=0x456BAF10 com_defender=0 defender_move=20630 move=319 clk=9000 -> 0",
        "the 523B evaluator line (struct, both chars, move, clock, original result)");
  Check(Has(StrikeEvaluatorText("chain", 0x82689DCCu, 0x11111111u, 0x45577710u, 1, 319, 0x456BAF10u, 0, 20630,
                                319, 9000, 1),
            "strike evaluator chain from 0x82689DCC") &&
            Has(StrikeEvaluatorText("chain", 0x82689DCCu, 0x11111111u, 0x45577710u, 1, 319, 0x456BAF10u, 0,
                                    20630, 319, 9000, 1),
                "-> 1"),
        "the chain evaluator line shows a handled result too");
  Check(StrikeEvaluator523AText(0x82684590u, 0x45577710u, 1, 319, 2, 0x456BAF10u, 0, 20630, 3, 9000, 1) ==
            "strike evaluator 523a from 0x82684590: char=0x45577710 com_char=1 char_move=319 index=2 "
            "index_char=0x456BAF10 com_index=0 index_move=20630 flag=3 clk=9000 -> 1",
        "the 523A line (char plus character-table index, not a struct)");
  Check(Has(StrikeEvaluatorAnnounceText(StrikeEvaluator::k523B), "S157") &&
            Has(StrikeEvaluatorAnnounceText(StrikeEvaluator::kChain), "before the filter"),
        "the evaluator announces name the round and the liveness-before-filter rule");
  Check(StrikeEvaluatorFirstSeenText(StrikeEvaluator::k523A, 0x82684590u) ==
            "strike evaluator 523a first seen from 0x82684590",
        "the evaluator first-seen line names the caller");
  Check(ValidityDetailText(0x8267D350u, 0x456BAF10u, 0, 20630, 0x45577710u, 1, 319, 1, 0, 0, 9010, 0, false, 0,
                           true) ==
            "82655818 validity detail from 0x8267D350: a=0x456BAF10 com_a=0 a_move=20630 d=0x45577710 "
            "com_d=1 d_move=319 b=1 c=0 e=0x00000000 clk=9010 -> 0 (no edge) predicate_burst=1",
        "the validity detail line (human a refused inside a predicate burst, no RT edge)");
  ProbeSession s157;
  s157.CheckBoundary(9000);
  Check(Has(s157.StrikeEvaluatorAnnounce(StrikeEvaluator::k523B), "S157") &&
            s157.StrikeEvaluatorAnnounce(StrikeEvaluator::k523B).empty() &&
            Has(s157.StrikeEvaluatorAnnounce(StrikeEvaluator::k523A), "523a") &&
            Has(s157.StrikeEvaluatorAnnounce(StrikeEvaluator::kChain), "chain"),
        "each evaluator announce fires once, per entry");
  // An eligibility burst opens at clk 9000 (mode 1, human reverser, eligible); a human-a
  // validity 0 ten frames later is the deciding sample, its repeat inside the burst is
  // suppressed, and the same shape after the burst logs again outside it.
  s157.StrikePredicateNote(true, false, true, 1, 1, 9000);
  s157.ValidityCall(1, 0, 0, 0x456BAF10u, 0x45577710u, 0, 9010);
  const std::string vd1 = s157.ValidityDetail(0x8267D350u, 0x456BAF10u, 0, 20630, 0x45577710u, 1, 319, 1, 0, 0, 0,
                                              9010);
  Check(Has(vd1, "validity detail") && Has(vd1, "predicate_burst=1") && Has(vd1, "-> 0"),
        "a human-a validity 0 inside the predicate burst logs in full");
  Check(s157.ValidityDetail(0x8267D350u, 0x456BAF10u, 0, 20630, 0x45577710u, 1, 319, 1, 0, 0, 0, 9020).empty(),
        "the same validity shape inside the burst is deduped, not spammed");
  const std::string vd2 = s157.ValidityDetail(0x8267D350u, 0x456BAF10u, 0, 20630, 0x45577710u, 1, 319, 1, 0, 0, 0,
                                              9200);
  Check(Has(vd2, "validity detail") && Has(vd2, "predicate_burst=0"),
        "the same shape after the burst logs again, outside the predicate burst");
  Check(s157.ValidityDetail(0x8267D350u, 0x45577710u, 1, 319, 0x44444444u, 1, 20630, 1, 0, 0, 0, 9210).empty(),
        "a validity call with no human involved logs no detail line");
  Check(s157.validity_human_a() == 3 && s157.validity_human_a_zero() == 3 &&
            s157.validity_zero_predicate_burst() == 2 && s157.validity_detail_suppressed() == 1,
        "the validity deciding counters (human-a 3, human-a-zero 3, zero-in-burst 2, suppressed 1)");
  s157.StrikeEvaluatorNote(StrikeEvaluator::k523B, true, 0);
  s157.StrikeEvaluatorNote(StrikeEvaluator::kChain, true, 1);
  s157.StrikeEvaluatorNote(StrikeEvaluator::kChain, false, 1);
  s157.StrikeEvaluatorNote(StrikeEvaluator::k523A, true, 1);
  Check(s157.strike_evaluator_calls(StrikeEvaluator::kChain) == 2 &&
            s157.strike_evaluator_human(StrikeEvaluator::kChain) == 1 &&
            s157.strike_evaluator_handled_human(StrikeEvaluator::kChain) == 1 &&
            s157.strike_evaluator_handled_human(StrikeEvaluator::k523B) == 0,
        "the evaluator counters (handled-human only when a human is involved)");
  Check(Has(s157.Summary(), "human-a 3, human-a-zero 3, validity-zero-predicate-burst 2") &&
            Has(s157.Summary(), "strike evaluator 523b calls 1 human 1 handled-human 0") &&
            Has(s157.Summary(), "strike evaluator 523a calls 1 human 1 handled-human 1") &&
            Has(s157.Summary(), "strike evaluator chain calls 2 human 1 handled-human 1"),
        "the summary carries the S157 deciding numbers");
  const std::string s157summary = s157.CheckBoundary(50);  // a smaller clock is a new match
  Check(Has(s157summary, "validity-zero-predicate-burst 2") && s157.validity_human_a() == 0 &&
            s157.validity_zero_predicate_burst() == 0 &&
            s157.strike_evaluator_calls(StrikeEvaluator::kChain) == 0,
        "the boundary flushes the S157 counters and resets them for the new match");
  Check(s157.StrikeEvaluatorAnnounce(StrikeEvaluator::k523B).empty(),
        "the evaluator announces do not repeat after the boundary (per process)");

  // Session 164 (the narrow strike force): only the exact strike-routing shape flips — the
  // validity caller, b=0 c=0, result 0, a human, d CPU, no referee role on either side, AUTO
  // REVERSE on, kill switch on, CPU PASSIVE off. Each check below breaks one condition.
  StrikeValidityForceInputs s164;
  s164.lr = kValiditySite;
  s164.b = 0;
  s164.c = 0;
  s164.result = 0;
  s164.com_a = 0;
  s164.com_d = 1;
  s164.role_a = 0;
  s164.role_d = 0;
  s164.auto_reverse = true;
  s164.kill_switch = true;
  s164.cpu_passive = false;
  Check(StrikeValidityForce(s164), "the full strike-routing shape flips (S164)");
  StrikeValidityForceInputs bad = s164;
  bad.b = 1;
  Check(!StrikeValidityForce(bad), "b=1 does not flip (grapple shape, S164)");
  bad = s164;
  bad.c = 1;
  Check(!StrikeValidityForce(bad), "c=1 does not flip (S164)");
  bad = s164;
  bad.com_a = 1;
  Check(!StrikeValidityForce(bad), "a CPU does not flip (S164)");
  bad = s164;
  bad.com_a = 0xFFFFFFFFu;
  Check(!StrikeValidityForce(bad), "an unreadable a does not flip (S164)");
  bad = s164;
  bad.com_d = 0;
  Check(!StrikeValidityForce(bad), "d human does not flip (S164)");
  bad = s164;
  bad.com_d = 0xFFFFFFFFu;
  Check(!StrikeValidityForce(bad), "an unreadable d does not flip (S164)");
  bad = s164;
  bad.auto_reverse = false;
  Check(!StrikeValidityForce(bad), "AUTO REVERSE off does not flip (S164)");
  bad = s164;
  bad.kill_switch = false;
  Check(!StrikeValidityForce(bad), "kill switch off does not flip (S164)");
  bad = s164;
  bad.cpu_passive = true;
  Check(!StrikeValidityForce(bad), "CPU PASSIVE on does not flip (its slots read as human, S164)");
  bad = s164;
  bad.lr = kHandlerSite;
  Check(!StrikeValidityForce(bad), "another caller does not flip (S164)");
  bad = s164;
  bad.result = 1;
  Check(!StrikeValidityForce(bad), "a natural 1 is not flipped (S164)");
  for (uint32_t role : {4u, 5u, 6u, 10u}) {
    bad = s164;
    bad.role_a = role;
    Check(!StrikeValidityForce(bad), "a referee role on a does not flip (S164)");
    bad = s164;
    bad.role_d = role;
    Check(!StrikeValidityForce(bad), "a referee role on d does not flip (S164)");
  }
  Check(IsRefereeRole(4) && IsRefereeRole(5) && IsRefereeRole(6) && IsRefereeRole(10) && !IsRefereeRole(0) &&
            !IsRefereeRole(1) && kCharRoleOff == 3720,
        "the referee roles are 4/5/6/10 at char+3720 (S164)");
  Check(StrikeValidityForcedText(0x456BAF10u, 560, 0x45577810u, 40111, 2695) ==
            "auto reverse strike forced: a=0x456BAF10 (human) reverses d=0x45577810 a_move=560 d_move=40111 "
            "clock 2695",
        "the strike forced line (both chars, both moves, clock, S164)");
  ProbeSession s164s;
  s164s.CheckBoundary(9000);
  s164s.ValidityCall(0, 0, 0, 0x456BAF10u, 0x45577810u, 1, 9010);
  Check(!Has(s164s.Summary(), "strike-forced"), "no strike-forced segment before any force (S164)");
  s164s.StrikeValidityForcedNote();
  s164s.StrikeValidityForcedNote();
  Check(s164s.strike_validity_forced() == 2 && Has(s164s.Summary(), "strike-forced 2"),
        "the summary counts the strike forces (S164)");
  const std::string s164summary = s164s.CheckBoundary(50);  // a smaller clock is a new match
  Check(Has(s164summary, "strike-forced 2") && s164s.strike_validity_forced() == 0,
        "the boundary flushes the strike-forced counter and resets it (S164)");

  // Session 166 (the 42040 hold probe): the hold entry and the dispatcher's distance check are
  // log-only; these checks pin the addresses, the site filters and the line formats, and that
  // the announce fires once per process. The strike force guard above is untouched: a move
  // outside the strike ranges still flips exactly like one inside them, because which gate
  // claimed the 42040 window is what this probe has to name first.
  Check(kHoldEntry == 0x8225B630u, "the hold entry is flat sub_8225B630 (PE 0x82260430, S166)");
  Check(IsHoldDispatcherSite(0x8268A44Cu) && !IsHoldDispatcherSite(0x8268C504u) &&
            !IsHoldDispatcherSite(0x8225B80Cu),
        "only the dispatcher's hold call is the dispatcher site (S166)");
  Check(IsDispatcherTailCheckSite(0x8268A410u) && !IsDispatcherTailCheckSite(0x8268C504u) &&
            !IsTailCheckDeciderSite(0x8268A410u),
        "the dispatcher distance check is not the decider tail-check (S166)");
  Check(HoldEntryText(0x8268A44Cu, 0x45577710u, 1, 42040, 0x456BAF10u, 0, 20600, 42040, 0, 1, 7318, 1) ==
            "strike hold entry from 0x8268A44C: a=0x45577710 com_a=1 a_move=42040 b=0x456BAF10 com_b=0 "
            "b_move=20600 move=42040 variant=0 flag=1 clk=7318 -> 1",
        "the hold entry line (both chars, move, variant, flag, clock, result, S166)");
  Check(DispatcherTailCheckText(0x8268A410u, 0x45577710u, 1, 42040, 0x456BAF10u, 0, 20600, 7318, 1) ==
            "strike dispatcher distance from 0x8268A410: a=0x45577710 com_a=1 a_move=42040 b=0x456BAF10 "
            "com_b=0 b_move=20600 clk=7318 -> 1",
        "the dispatcher distance line (both chars, clock, result, S166)");
  Check(Has(HoldEntryAnnounceText(), "S166") && Has(HoldEntryAnnounceText(), "log-only") &&
            Has(HoldEntryAnnounceText(), "before the filter"),
        "the hold announce names the round, the liveness rule and the log-only rule (S166)");
  Check(HoldEntryFirstSeenText(0x8268A44Cu) == "strike hold entry first seen from 0x8268A44C",
        "the hold first-seen line (S166)");
  ProbeSession s166;
  Check(Has(s166.HoldEntryAnnounce(), "strike hold probe on") && s166.HoldEntryAnnounce().empty(),
        "the hold announce fires once (S166)");


  // Session 164 (the grapple-freeze watchdog), sharpened in Session 166: arm on grapple/skip,
  // count a quiet episode past ten seconds without a line, dump once past twenty while the
  // clock advances (beta.2's nine episodes all recovered by 13.5 s), recover on the next
  // activity, throttle identical post-skip lines, and never fire unarmed, in a pause (clock
  // stopped), or across a match boundary. Times are wall milliseconds fed by hand; clocks
  // are match-clock frames.
  Check(kFreezeSilenceMs == 10000 && kFreezeDumpMs == 20000 && kFreezeClockAdvance == 300 &&
            kFreezeSkipThrottleMs == 2000 && kGrappleMove == 100,
        "the freeze-watch thresholds (10 s quiet, 20 s dump, 300 clock frames, 2 s skip throttle, grapple move 100)");
  Check(Has(FreezeAnnounceText(), "S166") && Has(FreezeAnnounceText(), "log-only"),
        "the freeze-watch announce names the sharpening round and the log-only rule");
  ProbeSession s164f;
  Check(Has(s164f.FreezeAnnounce(), "freeze-watch probe on") && s164f.FreezeAnnounce().empty(),
        "the freeze-watch announce fires once");
  const FreezeCheats fcheats{true, false, false, false, true};
  const FreezeCharState fa{0x45577710u, 100, 0x11u, 0x22u, 0x33u};
  const FreezeCharState fb{0x456BAF10u, 40700, 0x44u, 0x55u, 0x66u};
  // Unarmed silence never dumps, however long and however far the clock runs.
  s164f.FreezeNoteMove(1000, 1000, "825370C8", 822, 0x456BAF10u, 0x45577710u, 0x82500000u);
  Check(!s164f.freeze_armed() && s164f.FreezeTick(30000, 3000, fcheats, fa, fb).empty() &&
            s164f.freeze_episodes() == 0,
        "an unarmed watchdog stays silent through a long gap");
  // The session-075 shape: grapple pair, grapple move, pair-block skip 444/772, then silence.
  s164f.FreezeNotePair(31000, 3100, 0x45577710u, 0x456BAF10u, 323, 772, 0x826BE000u, false, false, 0);
  Check(s164f.freeze_armed(), "the 323/772 grapple pair arms the watchdog");
  s164f.FreezeNoteMove(31500, 3130, "825370C8", 100, 0x45577710u, 0x456BAF10u, 0x82500004u);
  Check(s164f.FreezeNotePair(32000, 3160, 0x45577710u, 0x456BAF10u, 444, 772, 0x824F08B8u, true, true, 1).empty(),
        "the pair-block skip is activity, not a recovery");
  const std::string post_skip = s164f.FreezePostSkip(32000, 3160, 1, 0x824F08B8u, fa, fb);
  Check(post_skip == "freeze-watch post-skip state: moves 444/772 com_a=1 caller 0x824F08B8 clk=3160 "
                     "a=0x45577710 a_move=100 a4c4=0x00000011 a164=0x00000022 a3a4=0x00000033 "
                     "b=0x456BAF10 b_move=40700 b4c4=0x00000044 b164=0x00000055 b3a4=0x00000066 suppressed=0",
        "the post-skip state line carries both chars and their state words");
  // An identical skip inside the throttle window is suppressed and counted; the next logged
  // line carries the count. A different pair always logs.
  s164f.FreezeNotePair(32500, 3190, 0x45577710u, 0x456BAF10u, 444, 772, 0x824F08B8u, true, true, 1);
  Check(s164f.FreezePostSkip(32500, 3190, 1, 0x824F08B8u, fa, fb).empty() &&
            s164f.freeze_skip_suppressed() == 1,
        "an identical post-skip line inside 2 s is throttled and counted");
  s164f.FreezeNotePair(33000, 3220, 0x45577710u, 0x456BAF10u, 595, 772, 0x8268C000u, true, true, 1);
  Check(Has(s164f.FreezePostSkip(33000, 3220, 1, 0x8268C000u, fa, fb), "moves 595/772") &&
            Has(s164f.FreezePostSkip(36000, 3400, 1, 0x8268C000u, fa, fb), "suppressed=0"),
        "a different skipped pair logs at once, and the same pair logs again after the throttle");
  // Silence at exactly ten seconds is not over ten seconds; one millisecond more opens the
  // quiet tier (counted, snapshotted, no line), and even 13.5 s - beta.2's longest
  // self-recovery - stays quiet. The dump waits for over twenty seconds, then fires once.
  Check(s164f.FreezeTick(43000, 3820, fcheats, fa, fb).empty() && s164f.freeze_quiet() == 0,
        "exactly 10 s of silence is not a quiet episode yet");
  Check(s164f.FreezeTick(43001, 3821, fcheats, fa, fb).empty() && s164f.freeze_quiet() == 1 &&
            s164f.freeze_episodes() == 0,
        "over 10 s counts one quiet episode and dumps nothing");
  Check(s164f.FreezeTick(46500, 4030, fcheats, fa, fb).empty() && s164f.freeze_quiet() == 1,
        "13.5 s of silence (beta.2's longest recovery) is still only quiet, counted once");
  Check(s164f.FreezeTick(53000, 4420, fcheats, fa, fb).empty(), "exactly 20 s of silence does not dump yet");
  const std::string dump = s164f.FreezeTick(53001, 4421, fcheats, fa, fb);
  Check(Has(dump, "freeze-watch dump: episode 1 silence_ms=20001 clk=4421 clock_advance=1201") &&
            Has(dump, "pose_still=1") && Has(dump, "pose_snapshot_age_ms=10000") &&
            Has(dump, "last_move=100 by 825370C8 char=0x45577710 target=0x456BAF10") &&
            Has(dump, "last_pair=595/772 a=0x45577710 b=0x456BAF10") && Has(dump, "skipped=1") &&
            Has(dump, "last_skip=595/772") && Has(dump, "com_a=1") &&
            Has(dump, "cheats finisher=1 signature=0 passive=0 omg=0 auto_reverse=1") &&
            Has(dump, "a_move=100") && Has(dump, "b_move=40700"),
        "the dump names the episode, the last move/pair/skip, the cheats and both chars' state");
  Check(s164f.FreezeTick(60000, 4800, fcheats, fa, fb).empty() && s164f.freeze_episodes() == 1,
        "one dump per silent episode, however long it runs");
  // Activity resumes: one recovered line with the full silence, then a fresh episode can dump.
  // This time the pose moved since the quiet snapshot, so the dump says pose_still=0.
  const std::string recovered =
      s164f.FreezeNoteMove(62000, 4900, "825370C8", 101, 0x456BAF10u, 0x45577710u, 0x82500008u);
  Check(recovered == "freeze-watch recovered: episode 1 silence_ms=29000 clk=4900 by move 101" &&
            s164f.freeze_recovered() == 1 && s164f.freeze_longest_silence_ms() == 29000,
        "the next move closes the episode with one recovered line and keeps the longest silence");
  Check(s164f.FreezeTick(72001, 5501, fcheats, fa, fb).empty() && s164f.freeze_quiet() == 2,
        "a second quiet episode counts without a line");
  FreezeCharState fa_moved = fa;
  fa_moved.state = 0x99u;
  const std::string dump2 = s164f.FreezeTick(82001, 6101, fcheats, fa_moved, fb);
  Check(Has(dump2, "episode 2") && Has(dump2, "pose_still=0"),
        "a second dumped episode is numbered and reports a pose that moved");
  // A pause cannot fire it: the clock stops advancing, so however long the wall silence, the
  // clock-freshness gate holds. (The tick keeps being fed the stopped clock, as on the phone.)
  ProbeSession s164p;
  s164p.FreezeNotePair(1000, 1000, 0x45577710u, 0x456BAF10u, 444, 772, 0x824F08B8u, true, true, 1);
  s164p.FreezeTick(2000, 1600, fcheats, fa, fb);   // clock advanced, then the pause menu opens
  s164p.FreezeTick(12000, 1600, fcheats, fa, fb);  // eleven seconds of wall time, clock stopped
  Check(s164p.FreezeTick(30000, 1600, fcheats, fa, fb).empty() && s164p.freeze_episodes() == 0,
        "a stopped match clock (pause) never dumps, however long the wall silence");
  // Nor can a clock that barely advanced: ten wall seconds at a crawl is not a running match.
  ProbeSession s164c;
  s164c.FreezeNoteMove(1000, 1000, "825370C8", 100, 0x45577710u, 0x456BAF10u, 0x82500004u);
  Check(s164c.freeze_armed() && s164c.FreezeTick(12000, 1100, fcheats, fa, fb).empty(),
        "move 100 arms the watchdog, but under 300 clock frames of advance does not dump");
  // A quiet spell that recovers before twenty seconds: no dump, no recovered line, but the
  // summary still counts it and keeps its length (the beta.2 shape, nine times over).
  ProbeSession s166q;
  s166q.FreezeNoteMove(1000, 1000, "825370C8", 100, 0x45577710u, 0x456BAF10u, 0x82500004u);
  Check(s166q.FreezeTick(14500, 1810, fcheats, fa, fb).empty() && s166q.freeze_quiet() == 1 &&
            s166q.freeze_episodes() == 0,
        "13.5 s of silence is a quiet episode only, however it ends");
  Check(s166q.FreezeNoteMove(15000, 1840, "825370C8", 101, 0x456BAF10u, 0x45577710u, 0x82500008u).empty() &&
            s166q.freeze_recovered() == 0 && s166q.freeze_longest_silence_ms() == 14000 &&
            Has(s166q.Summary(), "freeze-watch episodes 0 recovered 0 quiet 1 longest_silence_ms 14000"),
        "a quiet recovery logs no line and lands in the summary with its length");
  // The boundary: the summary carries the episode count, the counters reset, the announce does
  // not repeat, and a rewound clock closes an open episode without a recovered line.
  Check(Has(s164f.Summary(),
            "freeze-watch episodes 2 recovered 1 quiet 2 longest_silence_ms 29000 skip-state-suppressed 1"),
        "the match summary counts episodes, recoveries, quiet spells, the longest silence and suppressed lines");
  s164f.CheckBoundary(6101);  // a handler call in the same match records the clock for the boundary
  const std::string s164fsummary = s164f.CheckBoundary(50);
  Check(Has(s164fsummary, "freeze-watch episodes 2") && s164f.freeze_episodes() == 0 && !s164f.freeze_armed() &&
            s164f.FreezeAnnounce().empty(),
        "the boundary flushes the freeze-watch counters, disarms, and keeps the announce per-process");
  ProbeSession s164b;
  s164b.FreezeNotePair(1000, 5000, 0x45577710u, 0x456BAF10u, 595, 772, 0x8268C000u, true, true, 1);
  Check(s164b.FreezeTick(11001, 5601, fcheats, fa, fb).empty() && s164b.freeze_quiet() == 1,
        "the pre-restart silence is quiet at eleven seconds");
  Check(Has(s164b.FreezeTick(21001, 6201, fcheats, fa, fb), "episode 1"), "the pre-restart episode dumps at twenty");
  Check(s164b.FreezeNoteMove(22000, 60, "825370C8", 101, 0x456BAF10u, 0x45577710u, 0x82500008u).empty() &&
            s164b.freeze_recovered() == 0 && !s164b.freeze_armed(),
        "a rewound clock (match restart) closes the episode silently and disarms");

  std::printf("%d passed, %d failed\n", passes, fails);
  return fails == 0 ? 0 : 1;
}
