# The reversal probe is dead on the phone — diagnosis

v0.6.7, runs 020 and 021. The user reversed once in a match; the probe logged
zero lines. This report says why, with the evidence, and ships a widened probe
that names the real reversal path instead of guessing a fix.

## Verdict

The probe hooks are correctly installed, correctly addressed, and the hook
mechanism works. The executor's reversal path never ran in either match: its
two test sites live in switch cases of `sub_82602588`, selected by
`[struct+228] == 3` or `4`, and the test call inside each case is
unconditional — so the silence proves those cases never ran. The user's
reversal went through a different case, a different move, or a different
dispatcher. The hunt's executor model does not fire in live play.

Nothing here is a hook, install, address, or filter bug. There is no fix for
Auto Reverse to write yet, because the function it must hook is still
unnamed. The patch below widens the probe so one phone match names it.

## What was checked

### (a) Registration — the hooks are installed

`src/reversal_probe.h` is included from `src/situation_director.h:42`, its one
includer, and `situation_director.h` is included by `src/wwe2k14_app.h` and
others. The three `REX_HOOK_RAW` definitions are independent of the removed
state-match hook, so removing it in v0.6.7 did not disturb them. The mechanism
itself is proven on the phone by another hook of the same kind: the
`sub_822563F8` text probe logged 191 `text id` lines in run 021.

### (b) Filters — the filter logic is right

- The executor return addresses appear exactly in the emitted code:
  `codegen-run-fixed/generated/default/wwe2k14_recomp.148.cpp:6446`
  (`ctx.lr = 0x825FFBE4;` before `sub_82655818(ctx, base);`) and
  `wwe2k14_recomp.179.cpp:6537` (`ctx.lr = 0x825FFD1C;`).
- The move value is right: after a nonzero test the emitted executor code
  does `ctx.r5.s64 = 1250;` then `bl sub_82537040`
  (`recomp.148.cpp`, `ctx.lr = 0x825FFC2C`; `recomp.179.cpp`,
  `ctx.lr = 0x825FFD68`).
- `IsExecutorReversalSite` and `IsReversalMove` match those values exactly.
  The -0x4E00 flat-VA shift holds at these exact sites: the emitted code at
  flat VA `0x825FFBE0` contains the `bl sub_82655818` exactly as the hunt
  mapped it.

### (c) The game calls through the hooked thunks — but not the reversal path

Direct calls in the emitted code go to the thunk symbols, so a hook on a
thunk fires when the site runs:

- `sub_82655818`: 46 direct call sites.
- `sub_825370C8` / `sub_82537040`: 370 direct call sites.

The two executor sites are the exception in one way: they live in split-off
functions, not in the executor entry `sub_825FBFD8`:

| Site | Lives in | Reached from |
| --- | --- | --- |
| test, `lr = 0x825FFBE4` | `sub_825FFBB8` (`recomp.148.cpp:6415`) | case 2 of the switch in `sub_82602588` |
| test, `lr = 0x825FFD1C` | `sub_825FFCF0` (`recomp.179.cpp:6506`) | case 3 of the switch in `sub_82602588` |

The switch in `sub_82602588` (`recomp.147.cpp:6332`, 5 callers) dispatches
on `[r31+228] - 1` (a `bdzf` chain, values 0..6):

| `[struct+228]` | Calls |
| --- | --- |
| 1 | `sub_825FF9B8` |
| 2 | `sub_825FC9F8` |
| 3 | `sub_825FFBB8` — reversal site 1 |
| 4 | `sub_825FFCF0` — reversal site 2 |
| 5 or 6 | `sub_825FCAD8` |
| 7 | `sub_825FB330` |

Both test calls are unconditional inside their chunk (prologue, `li r7,1;
li r6,0; li r5,0; li r4,2`, then the `bl`). `OnInteractionTest` logs on
every executor-site call regardless of the test result, and `OnMoveStart`
logs on every move-1250 start through either entry. Zero lines across two
matches (~7 minutes of combat) therefore proves the switch never selected
values 3 or 4, and move 1250 never started through these entries.

### (d) Addresses — the flat VAs are right

The thunks are the real functions (re-addressing round's codegen run), the
call sites exist with the exact return addresses, and the emitted executor
code matches the hunt's mapping instruction for instruction. The addresses
are not the problem.

## Correction: the cheats are not silent

An earlier reading said the cheats only logged the single "seeded from the
launcher flags" line. That grep used the wrong tag: the per-match cheat lines
use `[wwe2k14][director]`, not `[wwe2k14][cheats]`. Run 020 has 5 director
lines, run 021 has 10, including:

```
[director] cheats: on (finisher stock at 3, momentum meter at 1.0) for the human seats clock 1
[director] director: passive 1 on (CPU word was 1, now 0; ...) clock 200
```

The stock-at-3 / meter-at-1.0 read-backs prove the re-addressed director
functions work on the phone. The cause is not shared with the director: the
director works, only the probe's executor path never runs.

## The patch: a widened probe (diagnostic, not the Auto Reverse fix)

`work/reversal-probe-fix.patch` (4 files, +71/−2, not applied). It keeps the
three hooks, the executor and move-1250 lines (still every hit, no dedup),
and adds first-seen notes:

- `OnInteractionTest`: a call from any other site logs once per return
  address (`82655818 first seen from <lr>: ...`), so one match shows which
  of the 47 test sites ever run.
- `OnMoveStart`: a start of any other move logs once per (entry, move)
  (`move <id> first seen by <fn>: ... caller <lr>`), so one match shows
  which moves start, and whether 1250 ever appears.
- The notes live in `src/reversal_probe_core.h` (`NoteTestSite`,
  `NoteMoveStart`, `TestSiteFirstSeenText`, `MoveFirstSeenText`), mutex-guarded
  first-seen sets in the same shape as the text probe's `g_text_seen`. Added
  log volume is bounded by the number of distinct sites and moves.

No manifest change, no new CONFIG entry, no address changes, no new hooks —
so no codegen run is needed for this patch. A dispatcher hook on
`sub_82602588` (logging the switch value) was considered and left out: the
two widened logs already answer whether the executor path runs and what
moves start, and the dispatcher hook would need a new CONFIG entry plus a
codegen run for a secondary detail. If the widened logs come back negative,
that hook is the follow-up.

## Host verification

Worked in a scratch worktree at `e996b99`; the real tree is clean.

- `tools/reversal/reversal_probe_selftest.py`: **13 passed, 0 failed**
  (9 before + 4 new checks), **7 plants caught** (5 before + 2 new, one per
  new note function), wiring checks passed.
- `src/reversal_probe.h` compiles clean with NDK clang++ 19.0.1
  `-std=c++23 -fsyntax-only` against a stub modelling the SDK macros
  (the same ceiling as the crash round; the one warning is clang noting the
  `.h` is treated as a C++ header).
- `tools/director/director_selftest.py`: **183 checks, PASSED**.
- `tools/tests/presets_test.cpp`: **33 passed, 0 failed**.
- `tools/tests/logs_sweep_test.cpp`: **all passed**.
- Patch applied to a fresh clean worktree at `e996b99`:
  `git apply --check` PASS, selftest re-run there 13/13 with 7 plants
  caught.

## Phone procedure (what pins the real path)

One 1P-vs-CPU match, 2–3 minutes, CPU Passive **off** (it was on in run
021, which shrinks the reversal chances), "Lacak teks game" off (a different
probe). Reverse several times with RT — strike and grapple reversals both —
and let the CPU reverse too. Send the log.

Decisive lines:

- `82655818 first seen from 0x825FFBE4` / `0x825FFD1C` — the executor sites
  ran. If neither appears, the executor path is dead for live play.
- `move 1250 started by 82537040: ...` / `move 1250 first seen by ...` —
  move 1250 started. If 1250 never appears, the user's reversals use other
  moves; the first-seen lines name which ones, and their `caller` values
  name the sites that start them.
- If the executor sites never appear but other test sites do, the
  first-seen `from <lr>` values are the real interaction-test callers, and
  the next round hooks the move-start sites those callers lead to.

## Next step

Ship the widened probe (commit, tag, run — needs the user's go-ahead), run
the phone procedure above, and read the first-seen sets. The Auto Reverse
hook target comes from that trace, not from the static hunt.
