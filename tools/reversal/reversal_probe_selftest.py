"""The check of src/reversal_probe_core.h (the Auto Reverse hunt's probe: the constants, the filters and the log lines).

    py -I tools/reversal/reversal_probe_selftest.py

Compiles tools/reversal/reversal_probe_test.cpp against src/ (g++, else clang++) and runs it; then each PLANTED TWIN
(a copy of the core with one fault, in a temp folder) must make it fail. TEXT CHECKS pin the wiring: one hook of each of
sub_82655818 / sub_825370C8 / sub_82537040 / sub_824EEAB8 in src/*.h, in src/reversal_probe.h; every hook calls the original;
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
        for fn in ('sub_82655818', 'sub_825370C8', 'sub_82537040', 'sub_824EEAB8'):
            check(len(re.findall(r'REX_HOOK_RAW\(' + fn + r'\)', hook)) == 1, 'one hook of %s in reversal_probe.h' % fn)
            check(len(re.findall(r'REX_EXTERN\(__imp__' + fn + r'\);', hook)) == 1, 'one REX_EXTERN for %s' % fn)
        check(len(re.findall(r'REX_HOOK_RAW\(', hook)) == 4, 'four hooks total in reversal_probe.h')
        # the interaction-test hook calls the original by name; the two move-start hooks pass it to OnMoveStart, which calls it;
        # the pair-assign hook calls the original by name inside OnPairAssign
        for fn in ('sub_82655818', 'sub_824EEAB8'):
            check(len(re.findall(r'__imp__' + fn + r'\(ctx, base\);', hook)) == 1, 'the %s hook calls the original' % fn)
        for fn in ('sub_825370C8', 'sub_82537040'):
            check(len(re.findall(r'OnMoveStart\(ctx, base, __imp__' + fn + r',', hook)) == 1,
                  'the %s hook passes the original to OnMoveStart' % fn)
        check(len(re.findall(r'original\(ctx, base\);', hook)) == 2, 'OnMoveStart calls the original on both paths')
        director = read('src/situation_director.h')
        check(len(re.findall(r'#include "reversal_probe\.h"', director)) == 1,
              'situation_director.h includes reversal_probe.h (its one includer)')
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
