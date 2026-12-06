# Run #30 (v0.6.6) — build failure diagnosis

Date: 2026-12-06. Run #30, id `47593296763`, tag `android-v0.6.6`, commit
`d2e998a` ("Ship v0.6.6: cheats tab, Indonesian loading tips, storage into
the ISO folder, HUD meters back"). Repo `UnknuwProjects/WWE2K14-Android`.

## What failed

- Run: `completed` / `failure`. Created 08:29 WIB, failed ~09:27 WIB
  (58m 28s; run #29 took 45m 45s).
- Only step 18, **"Build Android"**, failed. Steps 1–17 all succeeded
  (including Build SDK PC, Codegen PC, Fetch libadrenotools, Cache PC +
  Android SDK); steps 19–24 skipped; step 25 "Upload build logs" succeeded.
- No release was created. `/releases/latest` is still `android-v0.6.5`.
- The build compiled 559/560 objects and failed **only at the link step**
  `[560/560] Linking CXX shared library libmain.so`.

## The exact error

Artifact `wwe2k14-logs-30` (160,076 B), game log
`android/game_ci30-game.log`, lines 2183–2235. Nine undefined symbols,
`ld.lld: error: undefined symbol:` for each, then `clang++: error: linker
command failed with exit code 1` / `ninja: build stopped: subcommand
failed.`:

| Symbol | Referenced by |
|---|---|
| `__imp__sub_8265A618` | `reversal_probe.h:36` (OnInteractionTest; linker suggests `__imp__sub_8265A638`, defined in `wwe2k14_recomp.140.cpp.o`) |
| `__imp__sub_8253BEC8` | `reversal_probe.h:49` and `:44` (linker suggests `__imp__sub_8273BEC8`, defined in `wwe2k14_recomp.65.cpp.o`) |
| `__imp__sub_8253BE40` | `reversal_probe.h:49` and `:44` |
| `__imp__sub_825DB0C0` | `reversal_probe.h:55` (OnStateMatch) |
| `sub_82E27D58` | `guest_call.h:25` (SetComActive, from `PassiveOne`) |
| `sub_825EBF68` | `guest_call.h:25` (TeamShared, from `Momentum`, `Stock`, `cheats::Tick`) |
| `sub_825F6D10` | `guest_call.h:38` (SetMeter, from `Momentum`, `cheats::Tick`) |
| `sub_825F9310` | `guest_call.h:25` (AddStock, from `Stock`, `cheats::Tick`) |
| `sub_825F6BF0` | `guest_call.h:25` (RemoveStock, from `Stock`) |

**Not** in the error list: the round-2 getters `__imp__sub_82256700` /
`__imp__sub_822567F8`. They linked fine. The loading-screen fix is not the
problem.

## The mechanism — why these 9 have no thunks

A thunk (`sub_X` / `__imp__sub_X`) exists only if `X` is a function in the
codegen graph. `DEFINE_REX_FUNC(name)` in the SDK template
(`resources/templates/codegen/pch_h.inja:65-87`) emits both symbols for every
graph function, and the writer emits one `DEFINE_REX_FUNC` per graph
function (`src/codegen/codegen_writer.cpp:267`, `FunctionNode::emitCpp` in
`src/codegen/function_graph.cpp:349`). No graph node, no symbol — the link
fails exactly the way run #30 did.

The graph is populated from five sources only:

1. **PDATA starts** — `phase_register.cpp:570-676` reads the exception
   directory and registers every entry (`size = FunctionLength * 4`,
   `ctx.scan.pdataSizes[beginAddr] = size`).
2. **CONFIG `[functions]`** — `src/codegen/config.cpp:177-220` parses the
   manifest and the included `config/*.toml` fragments; the Register phase
   registers CONFIG functions first.
3. **Imports** — not relevant here (these are game functions, not imports).
4. **VTABLE slots** — `discoverAllFunctions` scans data for vtable-like
   arrays (`src/codegen/phase_discover.cpp:193+`).
5. **DISCOVERED `bl` targets** — `discoverFunction`
   (`src/codegen/phase_discover.cpp:42-190`) registers the `bl` targets
   found in discovered blocks, plus the exception-handler-region scan of
   each function's `.pdata` range.

Checked against the decrypted disc image (`default.xex`, AES-128-CBC only,
session key `ad4a4f94…e37ca9`, image SHA-1
`f783c72becabab1f78ca98f7ab767145ca4eacdb` — the same image the fix round
used; entry `0x82262638`, `.text` `0x82250000`, image base `0x82000000`,
58,508 `.pdata` entries), the 9 fail every route:

| Address | Role | `.pdata` status |
|---|---|---|
| `0x8265A618` | Interaction test | Interior of `0x8265A568..0x8265A620` (+0xB0) |
| `0x8253BEC8` | Reversal-move starter | Interior of `0x8253BA50..0x8253BF54` (+0x478) |
| `0x8253BE40` | Reversal-move starter | Interior of `0x8253BA50..0x8253BF54` (+0x3F0) |
| `0x825DB0C0` | State match | **In no `.pdata` entry at all** (gap) |
| `0x82E27D58` | SetComActive | Interior of `0x82E27CE8..0x82E27D7C` (+0x70) |
| `0x825EBF68` | TeamShared | Interior of `0x825EBF20..0x825EBF74` (+0x48) |
| `0x825F6D10` | SetMeter | Interior of `0x825F6A48..0x825F7330` (+0x2C8) |
| `0x825F9310` | AddStock | Interior of `0x825F9108..0x825F9468` (+0x208) |
| `0x825F6BF0` | RemoveStock | Interior of `0x825F6A48..0x825F7330` (+0x1A8) |

- **Not PDATA:** 8 are interior entries of a `.pdata` function's claimed
  range, not starts; `0x825DB0C0` sits in a gap between `.pdata` entries.
- **Not CONFIG:** none of the 9 appears in `wwe2k14_manifest.toml` or any
  `config/*.toml` fragment (grep, zero hits).
- **Not VTABLE:** none of the 9 appears as a big-endian `u32` anywhere in
  the image (0 occurrences each), so no vtable slot points at them.
- **Not DISCOVERED in run #30:** the link error itself proves it — had any
  of the 9 been added to the graph, the writer would have emitted at least
  a stub for it (`emitCpp` generates a `DEFINE_REX_FUNC` stub even for a
  function with no discovered blocks), and the link would have passed.
  `removeFunction` is only ever called for absorbed GAP_FILL functions
  (`src/codegen/function_graph.cpp:797`, called from
  `src/codegen/phase_gapfill.cpp:207`), so a registered DISCOVERED node
  cannot be removed later either. The 9 were never registered.
- **Not GAP_FILL:** gapfill only registers *segment starts* that are not
  inside any function (`src/codegen/phase_gapfill.cpp:130-150`,
  `graph.getFunctionContaining`). The 8 interior addresses are inside a
  containing function, so gapfill skips them. `0x825DB0C0` is in a gap, but
  it is not a segment start: the previous instruction is `blr` at
  `0x825DB0B8`, followed by a zero padding word at `0x825DB0BC`
  (`0x00000000`), so the segment starts at the padding word, not at
  `0x825DB0C0`.

The `bl` callers the fix round counted are real — this scan re-verified
them independently over the whole `.text` (334,902 `bl` instructions,
capstone-checked at sample sites):

| Address | Direct `bl` callers |
|---|---|
| `0x8265A618` | 46 (incl. the executor's `bl` at `0x826049E0` / `0x82604B18`) |
| `0x8253BEC8` | 68 |
| `0x8253BE40` | 295 |
| `0x825DB0C0` | 1 (at `0x8265A66C`, inside `sub_8265A638`) |
| `0x82E27D58` | 1 (at `0x82E2E018`) |
| `0x825EBF68` | 19 |
| `0x825F6D10` | 10 |
| `0x825F9310` | 13 |
| `0x825F6BF0` | 10 |

A `bl` site only registers its target when the site lies inside a block the
scanner actually visits, or inside a `.pdata` range the
exception-handler-region scan covers. One demonstrated case: the `.pdata`
entry `0x825F6A48` (which contains both `0x825F6D10` and `0x825F6BF0`)
starts with a lone `blr`, so its discovered blocks are a single 4-byte
block — the 8 `bl` sites to TeamShared inside its 0x8E8-byte claimed range
are never visited by the main scanner.

## The controls — why everything else linked

- **Round-2 getters:** all four are `.pdata` starts
  (`0x82256700` 0xF8, `0x822567F8` 0xDC, `0x822563F8` 0x114,
  `0x82256510` 0xF0). Route 1, so they linked.
- **Old director addresses:** four of five are `.pdata` starts
  (`0x825F1F10` 0x74, `0x825F4510` 0x94, `0x825F1DF0` 0xA8,
  `0x825E7168` 0x44) — that is why they linked in v0.6.5. The fifth,
  `0x823C8FB8`, is in a gap like `0x825DB0C0`, but it linked: it is a
  segment start in an uncovered region, so gapfill registered it. The old
  addresses have **zero** direct `bl` callers, so the DISCOVERED path never
  applied to them either.
- **Six more addresses the code references** (`sub_82C31CB0`,
  `sub_822FB578`, `__imp__sub_83424808`, `__imp__sub_82B43BD0`,
  `__imp__sub_82B074F0`, `__imp__sub_8291F5D8` — director `FindComponent` /
  `SetYaw` and gfx-menu lookups) are also neither `.pdata` starts nor
  CONFIG entries, have zero `bl` callers and zero data-word occurrences,
  and sit in gaps — yet they linked, again via gapfill. The contrast is the
  point: gapfill saves a gap address that *starts* a segment, and saves
  nothing that sits *inside* a `.pdata` range.

## What is still open (one sub-question, honestly stated)

The SDK source, read literally, says the exception-handler-region scan
(`phase_discover.cpp:140-190`) should have caught at least the
`0x825F6A48` cluster, and the main scanner should have caught the
reachable `bl` at `0x8265A66C` inside the `.pdata` function `0x8265A638`
(size 0x17C, straight-line reachable code). The exact runtime reason the
discovery run missed them cannot be settled from this VM: the codegen run
log is not in the run #30 artifact (only the SDK build log and the game
build log are), and `rexglue.exe` cannot run here. The fix below makes the
question moot — it registers the 9 at Register time, before discovery, so
their thunks no longer depend on the DISCOVERED path at all.

## Alternatives considered

- **(a) A thunked wrapper** — a function *with* a thunk that internally
  reaches the true address. **Rejected: no such wrapper exists on this
  disc.** The named wrappers do not call the true addresses:
  `0x827349E8` (verb 513) is a bare epilogue (`lwz r12,-8(r1); mtlr r12;
  blr`) that calls nothing; `0x82735298` (verb 602) calls `0x82C4F338`,
  not SetMeter; `0x827354A0` calls `0x82C4F7B8`. The executor `0x82602DE0`
  does `bl` the interaction test, but hooking the executor is not a
  substitute for the probe — it runs the move, it does not return the
  test result — and no wrapper exists for the five director functions at
  all.
- **(b) Register the interior addresses so thunks are generated.**
  **Chosen.** This is the SDK's supported route for exactly this shape:
  `RecompilerConfig.functions` (`include/rex/codegen/config.h:45-66`,
  parsed in `src/codegen/config.cpp:177-220`), registered first in
  `phase_register.cpp`, discovered with the declared size (0 = natural
  boundaries, `phase_discover.cpp:42-90`). The repo already uses it for the
  identical shape: `0x82F54510` / `0x82F55A58` in the manifest ("True starts
  of functions whose internal block was the unresolved target") and
  `0x827688B0` / `0x82EE1A78` (tail-call targets) — all `{}` entries, all
  linked in the shipped build. No SDK patch touches discovery (grep over
  `patches/rexglue-sdk/full/*` found nothing), so stock v0.10.0 behaviour
  applies.
- **(c) Call through the game's own virtual dispatch (`bctrl` / vtable).**
  **Rejected.** The game reaches these functions through its own dispatch,
  but our code needs a plain callable symbol (`sub_X` / `__imp__sub_X`).
  Routing a cheat call through `bctrl` would mean re-implementing the
  game's virtual dispatch (finding the right vtable slot and receiver for
  each call site) — more new machinery, more guessing, and no evidence any
  slot points at these addresses (0 data-word occurrences). The CONFIG
  route gives the plain symbol directly.
- **(d) Drop the affected hooks/features.** **Last resort only, not
  needed.** Dropping the director re-target would lose Infinite Finisher,
  Infinite Signature, CPU Passive, and the OMG ring-break verb path (the
  whole cheats tab plus the already-shipped director verbs, which use the
  same five addresses). Dropping the probe would lose the Auto Reverse
  phone trace — and the probe has no alternative target with a thunk (the
  executor is not a substitute, see (a)). Nothing is dropped.

**No revert to the old addresses.** The audit proved `sub_825F1F10` /
`sub_825F4510` are epilogue no-ops and `sub_825F1DF0` /
`sub_825E7168` / `sub_823C8FB8` are mid-function entries with wild-read /
wild-write risk. They link, but they are wrong. The fix keeps the true
addresses.

## The fix

Patch: `work/run030-fix.patch` (29 lines, 1 file, **not applied**). It adds
the 9 addresses as `{}` entries to `[entrypoint.functions]` in
`wwe2k14_manifest.toml`, next to the existing same-shape precedent, with a
comment recording the run #30 failure and the caller counts:

```toml
# Run #30 link fix (2026-12-06): the v0.6.6 build failed at link time with 9 undefined
# symbols because these functions are not .pdata starts, so codegen never added them
# to its function graph and emitted no thunks for them. ...
#
# Situation director (cheats tab + director verbs):
0x825F6D10 = {} # SetMeter: stores the meter value to [data+76]; 10 direct bl callers.
0x825F9310 = {} # AddStock: 13 direct bl callers.
0x825F6BF0 = {} # RemoveStock: 10 direct bl callers.
0x825EBF68 = {} # TeamShared: 19 direct bl callers.
0x82E27D58 = {} # SetComActive: two-instruction stub (stw r4,0x64(r3); blr); 1 direct bl caller.
#
# Reversal probe (Auto Reverse phone trace):
0x8265A618 = {} # Interaction test; 46 direct bl callers.
0x8253BEC8 = {} # Reversal-move starter; 68 direct bl callers.
0x8253BE40 = {} # Reversal-move starter; 295 direct bl callers.
0x825DB0C0 = {} # State match; 1 direct bl caller (at 0x8265A66C); sits in a gap, not in any .pdata entry.
```

Before: the manifest's `[entrypoint.functions]` held 4 entries
(`0x827688B0`, `0x82EE1A78`, `0x82F54510`, `0x82F55A58`); the 9 were in
no config file, so codegen emitted no thunks for them. After: 13 entries;
the 9 are CONFIG functions, so the Register phase adds them to the graph,
discovery finds their bodies from their own entries, and the writer emits
`sub_X` + `__imp__sub_X` for each.

Why the 9 are real entries (so discovery from them works): 8 start with a
standard prologue (`mflr r12` + stack setup) and have bodies of 17–131
instructions to their first `blr` (`0x8265A618`: 131, `0x825DB0C0`: 57,
`0x825F6BF0`: 42, `0x825F9310`: 37, `0x8253BEC8`: 35, `0x8253BE40`: 33,
`0x825F6D10`: 29, `0x825EBF68`: 17); `0x82E27D58` is the 2-instruction
setter stub the fix round described (`stw r4,0x64(r3); blr`), followed by
its getter twin at `0x82E27D60`.

## Host verification (scratch worktree at `d2e998a`, patch applied)

| Check | Result |
|---|---|
| `git apply --check` | PASS |
| Manifest parses as TOML (`tomllib`), 9/9 addresses in `[entrypoint.functions]` | PASS (304 CONFIG functions total, manifest + includes) |
| Scoped cross-check: every `sub_` symbol used in `reversal_probe.h`, `situation_director.h`, `situation_director_core.h`, `gfx_menu.h` is a `.pdata` start or CONFIG-registered | PASS for all 9 + the 4 getters; the 6 remaining "not `.pdata`, not CONFIG" hits are the gapfill controls above, which linked fine in run #30 |
| Director unit test | **183 passed, 0 failed** |
| Cheats test | **39 passed, 0 failed** |
| Reversal selftest (`reversal_probe_selftest.py`: unit + 7 plants + wiring) | **14 passed, 0 failed** |
| Presets test | **33 passed, 0 failed** |
| Main tree | clean (`git status` empty); the patch and this report are uncommitted work files, as intended |

A raw grep over all of `src/` finds 3,492 distinct `sub_` addresses, of
which 633 are neither `.pdata` starts nor CONFIG entries. That is not a
finding: most are comments, string text, addresses used as values, or
references that resolve through the DISCOVERED / GAP_FILL paths in
practice — run #30 compiled 559/560 objects and the linker named exactly
9 undefined symbols, which is the authoritative list, and all 9 are covered
by this fix.

## Cache HIT/MISS — not determinable from the artifact

The three log files in `wwe2k14-logs-30` (`sdk_build_ci-sdk.log`,
`android/sdk_ci30-sdk.log`, `android/game_ci30-game.log`) contain no cache
restore/save lines. Those lines live in the workflow run log, which the
artifact does not include. No cache conclusion is drawn for run #30, and
the 58m 28s duration (vs 45m 45s for run #29) is recorded without a cause
attached. The cache goal stays open on its own terms (a proven HIT + ~20
min saving).

## Corrections to earlier reports

- The auto-reverse report's "all six key functions have zero direct
  `bl`/`b` callers" is **wrong**: `0x8253BE40` has 295, `0x8253BEC8` has
  68, `0x8265A618` has 46 direct `bl` sites (capstone-verified), and the
  executor's sites at `0x826049E0` / `0x82604B18` are real `bl`
  instructions, not `bctrl`. The game calls these functions directly all
  over the place; the "only `bctrl`" claim does not hold for them. (The
  report's other finding stands: the functions have no address
  materialisation in data — 0 data-word occurrences — so the
  `functionPointerScan` route, which is commented out in the SDK anyway,
  would not have found them either.)
- The fix report's caveat ("interior `.pdata` entries — fine for calls,
  but only the CI link proves the thunk") is now **disproved by the CI
  link**: there is no thunk. The risk it named is what failed the build.
- The fix report's caller counts (10/13/10/19/1 for the five director
  functions) are **confirmed exactly** by this independent scan.
- The `situation_director_core.h` comments naming verb 513 →
  `sub_82E27D58` and verb 602 → `sub_825F6D10` are **disproved on this
  disc** (`0x827349E8` is a bare epilogue; `0x82735298` calls
  `0x82C4F338`). The fix round already deleted the LISTING pins for them;
  this confirms that deletion was right.
- The audit's correction stands: the audit's "true increment `0x825F937C`"
  is a mid-function store, not an entry — `0x825F9310` is the entry.

## Caveats for run #31

- CONFIG registration guarantees the *symbol* exists (the link passes).
  The *body* still depends on discovery succeeding from each entry. The 9
  are real entries with prologues and decodable bodies, and the
  same-shape precedent entries already ship real bodies — but only the CI
  codegen and a phone test prove it for these 9. If discovery failed for
  one of them, the writer would still emit a stub (link passes) and the
  function would silently do nothing at runtime. Phone proof after run
  #31: the cheats actually work in a match (finisher stock / signature
  meter move), and the reversal probe logs real reversals.
- If the link still fails on any of the 9 after this fix, the fallback is
  the audit's: drop that hook/feature — but a failure at that point would
  point at discovery, not registration, and would need a fresh diagnosis,
  not a revert to the old wrong addresses.

## Next step (needs the user's go-ahead — do not do it here)

New commit with only the manifest change (`wwe2k14_manifest.toml`, +21
lines), then re-tag `android-v0.6.6` at that commit (same procedure as the
v0.6.5 rebuild: delete the local tag, delete the remote tag, re-tag, push
`unknuw-v0.5.1:main` + the tag), which triggers run #31. Do not build,
commit, tag, push, re-trigger, or touch any monitor or goal until the user
says so.
