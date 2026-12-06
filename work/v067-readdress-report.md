# v0.6.7 re-addressing: the eight CONFIG thunks now point at the real functions

2026-12-06. The second patch for v0.6.7 (`work/v067-readdress.patch`, 13 files, +117/−100), NOT applied. It applies cleanly AFTER `work/v066-crash-fix.patch` on `4725c93` (apply-check PASS, both patches in order, and the result is byte-identical to the verified worktree).

## Why this patch exists

The crash fix removed `0x825DB0C0` from CONFIG and dropped the state-match hook — and the game no longer aborts on entrance. But the crash round also proved something bigger: the other eight CONFIG thunks are crash-clean **fragments**, not the real functions. Codegen maps guest VAs flat (VA = image base + file offset, because the disc XEX uses BASIC compression and `ReadImageBasicCompressed` lays the decrypted blocks out flat), while the audit and the fix round read their addresses off `image.bin` through its PE section table, which puts `.text` 0x4E00 higher (PE `.text` VA 0x250000 / raw 0x24B200). Every address derived that way is **0x4E00 too high** in codegen's coordinates. The old director addresses (SetMeter 0x825F1F10, AddStock 0x825F4510, RemoveStock 0x825F1DF0, TeamShared 0x825E7168) were correct in codegen's flat mapping all along; the audit judged them at the PE-table VA and the fix round's re-target added 0x4E00 to correct addresses — that re-target is what broke the run #30 link. Only SetComActive was genuinely wrong before (old 0x823C8FB8; the real stub is 0x82E22F58).

A v0.6.7 carrying only the crash fix would ship dead cheats and a dead probe: the toggles would flip and nothing would happen, and the probe would log nothing. This patch moves all eight entries (and the three probe hooks, the director `Fn` mapping, and the probe's executor filter constants) to their flat VAs, each verified against the emitted code. Nothing here is guessed.

## The address table (listed → flat → evidence)

| Listed (PE-table) | Flat (codegen VA) | Role | Emitted-code evidence |
|---|---|---|---|
| 0x8265A618 | **0x82655818** | Probe: interaction test | `DEFINE_REX_FUNC(sub_82655818)`, `wwe2k14_recomp.151.cpp`, 297 lines: `mflr` prologue, `bl 0x825d62c0` to the real state-match, 46 `bl` callers in the fixed output |
| 0x8253BEC8 | **0x825370C8** | Probe: move starter | `DEFINE_REX_FUNC(sub_825370C8)`, `wwe2k14_recomp.281.cpp`, 86 lines: `mflr` prologue, 68 callers |
| 0x8253BE40 | **0x82537040** | Probe: move starter (variant in r6) | `DEFINE_REX_FUNC(sub_82537040)`, `wwe2k14_recomp.75.cpp`, 74 lines: `mflr` prologue, 302 callers |
| 0x82E27D58 | **0x82E22F58** | Director: SetComActive | `DEFINE_REX_FUNC(sub_82E22F58)`, `wwe2k14_recomp.159.cpp`, 7 lines: the two-instruction stub `stw r4,100(r3); blr` |
| 0x825EBF68 | **0x825E7168** | Director: TeamShared | `DEFINE_REX_FUNC(sub_825E7168)`, `wwe2k14_recomp.278.cpp`, 46 lines: `mflr`, `bl 0x827d7578`, `lbz r11,58(r3)`, `lbz r11,61(r3)` (rule bytes 58/61) |
| 0x825F6D10 | **0x825F1F10** | Director: SetMeter | `DEFINE_REX_FUNC(sub_825F1F10)`, `wwe2k14_recomp.249.cpp`, 76 lines: `mflr`, `fmr f31,f1`, `stfs f31,76(r31)` (meter at data+76), `lwz r10,3720(r11)`, `bl 0x825e7168`, `cmpwi cr6,r10,3` (cap-3 check) |
| 0x825F9310 | **0x825F4510** | Director: AddStock | `DEFINE_REX_FUNC(sub_825F4510)`, `wwe2k14_recomp.229.cpp`, 88 lines: `mflr` + all five needles (`lwz r11,32(r31)`, `addi r11,r11,1816`, `lwz r10,112(r11)`, `addi r10,r10,1`, `stw r10,112(r11)`) |
| 0x825F6BF0 | **0x825F1DF0** | Director: RemoveStock | `DEFINE_REX_FUNC(sub_825F1DF0)`, `wwe2k14_recomp.9.cpp`, 99 lines: `mflr` + all four needles (`addi r11,r11,1816`, `lwz r10,112(r11)`, `addi r10,r10,-1`, `stw r10,112(r11)`) |

All eight were verified in the crash round's fixed-manifest codegen output (`~/workspace/scratch-v066-crash/codegen-run-fixed/generated/default/`, exit 0, 693 files) and re-verified in this round's own codegen run (§ Codegen).

### The probe's executor sites (also shifted −0x4E00)

The executor's entry is `sub_825FBFD8` (codegen VA; the hunt read its start as 0x82602DE0, 8 bytes into the entry block — the return address of its first `bl`). Disassembly of the disc image at the two reversal sites shows the shape: `bl` to the interaction test, `cmpwi r3,0` / `beq` past the site, then `li r5,1250` (0x4E2), then `bl` to the move starter. The second site has one extra instruction (`addi r6,r11,1`) before its move-start `bl`, so its return address is 4 bytes later than a straight +0x138 copy of site 1 would suggest — the emitted code, not the pattern, settles it:

| PE-table | Flat | What it is | Emitted-code evidence |
|---|---|---|---|
| `bl 0x8265A618` at 0x826049E0 | `bl 0x82655818` at **0x825FFBE0**, return **0x825FFBE4** | Executor site 1, test call | `wwe2k14_recomp.148.cpp:6447` in `sub_825FFBB8`: `// bl 0x82655818; ctx.lr = 0x825FFBE4; sub_82655818(ctx, base);` |
| `li r5,1250` at 0x82604A08 | **0x825FFC08** | Executor site 1, move 1250 set | Disc disassembly (`li r5, 0x4e2` at 0x82604A08) |
| `bl 0x8253BE40` at 0x82604A28 | `bl 0x82537040` at **0x825FFC28**, return **0x825FFC2C** | Executor site 1, move start | `wwe2k14_recomp.148.cpp:6485` in `sub_825FFBB8`: `// bl 0x82537040; ctx.lr = 0x825FFC2C; sub_82537040(ctx, base);` |
| `bl 0x8265A618` at 0x82604B18 | `bl 0x82655818` at **0x825FFD18**, return **0x825FFD1C** | Executor site 2, test call | `wwe2k14_recomp.179.cpp:6538` in `sub_825FFCF0`: `// bl 0x82655818; ctx.lr = 0x825FFD1C; sub_82655818(ctx, base);` |
| `li r5,1250` at 0x82604B40 | **0x825FFD40** | Executor site 2, move 1250 set | Disc disassembly (`li r5, 0x4e2` at 0x82604B40) |
| `bl 0x8253BE40` at 0x82604B64 | `bl 0x82537040` at **0x825FFD64**, return **0x825FFD68** | Executor site 2, move start | `wwe2k14_recomp.179.cpp:6579` in `sub_825FFCF0`: `// bl 0x82537040; ctx.lr = 0x825FFD68; sub_82537040(ctx, base);` |
| `bl 0x8265A618` at 0x82605728 | `bl 0x82655818` at **0x82600928**, return **0x8260092C** | The chooser (another interaction-test caller; must NOT pass the probe filter) | `wwe2k14_recomp.232.cpp:5816` in `sub_82600800`: call with `lr=0x8260092C` |

The probe's filter constants are now `kExecutorSite1 = 0x825FFBE4` and `kExecutorSite2 = 0x825FFD1C`. The test's sample move-start caller `0x82604A2C` is the real return address of site 1's move-start `bl` (0x82604A28 + 4), now written as `0x825FFC2C`.

A first scan for move-starter calls with `ctx.lr = 0x825FFC0C / 0x825FFD44` found nothing (68 calls to `sub_825370C8`, 302 to `sub_82537040`, none with those lrs) — because those lrs would be the returns of a `bl` AT the `li r5,1250` sites, and the move-start `bl` is 0x20 bytes further on. The disassembly above is what corrected the scan, and the emitted code confirms the real sites. The "move 1250 started at 0x82604A08 / 0x82604B40" in the hunt's report names the `li r5,1250` instruction, not the `bl`.

## What the patch changes (13 files)

- `wwe2k14_manifest.toml`: the 8 `[entrypoint.functions]` entries re-addressed (four revert to the old addresses, SetComActive goes to 0x82E22F58); the comment now says the entries are the real functions at their flat VAs and records the flat-VA rule.
- `src/reversal_probe.h`: the three `REX_EXTERN` / `REX_HOOK_RAW` targets and the `__imp__` call; the fn label strings (`"825370C8"` / `"82537040"`); a flat-VA note.
- `src/reversal_probe_core.h`: `kExecutorSite1` / `kExecutorSite2` → 0x825FFBE4 / 0x825FFD1C (with the `bl` and move-start sites in the comments); `ExecutorSiteText` prefix → `"82655818"`; the header's REVERSAL MOVE / EXECUTOR / STATE MATCH paragraphs re-addressed (the state match is now named `sub_825D62C0`, codegen VA, with its PE-table reading 0x825DB0C0 beside it — the static finding stands, only the hook is gone); the `kReversalMove` site list is labelled as the hunt's PE-table readings, kept as read; one stale method claim fixed (the XEX decrypts with AES-128-CBC — there is no basic-block decompression step).
- `src/situation_director.h`: the five `REX_EXTERN`s, the five `Call()` dispatch targets, the verb comments, the probe include comment; a flat-VA note.
- `src/situation_director_core.h`: the five `Fn` enum comments, the `kComActiveOff` / `kMeterOff` comments, the three verb header lines (the wrapper addresses `sub_827349E8` / `sub_82735298` are dropped from those lines — they are not `Fn` targets and the crash round established the game's own code never calls them); a flat-VA note.
- `src/cheats_core.h`, `src/cvars/cvars_4.cpp`, `src/guest_call.h`: the address citations in comments / cvar descriptions.
- `tools/director/director_selftest.py`: the five `wiring()` glue pins and the five `LISTING` keys re-keyed to flat VAs (the one `bl` needle shifted to `0x827d7578`); the other `LISTING` keys are untouched PE-table readings (a known gap, not this round's scope — `list_function.py`'s Windows-style glob does not match on this VM, so `--listing` cannot run here at all; the five re-keyed entries were verified by direct grep against the emitted code instead: 16/16 needles present).
- `tools/director/director_test.cpp`, `tools/cheats/cheats_test.cpp`: the `team` comment.
- `tools/reversal/reversal_probe_test.cpp`, `tools/reversal/reversal_probe_selftest.py`: the executor constants, the filter checks (including the chooser at 0x82600928), the log-text expectations, the plant patterns, and the wiring hook names.

Zero references to the eight old addresses or the two old executor return addresses remain anywhere in `src/`, `tools/`, or the manifest. The only `0x825DB0C0` mentions left are the three intentional removal notes (the manifest comment, the probe header, and the state-match paragraph naming the PE-table reading).

Out of scope, deliberately untouched: the other `LISTING` keys and every other address citation in `src/` that is not one of the eight CONFIG entries or the probe's executor sites (they are not hook targets; re-addressing them without emitted-code evidence would be guessing). The scroll patch (`work/update-notes-scroll.patch`) is untouched.

## Codegen

ReXGlue v0.10.0, built locally in the crash round and reused intact (`~/workspace/scratch-v066-crash/sdk/out/linux-amd64/Release/rexglue`, 4.3 MB — not rebuilt). Run on a scratch manifest carrying BOTH the crash fix and this re-addressing (`~/workspace/scratch-v067-readdress/codegen-run-readdress/`, prepared by `~/workspace/scratch-v067-readdress/prep_readdress_codegen.py`; XEX SHA-256 `544ef8b5…` verified identical; manifest re-parsed: 12 functions, `0x825DB0C0` absent, all eight flat addresses present). Exit 0, 447.1 s, 693 files written (same count as both crash-round runs). The first attempt was killed at ~40 s by a VM/service restart (SIGTERM, Register phase); the re-run completed.

- **(a) Zero `Unresolved` / `error` / `fatal` in the codegen stdout** (0 mentions of each; this invocation wrote no separate `codegen.log` — the stdout is the record). The 8 FATALs from the v0.6.6 run are gone, and no new ones appeared.
- **(b) All eight thunks are the real functions.** Each `DEFINE_REX_FUNC` in this run's output carries the proper prologue and the correct body, and each body is **byte-identical** to the same function in the crash round's fixed-manifest output: `sub_82655818` (296 lines, `mflr` + `bl 0x825d62c0`), `sub_825370C8` (85 lines, `mflr`), `sub_82537040` (73 lines, `mflr`), `sub_82E22F58` (6 lines, `stw r4,100(r3); blr`), `sub_825E7168` (45 lines, `bl 0x827d7578` + `lbz r11,58/61(r3)`), `sub_825F1F10` (75 lines, `fmr f31,f1` + `stfs f31,76(r31)` + cap-3 check), `sub_825F4510` (87 lines, all five AddStock needles), `sub_825F1DF0` (98 lines, all four RemoveStock needles).
- **(c) The game's `bl` to the state-match resolves to the real `sub_825D62C0`** (`// bl 0x825d62c0` at `wwe2k14_recomp.186.cpp:6927`; the function is defined in `wwe2k14_recomp.341.cpp`), as in both crash-round runs. `sub_825DB0A8` (the switch function) is byte-identical to the crash round's fixed run — no `REX_FATAL`, the `goto loc_825DB0C4` intact. `0x825DB0C0` appears nowhere in the generated code.
- **(d) The probe's executor filter LRs match the emitted executor sites:** `ctx.lr = 0x825FFBE4` at `wwe2k14_recomp.59.cpp:6515` (in `sub_825FFBB8`) and `ctx.lr = 0x825FFD1C` at `wwe2k14_recomp.79.cpp:6489` (in `sub_825FFCF0`), each immediately before a call to `sub_82655818`. The move-start LRs match too: `ctx.lr = 0x825FFC2C` at `wwe2k14_recomp.59.cpp:6554` and `ctx.lr = 0x825FFD68` at `wwe2k14_recomp.79.cpp:6530`, each before a call to `sub_82537040`. (File numbers differ from the crash round — partitioning shifted with the new manifest — but the functions and their bodies are identical.)

The link will pass on these eight symbols, and the entrance crash is gone: the CONFIG entries now name the real functions, so the hooks the cheats and the probe call are the game's own code, not mid-function fragments.

## Host verification

- `git apply --check` for both patches in order (crash-fix → re-addressing) on a clean `4725c93` worktree: **PASS**. Applying both reproduces the verified worktree byte-for-byte (`diff -r` clean). The patch itself was generated as `git diff` from the crash-fix state, so it contains only this round's changes (13 files, +117/−100).
- Manifest parses as TOML: 12 `[entrypoint.functions]` entries, `0x825DB0C0` absent, all eight flat addresses present.
- Reversal selftest (`tools/reversal/reversal_probe_selftest.py`): **9 passed, 0 failed** — unit + 5 plants + wiring checks.
- Director selftest (`tools/director/director_selftest.py`, NDK clang++ 19.0.1 on PATH): **183 passed, 0 failed; 88 of 88 planted twins caught**. (First run failed only because `find_clang()` wants `clang++` on PATH and this VM has g++ by default — the NDK clang++ was put on PATH and the run passed.)
- Cheats unit (`g++ -std=c++20 tools/cheats/cheats_test.cpp`): **39 passed, 0 failed**.
- Presets (`tools/tests/presets_test.cpp`): **33 passed, 0 failed**.
- Logs sweep (`tools/tests/logs_sweep_test.cpp`): **27 passed, 0 failed**.
- LISTING pins for the five re-keyed functions, checked by direct grep against the crash round's fixed-manifest codegen output: **16/16 needles present** (`sub_82E22F58` 1/1, `sub_825E7168` 3/3, `sub_825F1F10` 3/3, `sub_825F4510` 5/5, `sub_825F1DF0` 4/4).
- Probe header syntax (`src/reversal_probe.h`, NDK clang++ 19.0.1 `-std=c++23 -fsyntax-only`): **clean**. `src/situation_director.h` itself cannot syntax-check on this VM — it pulls in `rex/perf/frame_events.h`, a CI-only header that is not in the local SDK checkout (same ceiling as the crash round's `mobile_main.cpp`); its changes are address constants in `REX_EXTERN` / `call()` lines, and the director + cheats host tests cover the logic.
- `git status` in the real tree: clean (all work in scratch worktrees; the only new files are `work/v067-readdress.patch` and this report).

## Phone proof (after the v0.6.7 build)

1. Update to v0.6.7, play one match. It must not crash on entrance — the crash fix alone delivers this.
2. Enable the cheats mid-match and confirm they work — this is the proof of THIS patch, not of the crash fix. Infinite Finisher: the stock stays at 3. Infinite Signature: the meter stays at 1.0. (Do not expect the cheats to work in a v0.6.7 that carries only the crash fix: the director still points at fragments there.)
3. Play one 1P-vs-CPU match, reverse several times with RT, let the CPU reverse too, send the log. The decisive lines are now named with the flat addresses: `82655818 from executor 0x825FFBE4: ... -> 1` and `move 1250 started by 82537040: ... caller 0x825FFC2C`. There will be no `825DB0C0 match:` line — that hook is gone by design.
4. If the entrance still crashes, send the new logs zip at once — the FATAL line names the next address to treat the same way.

## Note for the 2K17 side (do not act on it here)

The same PE-table vs flat-VA question applies to the 2K17 config: its addresses were also read off a PE-table image. The 2K17 side should cross-check its config entries the same way (flat = PE-table − 0x4E00 for `.text`, verified against emitted code) before trusting any of them. Nothing was changed in the 2K17 work.
