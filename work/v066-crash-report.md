# v0.6.6 force-close: a CONFIG entry split a switch function, and every CONFIG address is 0x4E00 too high

## Summary

v0.6.6 crashes on every match entrance. The game aborts with
`[FATAL] Unresolved branch from 0x825DB0C8 to 0x825DB0D0` inside the switch
function `sub_825DB0A8`. A local codegen run (ReXGlue built from the SDK,
run on the v0.6.6 manifest) reproduces the exact FATAL in the emitted code:
listing `0x825DB0C0` in `[entrypoint.functions]` split that switch function,
so 8 of its conditional branches came out as `REX_FATAL` instead of `goto`.
The fix removes the address from the manifest and removes the probe hook
that referenced it (`work/v066-crash-fix.patch`, 6 files, +33/-60). A second
codegen run on the fixed manifest proves the crash is gone and the link is
safe: zero `Unresolved` lines anywhere, and the game's own call reaches the
real state-match exactly as in v0.6.5.

The codegen run also proved something bigger, and it changes what v0.6.7
must contain: **every one of the nine CONFIG addresses is 0x4E00 too high**.
Codegen uses a flat VA mapping (VA = image base + file offset); the
addresses were read off the disc image through its PE section table, which
puts `.text` 0x4E00 higher. The real functions sit at CONFIG − 0x4E00. The
other eight thunks do not crash — their emitted bodies are clean — but they
are mid-function fragments, not the real functions, so the cheats and the
reversal probe in v0.6.6 hook the wrong code. That includes the director
re-target from the v0.6.6 fix round: the old director addresses
(SetMeter `0x825F1F10`, AddStock `0x825F4510`, RemoveStock `0x825F1DF0`,
TeamShared `0x825E7168`) were correct all along, and the audit's verdict on
them was a coordinate-system error. The re-addressing of the eight remaining
entries to their flat VAs is a required follow-up for v0.6.7, listed in full
below; it is a separate patch, not part of the crash fix.

**v0.6.6 is unplayable for matches. Until v0.6.7 ships, install v0.6.5, the
previous release.**

## The crash

The user reported "Kok FC ya" (2026-12-06 11:32 WIB) and sent a logs zip
(`~/workspace/user/files/logs_1_qsrq.zip`, runs 001-009). The crash is the
identical FATAL twice, so it is reproducible, not a one-off:

- Run 007: `[2026-12-06 11:30:13.977] [critical] [core] [t17181] [FATAL]
  Unresolved branch from 0x825DB0C8 to 0x825DB0D0` (`wwe2k14_007.log:3594`),
  frame 10140, during an entrance (`NtCreateFile 'D:\PAC\EVT\ENTRANCE03.PAC'`,
  scene live slots 0 and 6 being set up, "card start at guest frame 10127").
- Run 009: `[2026-12-06 11:31:16.241] [critical] [core] [t20372] [FATAL]
  Unresolved branch from 0x825DB0C8 to 0x825DB0D0` (`wwe2k14_009.log:2897`),
  frame 4803, same trigger.
- `startup.txt`: `CRASH: SIGABRT (abort), code -1, fault address
  0x292e00004f41, at libc.so+0x94224 (thread 20372)`, frame records in
  libmain.so + librexruntime.so. `last_game_exit.txt`: 11:30:36, reason SIGNALED,
  status 9. `run_history.txt`: `007@1796531414 android-v0.6.6 - d2f95989 0 B
  CRASH -`.

What is NOT involved (all verified from the logs):

- No cheat toggle was enabled (zero `[cheats]` lines in 007/009).
- The text probe was not enabled (zero `direct text id` lines).
- The reversal probe never logged (zero `reversal` / `8265A618` / `825DB0C0` /
  `8253BE` lines) — the FATAL fires inside the switch function before any
  probe log.
- Not out of memory (`mem_007`: 2.3 GB available at 121 s). Not the driver
  (MaliSX2, same as v0.6.5). Not storage (launcher.log: the root is now the game
  folder `Download/WWE 2K14`, migration v4 worked; payload placed, 618,662 B;
  Indonesian 11,428 strings loaded in run 009).
- Runs 006 and 008 (shader precompile only, no match) ended normally
  ("precompile done ... quitting").

## The codegen evidence (this settles the mechanism)

ReXGlue v0.10.0 was built locally from `~/workspace/scratch-v066-crash/sdk`
(NDK clang++ 19.0.1, `sdk/out/linux-amd64/Release/rexglue`) and run twice on
scratch manifest copies — the repo was never touched. Full evidence in
`~/workspace/scratch-v066-crash/CODEGEN-FINDINGS.md`.

**v0.6.6 manifest run** (exit 0, 375.7 s, 693 files): the FATAL is in the
emitted code, `codegen-run/generated/default/wwe2k14_recomp.194.cpp:6302`,
inside `DEFINE_REX_FUNC(sub_825DB0A8)`:

```cpp
	// bne cr6,0x825db0d0
	// ERROR: conditional branch to unknown address 0x825DB0D0
	if (!cr6.eq) REX_FATAL("Unresolved branch from 0x825DB0C8 to 0x825DB0D0");
```

It is one of **8 FATALs, all inside `sub_825DB0A8`** (lines 6302, 6311, 6326,
6341, 6350, 6355, 6368, 6373), for guest branches at 0x825DB0C8 / 0x825DB0D4 /
0x825DB0E8 / 0x825DB0FC / 0x825DB108 / 0x825DB110 / 0x825DB124 / 0x825DB12C.
These are the only `Unresolved` lines in the entire v0.6.6 output, and the
codegen log records the same 8 as `[error] Unresolved conditional branch`.
The first line is byte-identical to the phone's `[FATAL]`.

The emitted `sub_825DB0C0` itself is a 1-instruction stub
(`wwe2k14_recomp.46.cpp:5854`: `// b 0x825b7648; sub_825B7648(ctx, base);
return;`) with **zero callers** in the emitted code — only the probe hook
references it. There is **no** `bl` to `0x825DB0C0` in either codegen run.

**Fixed-manifest run** (the fix patch applied to a scratch manifest copy,
exit 0, 296.1 s, 693 files): zero mentions of `Unresolved`, `825DB0C0`,
`8265A618`, `error`, or `fatal` in stdout and the codegen log, and zero
references to `825DB0C0` anywhere in the output. The function-level diff of
`sub_825DB0A8` is exactly the 8 FATAL → `goto` changes and nothing else
(`if (!cr6.eq) goto loc_825DB0D0;` ... `loc_825DB0E4`, `loc_825DB0F8`,
`loc_825DB104`, `if (cr6.lt) goto loc_825DB120;`, `if (cr6.gt) goto
loc_825DB120;`, `if (cr6.lt) goto loc_825DB13C;`, `if (cr6.gt) goto
loc_825DB13C;`). The game's own call resolves to the real state-match in
both runs: `sub_82655818` contains `// bl 0x825d62c0; ctx.lr = 0x82655870;
sub_825D62C0(ctx, base);` (v0.6.6 `recomp.217.cpp:5695`, fixed
`recomp.151.cpp:7062`). The 8 remaining thunks are byte-identical between
the two runs and clean in both.

## The mechanism: a 0x4E00 VA shift, and a CONFIG entry that split a switch

The FATAL string is emitted only by `emit_conditional_branch` in the SDK
(`sdk/src/codegen/builders/context.cpp:279-334`). It calls
`graph().classifyTarget(target, base, false)`
(`sdk/src/codegen/function_graph.cpp:1252-1287`); a verdict of
`TargetKind::Unknown` (or `Function`/`Import` with no pre-resolved
`CallTarget`) bakes in `REX_FATAL("Unresolved branch from 0x... to
0x...")` instead of `goto loc_...`. The `// ERROR: ... unknown address`
comment in the emitted code proves the verdict was `Unknown`.

Why the 8 branches are `Unknown`: codegen maps guest VAs **flat** — VA =
image base + file offset — because the disc XEX uses BASIC compression and
ReXGlue's `ReadImageBasicCompressed` lays the decrypted blocks out flat.
The disc image this work used (`image.bin`, a contiguous AES decrypt read
through the PE section table) puts `.text` 0x4E00 higher: the PE table says
`.text` VA 0x250000 / raw 0x24B200. So every address read off `image.bin`
is **0x4E00 too high** as a codegen VA. Verified at three independent sites
with identical instruction streams, all branch/call targets shifted by
exactly 0x4E00:

- `image.bin` 0x825DB0C0 (the state-match body: `mflr r12; bl 0x82C7DBFC;
  stwu r1,-112(r1); ...; lwz r11,1220(r30)` [B+0x4C4] vs `lwz r10,40(r31)`
  [A+0x28]) is emitted as `sub_825D62C0` (`recomp.60.cpp:5962`, both runs),
  all branches `goto loc_...`, no FATALs.
- `image.bin` 0x825DAFD8 is emitted as `sub_825D61D8`; `image.bin`
  0x8265A618 (the interaction-test prologue) is emitted as `sub_82655818`
  with a proper prologue.
- The codegen's VA 0x825DB0C0 is inside the switch function
  `sub_825DB0A8`: its first case block is the `b 0x825B7648` that became the
  1-instruction `sub_825DB0C0` stub. Listing 0x825DB0C0 in CONFIG split that
  switch: the CONFIG entry made codegen treat the blocks from 0x825DB0C0 on
  as a separate function, so the switch's 8 internal conditional branches
  classified as `Unknown` and became FATALs. The one branch sourced before
  0x825DB0C0 (`bne cr6,0x825DB0C4`) still resolved to `goto`.

This also resolves the mapping contradiction the static reading left open:
the disc image has `stwu r1,-112(r1)` at 0x825DB0C8 and `mr r30,r4` at
0x825DB0D0, but the FATAL's branch is a `bne` — because the codegen's
0x825DB0C8 is `image.bin` 0x825DFEC8, which does hold `bne cr6,0x825dfed0`
(verified by disassembly). The phone's FATAL names codegen VAs, not PE-table
VAs.

Two corrections to the earlier diagnosis, stated plainly:

- **The `.pdata`-gap analysis in the first draft of this report was wrong.**
  It was done in the PE-table coordinate system. The gap conclusion does not
  survive the flat mapping, and it is superseded by the emitted code above.
  The run #30 diagnosis's warning still stands in substance — "CONFIG
  guarantees the symbol while the body's correctness still needs the CI
  codegen + phone proof" — and the phone has now disproved the body for
  `0x825DB0C0`.
- **The game's own `bl` does not hit the broken thunk.** There is no `bl`
  to `0x825DB0C0` in the emitted code. The game's call (at codegen VA
  0x8265586C, `image.bin` 0x8265A66C) goes to the real state-match
  `sub_825D62C0` in both runs. The crash comes from the game calling the
  switch function `sub_825DB0A8` itself during entrance and hitting one of
  its 8 poisoned branches. The probe hook is not the cause either — nothing
  calls the `sub_825DB0C0` stub — but removing the hook alone would not fix
  the crash (the CONFIG entry would still split the switch), and removing
  the CONFIG entry alone would not fix the link (the hook references
  `__imp__sub_825DB0C0`, which exists only because the CONFIG entry makes
  codegen emit it). Both must go together.

## The fix

`work/v066-crash-fix.patch` (6 files, +33/-60, not applied). The two halves
must land together:

1. **`wwe2k14_manifest.toml`** — remove `0x825DB0C0 = {}` from
   `[entrypoint.functions]` (12 entries remain), and record why in the
   comment above the list, including the flat-VA rule: an address read off
   the disc image through its PE section table is 0x4E00 too high for
   `.text` and must be shifted by -0x4E00 before it goes here.
2. **`src/reversal_probe.h`** — remove `REX_EXTERN(__imp__sub_825DB0C0)`,
   `OnStateMatch`, and `REX_HOOK_RAW(sub_825DB0C0)`; the probe keeps its
   other three hooks (`sub_8265A618`, `sub_8253BEC8`, `sub_8253BE40`). The
   now-unused `Rd`/`Rb`/`Plausible` helpers and the `scenario.h` include go
   with it.
3. **`src/reversal_probe_core.h`** — remove the state-match constants
   (`kStateA28Off`, `kStateA24Off`, `kStateB4C4Off`, `kStateTimerOff`,
   `kStateModeOff`, `kStateTimer`), `IsStateMatch`, and `StateMatchText`.
   The static finding stays as a comment: the fields and the 30-frame timer
   are still correct, only the hook is gone.
4. **`tools/reversal/reversal_probe_test.cpp`** — drop the five state-match
   checks (9 checks remain).
5. **`tools/reversal/reversal_probe_selftest.py`** — drop the two state-match
   plants (`match_filter_zero`, `timer_wrong`; 5 plants remain) and the
   wiring checks for the fourth hook (3 hooks expected now).
6. **`src/situation_director.h`** — the include comment lists three hooks
   now.

What the probe loses: the `825DB0C0 match: ... (timer 30, mode N)` line,
which named which state matched. What it keeps, and what the Auto Reverse
hunt still needs: the decisive lines — `8265A618 from executor 0x826049E4:
... -> 1` (the interaction test returning nonzero at the executor's
reversal site) and `move 1250 started by 8253BE40: ...` (the reversal move
actually starting). If every reversal runs through the executor plus a
nonzero test, the cheat is still: hook the interaction test and force
nonzero at the executor's return address for a human defender. The phone
procedure in `work/auto-reverse-report.md` is unchanged apart from the
missing state-match line. (Note: the probe's hook addresses and its executor
return-address filter constants are also in the PE-table coordinate system —
see the re-addressing follow-up below.)

### Why the alternatives were rejected

- **Keep the CONFIG entry and fix the thunk in the SDK** (make codegen
  compile a split switch's body completely): no evidence it is feasible
  without changing the SDK's discovery interaction, and it would need an
  SDK patch, a new SDK release, and a full re-verification — far more risk
  than dropping one probe hook whose evidence is not decisive.
- **Keep the entry, drop only the hook**: does not fix the crash (the
  CONFIG entry still splits the switch function).
- **Drop the entry, keep the hook**: the link fails again with an undefined
  `__imp__sub_825DB0C0` (the symbol exists only because the CONFIG entry
  makes codegen emit it).
- **Guess another address for the state match**: never. No address is
  guessed.

## The other eight CONFIG thunks: crash-clean, but fragments

The v0.6.6 codegen run proves all eight are clean of `Unresolved` FATALs —
but it also proves they are **not the real functions**. Each is a
mid-function fragment at its PE-table address; the real function sits
0x4E00 lower, already emitted as an ordinary function:

| listed (PE-table VA) | role | emitted thunk is | real function (codegen VA) | real body, verified in the emitted code |
|---|---|---|---|---|
| 0x8265A618 | probe: interaction test | 2-instruction epilogue stub (`addi r1,r1,112; b __restgprlr_29`) | **0x82655818** | proper prologue; contains `bl 0x825d62c0` to the real state-match |
| 0x8253BEC8 | probe: move starter | fragment | **0x825370C8** | — |
| 0x8253BE40 | probe: move starter | fragment | **0x82537040** | — |
| 0x82E27D58 | director: SetComActive | fragment | **0x82E22F58** | the 2-instruction stub `stw r4,100(r3); blr` |
| 0x825EBF68 | director: TeamShared | fragment | **0x825E7168** | proper prologue (`mflr; stw; stwu r1,-96`) |
| 0x825F6D10 | director: SetMeter | FP-math fragment (`lfd f0,80(r1); fcfid...`, no prologue, unset registers) | **0x825F1F10** | proper prologue; `bl 0x825e7168`; `cmpwi cr6,r10,3` — the cap-3 check |
| 0x825F9310 | director: AddStock | fragment (`sth r10,98(r1); b ...`, no prologue) | **0x825F4510** | proper prologue (`mflr; stw; std; stwu; mr r31,r3; bl 0x825f1ba8`) |
| 0x825F6BF0 | director: RemoveStock | fragment | **0x825F1DF0** | proper prologue |

So the cheats and the probe in v0.6.6 hook the wrong code. They cannot
work as shipped — not "unproven on the phone" but proven wrong by the
emitted code. The phone never had a chance to prove them (no cheat was
enabled before the crash, and the probe never logged a reversal).

**Correction to the v0.6.6 audit and fix round:** the old director
addresses were correct in codegen's flat mapping — SetMeter `0x825F1F10`,
AddStock `0x825F4510`, RemoveStock `0x825F1DF0`, TeamShared `0x825E7168`
are the real functions, already emitted under those names. The audit
judged them by reading `image.bin` at the PE-table VA (where 0x825F1F10
sits in an epilogue) instead of the codegen VA (where it is the real
SetMeter). The fix round's re-target added 0x4E00 to correct addresses and
broke them; the run #30 link failure was caused by that re-target (the
PE-table addresses, read as codegen VAs, point at interior fragments with
no thunks), and the CONFIG fix then forced thunks for the fragments. Only
SetComActive was genuinely wrong before: the old `0x823C8FB8` is not the
real stub — the real one is `0x82E22F58`.

### Required follow-up: re-address the eight entries (separate patch)

v0.6.7 must carry this as well as the crash fix, or it ships with a
working entrance but dead cheats and a dead probe. The follow-up changes
the eight manifest entries and the hook addresses that name them to their
flat VAs (CONFIG − 0x4E00), and drops nothing else:

| manifest entry now | change to | hook / caller that must move with it |
|---|---|---|
| 0x8265A618 | **0x82655818** | probe `REX_EXTERN`/`REX_HOOK_RAW(sub_8265A618)` → `sub_82655818` |
| 0x8253BEC8 | **0x825370C8** | probe hook → `sub_825370C8` |
| 0x8253BE40 | **0x82537040** | probe hook → `sub_82537040` |
| 0x82E27D58 | **0x82E22F58** | director `SetComActive` |
| 0x825EBF68 | **0x825E7168** (the old address) | director `TeamShared` |
| 0x825F6D10 | **0x825F1F10** (the old address) | director `SetMeter` |
| 0x825F9310 | **0x825F4510** (the old address) | director `AddStock` |
| 0x825F6BF0 | **0x825F1DF0** (the old address) | director `RemoveStock` |

The probe's executor return-address filter constants (`0x826049E4` /
`0x82604B1C`) are in the same PE-table coordinate system and must be
shifted by the same −0x4E00 in the follow-up; the follow-up round verifies
them against the emitted code. The follow-up needs its own codegen run to
prove the re-addressed thunks are the real functions and the link stays
clean — it is not part of `work/v066-crash-fix.patch`, and it is not
verified yet.

## Host verification

All run on a scratch worktree at `4725c93` with the patch applied (the main
tree is untouched; `git status` clean there):

- `git apply --check` of `work/v066-crash-fix.patch` on a clean `4725c93`
  tree: PASS. Applying it to a fresh worktree reproduces the fix worktree
  byte-for-byte for all tracked content (the only diff is `__pycache__`
  directories created by running the selftests in the fix worktree).
- Manifest parses as TOML: 12 `[entrypoint.functions]` entries,
  `0x825DB0C0` absent, the other eight run #30 entries present.
- No code reference to `sub_825DB0C0` / `__imp__sub_825DB0C0` /
  `IsStateMatch` / `StateMatchText` / `kState*` / `OnStateMatch` remains
  anywhere in `src/` / `tools/` / the manifest — only two intentional
  comment lines (the removal notes in `reversal_probe.h` and
  `reversal_probe_core.h`).
- Probe header compiles: NDK clang++ 19.0.1 `-std=c++23 -fsyntax-only`
  against the SDK's `include/` + `thirdparty/fmt` + `thirdparty/spdlog` +
  `thirdparty/simde`, clean (one benign `-Wdeprecated` note about treating
  the header as C++).
- Reversal selftest (`tools/reversal/reversal_probe_selftest.py`): **9
  passed, 0 failed; unit + 5 plants + wiring checks passed**.
- Director selftest (`tools/director/director_selftest.py`): **183 passed,
  0 failed; 88 of 88 planted twins caught**.
- Cheats unit (`tools/cheats/cheats_test.cpp`, g++): **39 passed, 0 failed**.
- Presets (`tools/tests/presets_test.cpp`): **33 passed, 0 failed**.
- Logs sweep (`tools/tests/logs_sweep_test.cpp`): **27 passed, 0 failed**.
- **Codegen, v0.6.6 manifest**: exit 0, 375.7 s, 693 files; the 8 FATALs
  in `sub_825DB0A8` (`wwe2k14_recomp.194.cpp:6302` and 7 more) are the only
  `Unresolved` lines in the whole output; the other 8 thunks are clean.
- **Codegen, fixed manifest**: exit 0, 296.1 s, 693 files; zero
  `Unresolved` / `825DB0C0` / `error` / `fatal` in stdout and the codegen
  log; the `bl` at codegen VA 0x8265586C resolves to the real state-match
  `sub_825D62C0` in both runs; the 8 remaining thunks are byte-identical
  between the two runs. **The link will pass on this point, and the
  entrance crash is gone.**

Not proven on the host (needs the CI build + the phone): that the entrance
actually completes on the phone, and that the eight re-addressed thunks
(the follow-up) hook the real functions — the follow-up's own codegen run
settles the second before the build is triggered.

## Phone proof for v0.6.7

1. Update to v0.6.7, play one match. It must not crash on entrance — the
   crash is gone if the entrance completes and the match starts. This is the
   primary proof, and it is what the crash fix alone delivers.
2. Enable the cheats mid-match (each toggle in the CHEATS tab) and confirm
   they work — this proves the five re-addressed director thunks. **Do not
   expect the cheats to work in a v0.6.7 that carries only the crash fix:**
   the director still points at fragments there, so the toggles will flip
   and nothing will happen. This step is the proof of the follow-up, not of
   the crash fix.
3. Play one 1P-vs-CPU match, reverse several times with RT, let the CPU
   reverse too, send the log. The decisive lines are `8265A618 from executor
   0x826049E4: ... -> 1` and `move 1250 started by 8253BE40: ...` (addresses
   as named after the re-addressing). There will be no `825DB0C0 match:`
   line — that hook is gone by design.
4. If the entrance still crashes, send the new logs zip at once — the FATAL
   line names the next address to treat the same way.

## Next step

The crash fix is ready for v0.6.7. It needs the user's go-ahead to commit
`work/v066-crash-fix.patch`, re-tag `android-v0.6.7`, and run the build. The
update-notes scroll fix (`work/update-notes-scroll.patch`, done separately)
rides in the same v0.6.7 release. **Before that go-ahead, the re-addressing
follow-up above should be prepared and codegen-verified as a second patch
in the same release** — without it, v0.6.7 fixes the crash but ships dead
cheats and a dead probe. No build, commit, tag, or push has been done for
this fix.
