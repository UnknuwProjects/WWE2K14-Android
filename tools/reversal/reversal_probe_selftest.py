"""The check of src/reversal_probe_core.h (the Auto Reverse hunt's probe: the constants, the filters and the log lines).

    py -I tools/reversal/reversal_probe_selftest.py

Compiles tools/reversal/reversal_probe_test.cpp against src/ (g++, else clang++) and runs it; then each PLANTED TWIN
(a copy of the core with one fault, in a temp folder) must make it fail. TEXT CHECKS pin the wiring: one hook of each of
sub_82655818 / sub_825370C8 / sub_82537040 / sub_824EEAB8 / sub_8254E608 / sub_82537280 / sub_8254ABD8 /
sub_825305A0 / sub_8225B630 in src/*.h, in
src/reversal_probe.h; every hook calls the original except the pair-assign skip path (Session 147), whose guard is
pinned instead; the dead decider-entry hook of beta.4 stays gone from the code and the manifest;
situation_director.h includes reversal_probe.h (its one includer). Exit 0 = all passed.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
problems = []

# (name, pattern, replacement): each must match exactly once in src/reversal_probe_core.h and make the unit FAIL
PLANTS = [
    ('move_wrong', r'kReversalMove = 1250;', 'kReversalMove = 1251;'),
    ('site1_wrong', r'kExecutorSite1 = 0x825FFBE4u;', 'kExecutorSite1 = 0x825FFBE0u;'),
    ('site2_wrong', r'kExecutorSite2 = 0x825FFD1Cu;', 'kExecutorSite2 = 0x825FFD18u;'),
    ('site_filter_any', r'return lr == kExecutorSite1 \|\| lr == kExecutorSite2;', 'return true;'),
    ('move_filter_any', r'return move == kReversalMove;', 'return true;'),
    ('test_note_always', r'return seen\.insert\(lr\)\.second;', 'return true;'),
    ('move_note_always', r'return seen\.emplace\(std::string\(fn\), move\)\.second;', 'return true;'),
    ('nonzero_text', r'"82655818 NONZERO from ', '"82655818 NONZERO frm '),
    ('pair_text', r'"pair assign 824EEAB8: ', '"pair assign 824EEAB9: '),
    # Session 118 (the pre-build Auto Reverse probe): the handler site, the case-3 set, the reversal pair, the
    # handler line, the outcome line, the summary line, and the match-boundary direction.
    ('handler_site', r'kHandlerSite = 0x825517B0u;', 'kHandlerSite = 0x825517B4u;'),
    ('case3_782', r'case 782: case 783:', 'case 781: case 783:'),
    ('reversal_pair', r'return move_x == 362 && move_y == 772;', 'return move_x == 363 && move_y == 772;'),
    ('handler_text', r'"82655818 handler from " \+ Hex\(kHandlerSite\)', '"82655818 handler frm " + Hex(kHandlerSite)'),
    ('outcome_text', r'"82655818 handler outcome 362/772 \(case 0/4/5\) caller "', '"82655818 handler outcome 362/772 (case 0/4/4) caller "'),
    ('summary_text', r'"reversal probe match summary: handler calls "', '"reversal probe match summari: handler calls "'),
    ('boundary_dir', r'if \(last_clock_ > 0 && clock < last_clock_\) \{', 'if (last_clock_ > 0 && clock > last_clock_) {'),
    # Session 119 (Auto Reverse, the force): the forced marker on the handler line, the forced count in the
    # summary, and the counter that feeds it.
    ('forced_text', r's \+= " forced=1";', 's += " forced=2";'),
    ('forced_summary', r'", forced " \+ std::to_string\(forced_\)', '", forced " + std::to_string(nonzero_)'),
    ('forced_count', r'if \(ev\.forced\) \+\+forced_;', 'if (ev.forced) ++nonzero_;'),
    # Session 122 (the strike probe): the RT edge line and the every-hit base-move line.
    ('rt_edge_text', r'"RT edge: rt=" \+ std::to_string\(rt\)', '"RT edge: rt==" + std::to_string(rt)'),
    ('every_hit_text', r'"move " \+ std::to_string\(move\) \+ " started by "', '"move " + std::to_string(move) + " started bi "'),
    # Session 124 (beta.7, the post-edge window): the window line reuses the every-hit text plus the frame
    # distance from the edge, and the window is 120 frames. The every-hit plant above must still match
    # exactly once — the window helper reuses MoveStartEveryHitText instead of repeating its text.
    ('edge_window_text', r'" \(edge\+" \+ std::to_string\(age_frames\) \+ "f\)"', '" (edge==" + std::to_string(age_frames) + "f)"'),
    ('edge_window_frames', r'kEdgeWindowFrames = 120;', 'kEdgeWindowFrames = 121;'),
    # Session 130 (beta.8, the validity-site liveness probe): the site constant, the two liveness
    # lines, the summary segment, the result-0 example cap, and the per-window counting.
    ('validity_site', r'kValiditySite = 0x8267D350u;', 'kValiditySite = 0x8267D354u;'),
    ('validity_firstseen_text', r'"82655818 validity first seen b="', '"82655818 validity first see b="'),
    ('validity_zero_text', r'"82655818 validity 0 example b="', '"82655818 validity 0 exampl b="'),
    ('validity_summary', r'"; validity calls " \+ std::to_string\(validity_calls_\)', '"; validity call " + std::to_string(validity_calls_)'),
    ('validity_zero_cap', r'if \(result == 0 && validity_zero_examples_ < 3\) \{', 'if (result == 0 && validity_zero_examples_ < 2) {'),
    ('validity_window_count', r'\+\+window\.first;', '++window.second;'),
    # Session 137 (beta.2, the CPU block): the counter site, and the two blocked lines.
    ('counter_site', r'kCounterSite = 0x825D5F30u;', 'kCounterSite = 0x825D5F34u;'),
    ('blocked_text', r'"auto reverse blocked: a=" \+ Hex\(a\) \+ " \(cpu\) reverses d="', '"auto reverse blocked: a=" + Hex(a) + " (cpu) reverses e="'),
    ('counter_blocked_text', r'"auto reverse blocked: a=" \+ Hex\(a\) \+ " \(cpu\) site 0x825D5F30 clock "',
     '"auto reverse blocked: a=" + Hex(a) + " (cpu) site 0x825D5F34 clock "'),
    # Session 144 (beta.4, the S137 verification + probe round): the new-site constants, the family-A
    # set, the per-family would-skip decision, and the pair-block line.
    ('new_site', r'kNewSite = 0x8254EB44u;', 'kNewSite = 0x8254EB40u;'),
    ('pair_family_a', r'move_x == 595 \|\| move_x == 596 \|\| move_x == 207 \|\| move_x == 444 \|\| move_x == 451 \|\| move_x == 457',
     'move_x == 594 || move_x == 596 || move_x == 207 || move_x == 444 || move_x == 451 || move_x == 457'),
    ('pair_block_skip_a', r'case PairBlockFamily::kFamilyA: return com_a != 0;',
     'case PairBlockFamily::kFamilyA: return com_a == 0;'),
    ('newsite_text', r'"82655818 new site from "', '"82655818 new site frm "'),
    ('pair_block_text', r's = "pair block ";', 's = "pair bloc ";'),
    # Session 147 (beta.5, the pair block for real + the check-B probe): the family-A additions from
    # the beta.4 data, the family-B guard direction, the skipped line, the SKIPPED outcome, the
    # summary segment, and the check-B sites + line.
    ('pair_family_a_new', r'move_x == 208 \|\| move_x == 523 \|\| move_x == 524',
     'move_x == 209 || move_x == 523 || move_x == 524'),
    ('pair_block_skip_b', r'case PairBlockFamily::kFamilyB: return com_a == 0;',
     'case PairBlockFamily::kFamilyB: return com_a != 0;'),
    ('pair_block_skipped_text', r'"pair block skipped: "', '"pair block skiped: "'),
    ('outcome_skipped_text', r'"82655818 handler outcome SKIPPED moves "', '"82655818 handler outcome SKIPEED moves "'),
    ('probe_summary', r'"; check-b inputs " \+ std::to_string\(check_b_inputs_\)',
     '"; check-b input " + std::to_string(check_b_inputs_)'),
    ('check_b_site', r'kCheckBDeciderSite1 = 0x8268C454u;', 'kCheckBDeciderSite1 = 0x8268C450u;'),
    ('check_b_text', r'"decider check-b from "', '"decider check-b frm "'),
    # Session 150 (the beta.6 silence): 451 joins family A, the tail-check site + line, and the
    # summary segment that counts it.
    ('pair_family_a_451', r'move_x == 444 \|\| move_x == 451', 'move_x == 444 || move_x == 452'),
    ('tail_check_site', r'kTailCheckDeciderSite = 0x8268C504u;', 'kTailCheckDeciderSite = 0x8268C500u;'),
    ('tail_check_text', r'"decider tail-check from "', '"decider tail-check frm "'),
    ('tail_check_summary', r'"; tail-check inputs " \+ std::to_string\(tail_check_inputs_\)',
     '"; tail-check input " + std::to_string(tail_check_inputs_)'),
    # Session 154 (the strike hunt): the predicate 523 sites, the three gate lines, and the
    # summary segment that counts them. Log-only — no return is flipped in this round.
    ('strike_523_site', r'kStrike523Site2 = 0x82680BACu;', 'kStrike523Site2 = 0x82680BA8u;'),
    ('strike_predicate_text', r'"strike predicate from "', '"strike predicate frm "'),
    ('strike_pair_value_text', r'"strike pair-value from "', '"strike pair-value frm "'),
    ('strike_switch_caller_text', r'"strike switch-caller from "', '"strike switch-caller frm "'),
    ('strike_summary', r'"; strike predicate calls " \+ std::to_string\(strike_predicate_calls_\)',
     '"; strike predicate call " + std::to_string(strike_predicate_calls_)'),
    # Session 157 (the upstream strike hunt): the three evaluator entries, their lines, the
    # validity detail line + burst window, and the deciding counters in the summary. Log-only.
    ('evaluator_523b_entry', r'kStrikeEvaluator523BEntry = 0x82680A20u;', 'kStrikeEvaluator523BEntry = 0x82680A24u;'),
    ('evaluator_523a_entry', r'kStrikeEvaluator523AEntry = 0x824F1DA0u;', 'kStrikeEvaluator523AEntry = 0x824F1DA4u;'),
    ('evaluator_chain_entry', r'kStrikeEvaluatorChainEntry = 0x82686BE8u;', 'kStrikeEvaluatorChainEntry = 0x82686BECu;'),
    ('evaluator_text', r'std::string\("strike evaluator "\) \+ label', 'std::string("strike evaluators ") + label'),
    ('evaluator_523a_text', r'"strike evaluator 523a from "', '"strike evaluator 523a frm "'),
    ('validity_detail_text', r'"82655818 validity detail from "', '"82655818 validity detail frm "'),
    ('burst_frames', r'kStrikeBurstFrames = 120;', 'kStrikeBurstFrames = 121;'),
    ('validity_burst_summary', r'", validity-zero-predicate-burst "',
     '", validity-zero-predicate-bursts "'),
    ('evaluator_summary', r's \+= "; strike evaluator ";', 's += "; strike evaluators ";'),
    # Session 164 (the narrow strike force): each guard condition, the referee role set, the
    # forced line and the summary segment. Breaking any one condition must fail the unit.
    ('strike_force_caller', r'return IsValiditySite\(in\.lr\) &&', 'return true &&'),
    ('strike_force_b', r'IsValiditySite\(in\.lr\) && in\.b == 0', 'IsValiditySite(in.lr) && in.b == 1'),
    ('strike_force_c', r'in\.c == 0 && in\.result == 0', 'in.c == 1 && in.result == 0'),
    ('strike_force_result', r'in\.result == 0 && in\.com_a == 0', 'in.result == 1 && in.com_a == 0'),
    ('strike_force_com_a', r'in\.com_a == 0 &&\n', 'in.com_a != 0 &&\n'),
    ('strike_force_com_d', r'in\.com_d != 0 && in\.com_d != 0xFFFFFFFFu', 'in.com_d == 0 && in.com_d != 0xFFFFFFFFu'),
    ('strike_force_referee', r'!IsRefereeRole\(in\.role_a\) && !IsRefereeRole\(in\.role_d\)', 'true'),
    ('strike_force_toggle', r'in\.auto_reverse && in\.kill_switch', '!in.auto_reverse && in.kill_switch'),
    ('strike_force_kill', r'in\.kill_switch && !in\.cpu_passive', '!in.kill_switch && !in.cpu_passive'),
    ('strike_force_passive', r'&& !in\.cpu_passive;', '&& in.cpu_passive;'),
    ('referee_roles', r'role == 4 \|\| role == 5', 'role == 3 || role == 5'),
    ('strike_forced_text', r'"auto reverse strike forced: a="', '"auto reverse strike forced: b="'),
    ('strike_forced_summary', r'", strike-forced "', '", strike-force "'),
    # Session 164 (the grapple-freeze watchdog): the thresholds, the arm pair, the once-per-
    # episode and clock-freshness gates, and the dump / post-skip / recovered / summary lines.
    ('freeze_silence', r'kFreezeSilenceMs = 10000;', 'kFreezeSilenceMs = 1000;'),
    # Session 166: the dump tier past the quiet tier, and the pose-still comparison.
    ('freeze_dump_ms', r'kFreezeDumpMs = 20000;', 'kFreezeDumpMs = 10000;'),
    ('freeze_pose_still', r'a\.state == freeze_quiet_a_\.state', 'a.state != freeze_quiet_a_.state'),
    ('freeze_clock_advance', r'kFreezeClockAdvance = 300;', 'kFreezeClockAdvance = 301;'),
    ('freeze_skip_throttle', r'kFreezeSkipThrottleMs = 2000;', 'kFreezeSkipThrottleMs = 2001;'),
    ('freeze_grapple_move', r'kGrappleMove = 100;', 'kGrappleMove = 101;'),
    ('freeze_arm_pair', r'\(move_x == 323 && move_y == 772\)', '(move_x == 324 && move_y == 772)'),
    ('freeze_episode_once', r'if \(!freeze_armed_ \|\| freeze_episode_open_ \|\| clock == 0\) return "";',
     'if (!freeze_armed_ || clock == 0) return "";'),
    ('freeze_clock_fresh', r'\(now_ms - freeze_clock_changed_ms_\) > kFreezeClockFreshMs',
     '(now_ms - freeze_clock_changed_ms_) < kFreezeClockFreshMs'),
    ('freeze_dump_text', r'"freeze-watch dump: episode "', '"freeze-watch dumps: episode "'),
    ('freeze_post_skip_text', r'"freeze-watch post-skip state: moves "', '"freeze-watch post-skip states: moves "'),
    ('freeze_recovered_text', r'"freeze-watch recovered: episode "', '"freeze-watch recoverd: episode "'),
    ('freeze_summary', r'"; freeze-watch episodes "', '"; freeze-watch episode "'),
    # Session 166 (the 42040 hold probe): the hold entry, the two dispatcher sites, their
    # filters and lines, and the once-per-process announce. Log-only — the wiring checks below
    # pin the fifteenth hook, its original call, the extra tail-check original call and the
    # manifest entry, while the exactly-five-ctx.r3 check above proves no result is flipped.
    ('hold_entry', r'kHoldEntry = 0x8225B630u;', 'kHoldEntry = 0x8225B634u;'),
    ('hold_dispatcher_site', r'kHoldDispatcherSite = 0x8268A44Cu;', 'kHoldDispatcherSite = 0x8268A448u;'),
    ('dispatcher_distance_site', r'kDispatcherTailCheckSite = 0x8268A410u;',
     'kDispatcherTailCheckSite = 0x8268A414u;'),
    ('hold_site_filter_any', r'return lr == kHoldDispatcherSite;', 'return true;'),
    ('dispatcher_distance_filter_any', r'return lr == kDispatcherTailCheckSite;', 'return true;'),
    ('hold_entry_text', r'"strike hold entry from "', '"strike hold entry frm "'),
    ('hold_first_seen_text', r'"strike hold entry first seen from "', '"strike hold entry first see from "'),
    ('dispatcher_distance_text', r'"strike dispatcher distance from "', '"strike dispatcher distance frm "'),
    ('hold_announce_text', r'original result, log-only', 'original result, log-onli'),
    ('hold_announce_once', r'if \(hold_entry_announced_\) return "";', 'if (false) return "";'),
]


def check(ok, what):
    if not ok:
        problems.append(what)


def read(rel):
    with open(os.path.join(REPO, *rel.split('/')), encoding='utf-8') as f:
        return f.read()


def compiler():
    for name in ('g++', 'clang++'):
        if shutil.which(name):
            return name
    return None


def build_run(inc, tmp, tag):
    cc = compiler()
    if cc is None:
        return None, 'no C++ compiler on PATH (g++ or clang++)'
    exe = os.path.join(tmp, tag + '.exe')
    r = subprocess.run([cc, '-std=c++17', '-O0', '-I', inc, '-I', os.path.join(REPO, 'src'),
                        os.path.join(HERE, 'reversal_probe_test.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=240)
    if r.returncode != 0:
        return None, 'compile failed: ' + r.stderr[-1500:]
    r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout.replace('\r\n', '\n').strip()


def main():
    tmp = tempfile.mkdtemp(prefix='reversal_probe_')
    try:
        code, out = build_run(os.path.join(REPO, 'src'), tmp, 'honest')
        check(code == 0, 'the unit fails on the shipped core:\n%s' % out)
        if code == 0:
            print(out.splitlines()[-1] if out else '(no output)')
        caught = 0
        for plant in PLANTS:  # (name, pattern, replacement); the twin file shadows src/ (-I inc first)
            name, pat, rep = plant[:3]
            twin = os.path.join(tmp, 'twin_' + name)
            os.makedirs(twin, exist_ok=True)
            with open(os.path.join(REPO, 'src', 'reversal_probe_core.h'), encoding='utf-8') as f:
                core = f.read()
            found = re.findall(pat, core)
            if len(found) != 1:
                check(False, 'plant %s: pattern matches %d times, want 1' % (name, len(found)))
                continue
            with open(os.path.join(twin, 'reversal_probe_core.h'), 'w', encoding='utf-8') as f:
                f.write(re.sub(pat, rep, core, count=1))
            code, out = build_run(twin, tmp, 'twin_' + name)
            if code == 0:
                check(False, 'plant %s: the unit still passes with the fault in' % name)
            else:
                caught += 1
        check(caught == len(PLANTS), '%d of %d plants caught' % (caught, len(PLANTS)))

        # TEXT CHECKS: the wiring (one hook per function, in reversal_probe.h; every hook calls the original)
        hook = read('src/reversal_probe.h')
        for fn in ('sub_82655818', 'sub_825370C8', 'sub_82537040', 'sub_824EEAB8', 'sub_8254E608', 'sub_82537280', 'sub_8254ABD8', 'sub_825305A0', 'sub_8256E478', 'sub_82550920', 'sub_824F5000', 'sub_82680A20', 'sub_824F1DA0', 'sub_82686BE8', 'sub_8225B630'):
            check(len(re.findall(r'REX_HOOK_RAW\(' + fn + r'\)', hook)) == 1, 'one hook of %s in reversal_probe.h' % fn)
            check(len(re.findall(r'REX_EXTERN\(__imp__' + fn + r'\);', hook)) == 1, 'one REX_EXTERN for %s' % fn)
        check(len(re.findall(r'REX_HOOK_RAW\(', hook)) == 15, 'fifteen hooks total in reversal_probe.h')
        # Session 125: hook names are the FLAT addresses codegen emits under — the third starter was first
        # hooked under its PE name (sub_8253C080) and run #42 failed to link on __imp__sub_8253C080, which
        # no codegen defines. The PE name must not come back as a hook, an extern, or an original argument
        # (comments may still cite it — the check below only pins code, not prose).
        check(len(re.findall(r'REX_HOOK_RAW\(sub_8253C080\)', hook)) == 0 and
              len(re.findall(r'REX_EXTERN\(__imp__sub_8253C080\)', hook)) == 0 and
              'OnMoveStart(ctx, base, __imp__sub_8253C080' not in hook,
              'no hook, extern or original uses the PE name sub_8253C080 (flat sub_82537280 only)')
        # the interaction-test hook calls the original by name; the three move-start hooks pass it to OnMoveStart, which calls it;
        # the pair-assign hook calls the original by name inside OnPairAssign (exactly one call site — the Session 147
        # skip path returns before it, and its guard is pinned below); the gate hook calls it by name inside
        # OnGrappleGate; the check-B hook calls it by name inside OnCheckB (one call site, always reached);
        # the tail-check hook calls it by name inside OnTailCheck (three call sites since Session
        # 166: the dispatcher's distance check, the non-decider pass-through and the decider path
        # after the inputs are captured — checked separately below); the hold-entry hook calls it
        # by name inside OnHoldEntry (one call site, always reached)
        for fn in ('sub_82655818', 'sub_824EEAB8', 'sub_8254E608', 'sub_8254ABD8', 'sub_8256E478', 'sub_82550920', 'sub_824F5000', 'sub_824F1DA0', 'sub_8225B630'):
            check(len(re.findall(r'__imp__' + fn + r'\(ctx, base\);', hook)) == 1, 'the %s hook calls the original' % fn)
        for fn in ('sub_825370C8', 'sub_82537040', 'sub_82537280'):
            check(len(re.findall(r'OnMoveStart\(ctx, base, __imp__' + fn + r',', hook)) == 1,
                  'the %s hook passes the original to OnMoveStart' % fn)
        check(len(re.findall(r'original\(ctx, base\);', hook)) == 3,
              'OnMoveStart calls the original on both paths and OnStrikeEvaluatorStruct calls it once (S157)')
        director = read('src/situation_director.h')
        check(len(re.findall(r'#include "reversal_probe\.h"', director)) == 1,
              'situation_director.h includes reversal_probe.h (its one includer)')
        # Session 118: the human/CPU predicate is declared once (already emitted, no CONFIG entry); the probe reads
        # the trigger through the input override; and the probe's one write is the Session 119 force alone.
        check(len(re.findall(r'REX_EXTERN\(__imp__sub_825A0B50\);', hook)) == 1,
              'one REX_EXTERN for sub_825A0B50 in reversal_probe.h')
        check(len(re.findall(r'RightTriggerNow\(\)', hook)) == 1, 'the probe reads RT through RightTriggerNow()')
        check(len(re.findall(r'#include "cheats\.h"', hook)) == 1,
              'reversal_probe.h includes cheats.h (the AUTO REVERSE switch)')
        # Session 119 + Session 120: exactly two assignments to the hook context (ctx.r3.u32 = 1), one per
        # force — the handler force (Session 119) and the dispatcher-gate force (Session 120) — and each sits
        # in its guarded force branch (the original said 0, the reverser is human, the toggle is on);
        # ctx.lr is never assigned.
        # Session 137 (beta.2, the CPU block): two more assignments (ctx.r3.u32 = 0), one per block — the
        # handler block and the counter-site block — each in its guarded block branch (the original said 1,
        # the reverser is CPU, the toggle is on).
        # Session 164 (the narrow strike force): one more assignment (ctx.r3.u32 = 1) in the validity
        # branch, guarded by StrikeValidityForce (the exact b=0 c=0 strike-routing shape, host-tested
        # condition by condition in the unit). Five assignments total, three of value 1 and two of
        # value 0; a sixth of either value, or a force outside its guard, fails this check.
        check(len(re.findall(r'ctx\.r3(\.u32|\.u64|\.s32|\.s64)?\s*=(?!=)', hook)) == 5,
              'exactly five assignments to ctx.r3 in reversal_probe.h (the Session 119 + 120 + 164 forces and the two Session 137 blocks)')
        check(len(re.findall(r'ctx\.r3\.u32 = 1;', hook)) == 3, 'all three force assignments are ctx.r3.u32 = 1')
        check(len(re.findall(r'ctx\.r3\.u32 = 0;', hook)) == 2, 'both block assignments are ctx.r3.u32 = 0')
        check(not re.search(r'ctx\.lr(\.u32|\.u64|\.s32|\.s64)?\s*=(?!=)', hook),
              'the probe never assigns to ctx.lr')
        # Session 134: the reverser is a (test r3), not d — the guard reads com_a. S119 wrote com_d and
        # the force helped the CPU instead of the user from beta.4 to beta.9.
        check(re.search(r'if \(result == 0 && com_a == 0 && cheats::g_auto_reverse\.load\(std::memory_order_acquire\)\) \{\s*\n\s*ctx\.r3\.u32 = 1;',
                        hook) is not None,
              'the handler force assignment sits in the guarded branch (result 0, human reverser, toggle on)')
        check(re.search(r'if \(result == 0 && IsDispatcherGateSite\(lr\) && com == 0 && cheats::g_auto_reverse\.load\(std::memory_order_acquire\)\) \{\s*\n\s*ctx\.r3\.u32 = 1;',
                        hook) is not None,
              'the gate force assignment sits in the guarded branch (result 0, dispatcher site, human partner, toggle on)')
        # Session 137 (beta.2, the CPU block): the mirror of the two forces — a 1 flipped to 0 for a CPU
        # reverser, toggle on — at the handler and at the counter site. Each assignment sits in its guarded
        # branch; a block with the wrong guard (a human reverser, a 0 result, the toggle unread) fails here.
        check(re.search(r'if \(result == 1 && com_a != 0 && cheats::g_auto_reverse\.load\(std::memory_order_acquire\)\) \{\s*\n\s*ctx\.r3\.u32 = 0;',
                        hook) is not None,
              'the handler block assignment sits in the guarded branch (result 1, CPU reverser, toggle on)')
        check(hook.count('if (result == 1 && com_a != 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {') == 2,
              'both block branches (handler + counter site) carry the same guard (result 1, CPU reverser, toggle on)')
        check('} else if (IsCounterSite(lr)) {' in hook,
              'OnInteractionTest routes the counter site through its own branch')
        check('CounterBlockedText(a, ReadU32(kMatchClock))' in hook,
              'the counter-site branch logs the blocked line with the counter-site text')
        # Session 122 (the strike probe): OnMoveStart logs every base-move start (move < 1000) with the
        # every-hit line, and the cheats tick samples RT once per frame and logs only a rising edge.
        check(re.search(r'if \(move < 1000\) \{\s*\n\s*REXLOG_INFO\("\[wwe2k14\]\[reversal-probe\] \{\}", '
                        r'MoveStartEveryHitText\(fn, move, ch, target, variant, lr\)\);',
                        hook) is not None,
              'OnMoveStart logs every base-move start (move < 1000) with the every-hit line')
        tick = read('src/cheats_tick.h')
        check(len(re.findall(r'wwe2k14::RightTriggerNow\(\)', tick)) == 1,
              'the cheats tick samples RT through RightTriggerNow() once per frame')
        check(re.search(r'if \(prev_rt <= 0 && now > 0 && clock != 0\)', tick) is not None,
              'the tick logs only a rising RT edge in a match (0 -> >0, nonzero clock)')
        check('reversal_probe::RTEdgeText(now, clock)' in tick,
              'the tick logs the edge with RTEdgeText (rt + match clock)')
        # Session 124 (beta.7, the post-edge window + third starter): OnMoveStart logs every in-window move
        # start (any id) with the edge-window line, and the tick records each RT edge into the probe session
        # (same rising-edge condition as the log line above).
        check(re.search(r'\} else if \(Session\(\)\.InEdgeWindow\(clock\)\) \{\s*\n\s*REXLOG_INFO\("\[wwe2k14\]\[reversal-probe\] \{\}",\s*\n\s*MoveStartEdgeWindowText\(fn, move, ch, target, variant, lr, Session\(\)\.EdgeAge\(clock\)\)\);',
                        hook) is not None,
              'OnMoveStart logs every in-window move start (any id) with the edge-window line')
        check('reversal_probe::Session().NoteEdge(clock)' in tick,
              'the tick records each RT edge into the probe session (NoteEdge, same edge condition)')
        # Session 130 (beta.8, the validity-site liveness probe): OnInteractionTest routes the
        # validity site (lr 0x8267D350) through its own branch — the session's ValidityCall
        # (counters + first-seen + result-0 examples) and the unchanged NONZERO line. Session 164
        # adds the one narrow force at the end of the branch (checked below); the probe lines
        # before it still log the original result.
        check('} else if (IsValiditySite(lr)) {' in hook,
              'OnInteractionTest routes the validity site through its own branch')
        check('s.ValidityCall(b, c, result, a, d, e, clock)' in hook,
              'the validity branch feeds the call to the session (counters + first-seen + examples)')
        check(hook.count('NonzeroTestText(lr, a, b, c, d, e, result)') == 3,
              'the validity, counter-site and generic branches log a NONZERO every hit')
        # Session 144 (beta.4) + Session 147 (beta.5): the new-site probe (its own test branch + its
        # own gate branch, every hit), the check-B hook (flat sub_8254ABD8, filtered to the decider's
        # two return addresses, log-only), and the pair block for real (OnPairAssign skips the
        # original for a would-skip counter pair while AUTO REVERSE is on). The exactly-five-ctx.r3
        # check above proves the skip needs no context write; the checks below pin the skip guard
        # itself (would-skip decision AND toggle), the skipped log line, and the single original
        # call site sitting after the skip branch. The beta.4 decider-entry hook is dead (session
        # 064: the entry has no caller, execution arrives by fall-through) and must stay gone — from
        # the hook, the core and the manifest — so it cannot creep back as a silent no-op.
        check('} else if (IsNewSite(lr)) {' in hook,
              'OnInteractionTest routes the new site through its own branch')
        check('NewSiteText(lr, a, b, c, d, e, result)' in hook,
              'the new-site branch logs every test call with the new-site text (0 included)')
        check('if (IsNewSiteGate(lr)) {' in hook,
              'OnGrappleGate routes the new-site gate through its own branch')
        check('REX_HOOK_RAW(sub_8254ABD8) { wwe2k14::reversal_probe::OnCheckB(ctx, base); }' in hook,
              'the check-B hook is the flat entry sub_8254ABD8 (PE 0x8254F9D8, not a PE name)')
        check('if (IsCheckBDeciderSite(lr)) {' in hook,
              'OnCheckB logs only the decider\'s two check-B calls (LR filter)')
        check('CheckBInputText(lr, struct_ptr, d, a, ReadMoveId(d), ReadMoveId(a), stack_arg, r30)' in hook,
              'OnCheckB logs the decider inputs (struct, d/a moves, stack arg, r30)')
        # Session 150 (the beta.6 silence): the check-B announce and first-seen sit BEFORE the LR
        # filter (session 066 was silent and the announce inside the filter proved nothing), and the
        # tail-check hook covers every decider path with the same liveness rule.
        check(hook.index('s.CheckBAnnounce()') < hook.index('if (IsCheckBDeciderSite(lr)) {'),
              'the check-B announce sits before the LR filter (liveness, S150)')
        check(hook.index('NoteCheckBSite(lr)') < hook.index('if (IsCheckBDeciderSite(lr)) {'),
              'the check-B first-seen sits before the LR filter (liveness, S150)')
        check('REX_HOOK_RAW(sub_825305A0) { wwe2k14::reversal_probe::OnTailCheck(ctx, base); }' in hook,
              'the tail-check hook is the flat entry sub_825305A0 (PE 0x825353A0, not a PE name)')
        check(hook.index('s.TailCheckAnnounce()') < hook.index('if (!IsTailCheckDeciderSite(lr)) {'),
              'the tail-check announce sits before the LR filter (liveness, S150)')
        check(hook.index('NoteTailCheckSite(lr)') < hook.index('if (!IsTailCheckDeciderSite(lr)) {'),
              'the tail-check first-seen sits before the LR filter (liveness, S150)')
        check(len(re.findall(r'__imp__sub_825305A0\(ctx, base\);', hook)) == 3,
              'the tail-check hook calls the original on all three paths (dispatcher distance, pass-through and decider, S166)')
        check('TailCheckText(lr, struct_ptr, d, a, d_move, a_move, r28, r29, stack_arg, r30, uint32_t(ctx.r3.u64))' in hook,
              'OnTailCheck logs the final r28/r29 and the result after the original runs')
        # Session 154 (the strike hunt): three log-only gate probes — the 523 eligibility
        # predicate, its paired value function, and the 444/457 switch caller. Announce and
        # first-seen before any filter, original always runs, and the exactly-five-ctx.r3 check
        # above proves no return is flipped in this round.
        check('REX_HOOK_RAW(sub_8256E478) { wwe2k14::reversal_probe::OnStrikePredicate(ctx, base); }' in hook,
              'the strike predicate hook is the flat entry sub_8256E478 (PE 0x82573278, not a PE name)')
        check(hook.index('s.StrikePredicateAnnounce()') < hook.index('if (human_involved || IsStrike523Site(lr))'),
              'the strike predicate announce sits before the detail filter (liveness, S154)')
        check(hook.index('NoteStrikePredicateSite(lr)') < hook.index('if (human_involved || IsStrike523Site(lr))'),
              'the strike predicate first-seen sits before the detail filter (liveness, S154)')
        check('StrikePredicateText(lr, attacker, com_attacker, attacker_move, reverser, com_reverser,' in hook,
              'OnStrikePredicate logs attacker/reverser roles and the original result')
        check('REX_HOOK_RAW(sub_82550920) { wwe2k14::reversal_probe::OnStrikePairValue(ctx, base); }' in hook,
              'the strike pair-value hook is the flat entry sub_82550920 (PE 0x82555720, not a PE name)')
        check(hook.index('s.StrikePairValueAnnounce()') < hook.index('if (com == 0)\n    REXLOG_INFO("[wwe2k14][reversal-probe] {}", StrikePairValueText'),
              'the strike pair-value announce sits before the detail filter (liveness, S154)')
        check(hook.index('NoteStrikePairValueSite(lr)') < hook.index('StrikePairValueText(lr, ch, com, move, mode, clock, result)'),
              'the strike pair-value first-seen sits before the detail line (liveness, S154)')
        check('REX_HOOK_RAW(sub_824F5000) { wwe2k14::reversal_probe::OnStrikeSwitchCaller(ctx, base); }' in hook,
              'the strike switch-caller hook is the flat entry sub_824F5000 (PE 0x824F9E00, not a PE name)')
        check(hook.index('s.StrikeSwitchCallerAnnounce()') < hook.index('StrikeSwitchCallerText(lr, reverser, com_reverser, reverser_move, attacker, com_attacker,'),
              'the strike switch-caller announce sits before the detail line (liveness, S154)')
        check(hook.index('NoteStrikeSwitchCallerSite(lr)') < hook.index('StrikeSwitchCallerText(lr, reverser, com_reverser, reverser_move, attacker, com_attacker,'),
              'the strike switch-caller first-seen sits before the detail line (liveness, S154)')
        # Session 157 (the upstream strike hunt): three log-only evaluator entries — the 523B
        # entry and the sub-evaluator chain head (struct in r3, shared shape, original passed in
        # like the move starters) and the 523A function (char + character-table index, its own
        # shape, original called by name above). Announce and first-seen before the human filter,
        # and the validity detail feeds the session from the validity branch. The exactly-five
        # ctx.r3 check above proves no evaluator result is written back. The 523C/523D function
        # (flat 0x826BD750) is GAP-after in .pdata and must stay unhooked and unlisted until its
        # emitted symbol is proven whole.
        for fn, kind in (('sub_82680A20', 'k523B'), ('sub_82686BE8', 'kChain')):
            check('OnStrikeEvaluatorStruct(ctx, base, __imp__%s,' % fn in hook and
                  'StrikeEvaluator::%s' % kind in hook,
                  'the %s hook passes the original to OnStrikeEvaluatorStruct (%s)' % (fn, kind))
        check('REX_HOOK_RAW(sub_824F1DA0) { wwe2k14::reversal_probe::OnStrikeEvaluator523A(ctx, base); }' in hook,
              'the 523A hook is the flat entry sub_824F1DA0 (PE 0x824F6BA0, not a PE name)')
        check(hook.index('s.StrikeEvaluatorAnnounce(kind)') < hook.index('StrikeEvaluatorText(StrikeEvaluatorLabel(kind)'),
              'the struct-evaluator announce sits before the detail line (liveness, S157)')
        check(hook.index('NoteStrikeEvaluatorSite(lr)') < hook.index('StrikeEvaluatorText(StrikeEvaluatorLabel(kind)'),
              'the struct-evaluator first-seen sits before the detail line (liveness, S157)')
        check(hook.index('s.StrikeEvaluatorAnnounce(StrikeEvaluator::k523A)') <
              hook.index('StrikeEvaluator523AText(lr, ch, com_ch, ch_move, index, index_char,'),
              'the 523A announce sits before the detail line (liveness, S157)')
        check('s.ValidityDetail(lr, a, com_a, a_move, d, com_d, d_move, b, c, e, result, clock)' in hook,
              'the validity branch feeds every call to the session detail (deduped per burst, S157)')
        # Session 164 (the narrow strike force): the validity branch flips only through the core
        # guard, after the beta.1 probe lines logged the original result; the kill switch is
        # declared in the hook and defined default-on in its crc32 shard (cvars_5.cpp).
        check(re.search(r'if \(StrikeValidityForce\(force_in\)\) \{\s*\n\s*ctx\.r3\.u32 = 1;',
                        hook) is not None,
              'the strike force assignment sits in the StrikeValidityForce guard (S164)')
        check('StrikeValidityForcedText(a, a_move, d, d_move, clock)' in hook,
              'every strike force logs its own line (S164)')
        check(hook.index('s.ValidityDetail(') < hook.index('if (StrikeValidityForce(force_in))'),
              'the beta.1 validity detail logs the original result before the force (S164)')
        check(len(re.findall(r'REXCVAR_DECLARE\(bool, wwe2k14_strike_validity_force\);', hook)) == 1,
              'one kill-switch declaration in reversal_probe.h (S164)')
        check('REXCVAR_DEFINE_BOOL(wwe2k14_strike_validity_force, true, "wwe2k14",' in read('src/cvars/cvars_5.cpp'),
              'the kill switch is defined default on in cvars_5.cpp (S164)')
        check('sub_826BD750' not in hook and '0x826BD750 = {}' not in read('wwe2k14_manifest.toml'),
              'the GAP-after 523C/523D function stays unhooked and unlisted (S157)')
        check('const bool classified = family != PairBlockFamily::kNotCounter && family != PairBlockFamily::kNever;' in hook,
              'OnPairAssign classifies before deciding (never-block and non-counter pairs pass through)')
        check('if (would_skip && cheats::g_auto_reverse.load(std::memory_order_acquire)) {' in hook,
              'the pair skip sits in its guarded branch (would-skip decision and AUTO REVERSE on)')
        check('PairBlockSkippedText(family, move_x, move_y, a, com_a, lr, ReadMoveId(a), ReadMoveId(b),' in hook,
              'OnPairAssign logs every actual skip with the skipped text')
        check('PairBlockText(family, move_x, move_y, a, com_a, lr, ReadMoveId(a), ReadMoveId(b))' in hook,
              'OnPairAssign still logs the would-skip/would-keep classification when it does not skip')
        check(hook.index('PairBlockSkippedText(') < hook.index('__imp__sub_824EEAB8(ctx, base);'),
              'the skip branch returns before the pair-assign original call site')
        # Session 164 (the grapple-freeze watchdog): log-only, no new hook. The cheats tick
        # drives FreezeTick before its idle return (so it runs with every cheat off), the
        # announce sits before the clock filter in the tick, the move-start and pair-assign
        # hooks note their activity after the original, and the skip branch leaves the
        # post-skip state line. The exactly-four-ctx.r3 check above proves no return is
        # flipped and no context write was added by this round.
        check('reversal_probe::FreezeTick(ctx, base);' in tick,
              'the cheats tick drives the freeze watchdog once a frame')
        check(tick.index('reversal_probe::FreezeTick(ctx, base);') <
              tick.index('if (!AnyOn() && !g_runtime.passive_applied'),
              'the freeze watchdog tick sits before the cheats idle return (runs with every cheat off)')
        check(hook.index('s.FreezeAnnounce()') < hook.index('if (clock == 0 || !s.freeze_armed())'),
              'the freeze-watch announce sits before the clock filter (liveness, S164)')
        check(hook.count('Session().FreezeNoteMove(FreezeNowMs(),') == 2,
              'both move-start paths note watchdog activity after the original')
        check('Session().FreezeNotePair(now_ms, clock, a, b, move_x, move_y, lr, true, true, com_a)' in hook,
              'the pair-skip branch notes the skip as watchdog activity (armed, com_a known)')
        check('Session().FreezeNotePair(FreezeNowMs(), ReadU32(kMatchClock), a, b, move_x,' in hook,
              'the assigned-pair path notes watchdog activity after the original')
        check('Session().FreezePostSkip(now_ms, clock, com_a, lr, ReadFreezeCharState(a),' in hook,
              'the pair-skip branch leaves the post-skip state line for both chars')
        check('state.state = ReadU32(ch + 0x4C4);' in hook and 'state.f164 = ReadU32(ch + 0x164);' in hook and
              'state.f3a4 = ReadU32(ch + 0x3A4);' in hook,
              'the freeze char state reads only the proven fields (0x4C4 state, 0x164/0x3A4 decider inputs)')
        # Session 166 (the 42040 hold probe): one log-only hold-entry hook plus the dispatcher's
        # distance check inside OnTailCheck. Announce and first-seen before the human detail
        # filter, the original always runs (pinned by the call-site counts above), and the
        # exactly-five-ctx.r3 check proves neither result is written back.
        check('REX_HOOK_RAW(sub_8225B630) { wwe2k14::reversal_probe::OnHoldEntry(ctx, base); }' in hook,
              'the hold hook is the flat entry sub_8225B630 (PE 0x82260430, not a PE name, S166)')
        check(hook.index('s.HoldEntryAnnounce()') < hook.index('HoldEntryText(lr, a, com_a, a_move,'),
              'the hold announce sits before the detail line (liveness, S166)')
        check(hook.index('NoteHoldEntrySite(lr)') < hook.index('HoldEntryText(lr, a, com_a, a_move,'),
              'the hold first-seen sits before the detail line (liveness, S166)')
        check('HoldEntryText(lr, a, com_a, a_move, b, com_b, b_move, move, variant, flag, clock, result)' in hook,
              'OnHoldEntry logs both chars, the move, variant, flag and the original result (S166)')
        check(hook.index('if (IsDispatcherTailCheckSite(lr)) {') <
              hook.index('if (!IsTailCheckDeciderSite(lr)) {'),
              'the dispatcher distance branch sits before the decider filter (S166)')
        check('DispatcherTailCheckText(lr, a, com_a, a_move, b, com_b, b_move, clock, result)' in hook,
              'OnTailCheck logs the dispatcher distance check with both chars and the result (S166)')
        core = read('src/reversal_probe_core.h')
        manifest = read('wwe2k14_manifest.toml')
        check('sub_8268C2E8' not in hook and 'sub_8268C2E8' not in core and '0x8268C2E8' not in manifest,
              'the dead decider-entry hook stays gone (no hook, extern, constant or manifest entry)')
        check('OnDeciderInput' not in hook and 'DeciderInputText' not in core,
              'the dead decider-input code stays gone')
        check(len(re.findall(r'^0x8254ABD8 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for check B (0x8254ABD8, the gate/starter precedent)')
        check(len(re.findall(r'^0x825305A0 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the tail-check (0x825305A0, the gate/starter/check-B precedent)')
        check(len(re.findall(r'^0x8256E478 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the strike predicate (0x8256E478, the same precedent)')
        check(len(re.findall(r'^0x82550920 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the strike pair-value (0x82550920, the same precedent)')
        check(len(re.findall(r'^0x824F5000 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the strike switch caller (0x824F5000, the same precedent)')
        check(len(re.findall(r'^0x82680A20 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the 523B evaluator (0x82680A20, the same precedent)')
        check(len(re.findall(r'^0x824F1DA0 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the 523A function (0x824F1DA0, the same precedent)')
        check(len(re.findall(r'^0x82686BE8 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the sub-evaluator chain (0x82686BE8, the same precedent)')
        check(len(re.findall(r'^0x8225B630 = \{\}', manifest, re.M)) == 1,
              'one manifest entry for the hold entry (0x8225B630, the same precedent, S166)')
        script = read('src/input_script.h')
        check(len(re.findall(r'inline int RightTriggerNow\(\) \{', script)) == 1,
              'one RightTriggerNow() in input_script.h')
        check('XamInputGetStateOverride(0, 0, ppc_ptr_t<rex::input::X_INPUT_STATE>::from_host(&state))' in script,
              'RightTriggerNow() polls the same override the game polls')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if problems:
        print('FAILED:')
        for p in problems:
            print('  - ' + p)
        return 1
    print('reversal probe: unit + %d plants + wiring checks passed' % len(PLANTS))
    return 0


if __name__ == '__main__':
    sys.exit(main())
