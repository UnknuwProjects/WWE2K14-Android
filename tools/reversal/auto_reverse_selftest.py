"""The check of src/auto_reverse_core.h (Auto Reverse: the sites, the pair classification
and the force guards) and of the hook wiring in src/auto_reverse.h.

    py -I tools/reversal/auto_reverse_selftest.py

Compiles tools/reversal/auto_reverse_test.cpp against src/ (g++, else clang++) and runs it;
then each PLANTED TWIN (a copy of the core with one fault, in a temp folder) must make it
fail. TEXT CHECKS pin the wiring: exactly the three feature hooks, each calling the original
(the pair-assign skip path excepted, whose guard is pinned instead), exactly five guarded
assignments to ctx.r3 and none to ctx.lr, the kill switch declared once and defined default
on, and the manifest keeping the feature entries while the diagnostic entries stay gone.
Exit 0 = all passed.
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

# (name, pattern, replacement): each must match exactly once in src/auto_reverse_core.h and
# make the unit FAIL. The strike-force plants break one guard condition each, so the exact
# b=0 c=0 shape stays pinned condition by condition.
PLANTS = [
    ('handler_site', r'kHandlerSite = 0x825517B0u;', 'kHandlerSite = 0x825517B4u;'),
    ('gate_site', r'kDispatcherGateSite = 0x826BE770u;', 'kDispatcherGateSite = 0x826BE774u;'),
    ('validity_site', r'kValiditySite = 0x8267D350u;', 'kValiditySite = 0x8267D354u;'),
    ('counter_site', r'kCounterSite = 0x825D5F30u;', 'kCounterSite = 0x825D5F34u;'),
    ('match_clock', r'kMatchClock = 0x836F3928u;', 'kMatchClock = 0x836F392Cu;'),
    ('blocked_text', r'"auto reverse blocked: a=" \+ Hex\(a\) \+ " \(cpu\) reverses d="',
     '"auto reverse blocked: a=" + Hex(a) + " (cpu) reverses e="'),
    ('counter_blocked_text', r'"auto reverse blocked: a=" \+ Hex\(a\) \+ " \(cpu\) site 0x825D5F30 clock "',
     '"auto reverse blocked: a=" + Hex(a) + " (cpu) site 0x825D5F34 clock "'),
    ('case3_782', r'case 782: case 783:', 'case 781: case 783:'),
    ('reversal_pair', r'return move_x == 362 && move_y == 772;', 'return move_x == 363 && move_y == 772;'),
    ('pair_family_a', r'move_x == 595 \|\| move_x == 596 \|\| move_x == 207 \|\| move_x == 444 \|\| move_x == 451 \|\| move_x == 457',
     'move_x == 594 || move_x == 596 || move_x == 207 || move_x == 444 || move_x == 451 || move_x == 457'),
    ('pair_family_a_451', r'move_x == 444 \|\| move_x == 451', 'move_x == 444 || move_x == 452'),
    ('pair_family_a_new', r'move_x == 208 \|\| move_x == 523 \|\| move_x == 524',
     'move_x == 209 || move_x == 523 || move_x == 524'),
    ('pair_never', r'if \(move_x == 772 \|\| move_x == 323\)', 'if (move_x == 772 || move_x == 324)'),
    ('pair_block_skip_a', r'case PairBlockFamily::kFamilyA: return com_a != 0;',
     'case PairBlockFamily::kFamilyA: return com_a == 0;'),
    ('pair_block_skip_b', r'case PairBlockFamily::kFamilyB: return com_a == 0;',
     'case PairBlockFamily::kFamilyB: return com_a != 0;'),
    ('pair_block_skipped_text', r'"pair block skipped: moves "', '"pair block skiped: moves "'),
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
    ('role_offset', r'kCharRoleOff = 3720;', 'kCharRoleOff = 3724;'),
    ('strike_forced_text', r'"auto reverse strike forced: a="', '"auto reverse strike forced: b="'),
    ('summary_text', r'"auto reverse match summary: forced "', '"auto reverse match summari: forced "'),
    ('summary_silent', r'if \(forced_ == 0 && skipped_ == 0 && strike_forced_ == 0\) return "";',
     'if (false) return "";'),
    ('boundary_dir', r'if \(last_clock_ > 0 && clock < last_clock_\) \{', 'if (last_clock_ > 0 && clock > last_clock_) {'),
    ('forced_count', r'void NoteForced\(\) \{\n    const std::lock_guard<std::mutex> lock\(mutex_\);\n    \+\+forced_;',
     'void NoteForced() {\n    const std::lock_guard<std::mutex> lock(mutex_);\n    ++skipped_;'),
    ('skipped_count', r'void NoteSkipped\(\) \{\n    const std::lock_guard<std::mutex> lock\(mutex_\);\n    \+\+skipped_;',
     'void NoteSkipped() {\n    const std::lock_guard<std::mutex> lock(mutex_);\n    ++forced_;'),
    ('strike_forced_count',
     r'void NoteStrikeForced\(\) \{\n    const std::lock_guard<std::mutex> lock\(mutex_\);\n    \+\+strike_forced_;',
     'void NoteStrikeForced() {\n    const std::lock_guard<std::mutex> lock(mutex_);\n    ++forced_;'),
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
                        os.path.join(HERE, 'auto_reverse_test.cpp'), '-o', exe],
                       capture_output=True, text=True, timeout=240)
    if r.returncode != 0:
        return None, 'compile failed: ' + r.stderr[-1500:]
    r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
    return r.returncode, r.stdout.replace('\r\n', '\n').strip()


def main():
    tmp = tempfile.mkdtemp(prefix='auto_reverse_')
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
            with open(os.path.join(REPO, 'src', 'auto_reverse_core.h'), encoding='utf-8') as f:
                core = f.read()
            found = re.findall(pat, core)
            if len(found) != 1:
                check(False, 'plant %s: pattern matches %d times, want 1' % (name, len(found)))
                continue
            with open(os.path.join(twin, 'auto_reverse_core.h'), 'w', encoding='utf-8') as f:
                f.write(re.sub(pat, rep, core, count=1))
            code, out = build_run(twin, tmp, 'twin_' + name)
            if code == 0:
                check(False, 'plant %s: the unit still passes with the fault in' % name)
            else:
                caught += 1
        check(caught == len(PLANTS), '%d of %d plants caught' % (caught, len(PLANTS)))

        # TEXT CHECKS: the wiring. Exactly the three feature hooks, one extern each, and the
        # human/CPU predicate declared once (already emitted, no manifest entry).
        hook = read('src/auto_reverse.h')
        for fn in ('sub_82655818', 'sub_824EEAB8', 'sub_8254E608'):
            check(len(re.findall(r'REX_HOOK_RAW\(' + fn + r'\)', hook)) == 1,
                  'one hook of %s in auto_reverse.h' % fn)
            check(len(re.findall(r'__imp__' + fn + r'\(ctx, base\);', hook)) == 1,
                  'the %s hook calls the original once' % fn)
        check(len(re.findall(r'REX_HOOK_RAW\(', hook)) == 3, 'three hooks total in auto_reverse.h')
        check(len(re.findall(r'REX_EXTERN\(__imp__sub_825A0B50\);', hook)) == 1,
              'one REX_EXTERN for sub_825A0B50 in auto_reverse.h')
        check(len(re.findall(r'#include "cheats\.h"', hook)) == 1,
              'auto_reverse.h includes cheats.h (the AUTO REVERSE switch)')
        director = read('src/situation_director.h')
        check(len(re.findall(r'#include "auto_reverse\.h"', director)) == 1,
              'situation_director.h includes auto_reverse.h (its one includer)')

        # Exactly five assignments to the hook context: the handler, gate and strike forces
        # (ctx.r3.u32 = 1) and the handler and counter-site blocks (ctx.r3.u32 = 0), each in
        # its guarded branch. ctx.lr is never assigned.
        check(len(re.findall(r'ctx\.r3(\.u32|\.u64|\.s32|\.s64)?\s*=(?!=)', hook)) == 5,
              'exactly five assignments to ctx.r3 in auto_reverse.h')
        check(len(re.findall(r'ctx\.r3\.u32 = 1;', hook)) == 3, 'all three force assignments are ctx.r3.u32 = 1')
        check(len(re.findall(r'ctx\.r3\.u32 = 0;', hook)) == 2, 'both block assignments are ctx.r3.u32 = 0')
        check(not re.search(r'ctx\.lr(\.u32|\.u64|\.s32|\.s64)?\s*=(?!=)', hook),
              'the hooks never assign to ctx.lr')
        # The reverser is a (test r3), not d: the handler guard reads com_a.
        check(re.search(r'if \(result == 0 && com_a == 0 && cheats::g_auto_reverse\.load\(std::memory_order_acquire\)\) \{\s*\n\s*ctx\.r3\.u32 = 1;',
                        hook) is not None,
              'the handler force sits in its guarded branch (result 0, human reverser, toggle on)')
        check(re.search(r'if \(result == 0 && IsDispatcherGateSite\(lr\) && com == 0 && cheats::g_auto_reverse\.load\(std::memory_order_acquire\)\) \{\s*\n\s*ctx\.r3\.u32 = 1;',
                        hook) is not None,
              'the gate force sits in its guarded branch (result 0, dispatcher site, human partner, toggle on)')
        check(hook.count('if (result == 1 && com_a != 0 && cheats::g_auto_reverse.load(std::memory_order_acquire)) {') == 2,
              'both block branches (handler + counter site) carry the same guard (result 1, CPU reverser, toggle on)')
        check('} else if (IsCounterSite(lr)) {' not in hook and 'if (IsCounterSite(lr)) {' in hook,
              'OnInteractionTest routes the counter site through its own branch')
        check('CounterBlockedText(a, ReadU32(kMatchClock))' in hook,
              'the counter-site branch logs the blocked line with the counter-site text')
        check('if (IsValiditySite(lr)) {' in hook,
              'OnInteractionTest routes the validity site through its own branch')
        check(re.search(r'if \(StrikeValidityForce\(force_in\)\) \{\s*\n\s*ctx\.r3\.u32 = 1;',
                        hook) is not None,
              'the strike force assignment sits in the StrikeValidityForce guard')
        check('StrikeValidityForcedText(a, ReadMoveId(a), d, ReadMoveId(d), ReadU32(kMatchClock))' in hook,
              'every strike force logs its own line')
        check(len(re.findall(r'REXCVAR_DECLARE\(bool, wwe2k14_strike_validity_force\);', hook)) == 1,
              'one kill-switch declaration in auto_reverse.h')
        check('REXCVAR_DEFINE_BOOL(wwe2k14_strike_validity_force, true, "wwe2k14",' in read('src/cvars/cvars_5.cpp'),
              'the kill switch is defined default on in cvars_5.cpp')
        # The pair skip: classified pairs only, would-skip decision and toggle, the skipped
        # line, and the single original call site after the skip branch.
        check('const bool classified = family != PairBlockFamily::kNotCounter && family != PairBlockFamily::kNever;' in hook,
              'OnPairAssign classifies before deciding (never-block and non-counter pairs pass through)')
        check('if (classified && cheats::g_auto_reverse.load(std::memory_order_acquire)) {' in hook,
              'the pair skip reads the human/CPU word only for a classified pair with the toggle on')
        check('if (PairBlockWouldSkip(family, com_a)) {' in hook,
              'the skip itself sits in the would-skip decision')
        check('PairBlockSkippedText(family, move_x, move_y, a, com_a, lr, ReadMoveId(a), ReadMoveId(b),' in hook,
              'OnPairAssign logs every actual skip with the skipped text')
        check(hook.index('PairBlockSkippedText(') < hook.index('__imp__sub_824EEAB8(ctx, base);'),
              'the skip branch returns before the pair-assign original call site')

        # The manifest keeps the feature entries (the interaction test, the gate, the tip
        # getter) and none of the diagnostic ones. The pair assignment needs no entry:
        # codegen already emits its thunk.
        manifest = read('wwe2k14_manifest.toml')
        for addr, what in (('0x82655818', 'the interaction test'), ('0x8254E608', 'the grapple gate'),
                           ('0x8281C4D0', 'the loading-text getter')):
            check(len(re.findall(r'^' + addr + r' = \{\}', manifest, re.M)) == 1,
                  'one manifest entry for %s (%s)' % (what, addr))
        for addr in ('0x825370C8', '0x82537040', '0x82537280', '0x8254ABD8', '0x825305A0', '0x8256E478',
                     '0x82550920', '0x824F5000', '0x82680A20', '0x824F1DA0', '0x82686BE8', '0x8225B630',
                     '0x825B3A00', '0x82796C70', '0x82796540', '0x826BD750', '0x8268C2E8'):
            check(not re.search(r'^' + addr + r' = \{\}', manifest, re.M),
                  'no manifest entry for %s (diagnostic or unproven)' % addr)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if problems:
        print('FAILED:')
        for p in problems:
            print('  - ' + p)
        return 1
    print('auto reverse: unit + %d plants + wiring checks passed' % len(PLANTS))
    return 0


if __name__ == '__main__':
    sys.exit(main())
