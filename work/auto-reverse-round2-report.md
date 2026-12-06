# Auto Reverse, round 2: the live reversal does not use the executor or move 1250

Date: 2026-12-06. Base: v0.6.8 (`31298c3`). No build, no commit, no tag, no push.

## Verdict

The executor + move-1250 model is dead in live play, and the hunt now knows what replaces it.
A successful RT reversal assigns a **paired move** — one move to each of the two wrestlers —
through `sub_824EEAB8` (codegen VA; `0x824F38B8` as read off the PE-table image), which
bypasses the two single-character move starters the probe hooks. That is why run 023 logged
zero executor-site lines and zero move-1250 lines while the user reversed several times: the
probe was watching the wrong door.

No Auto Reverse fix is in this round. The target is not pinned yet — the pair is known only
as a leading candidate, moves 362/772 — so the deliverable is a **refined probe** that pins
both the triggering site and the pair on the next phone run. Guessing the pair and shipping
a cheat on it would be exactly the mistake the v0.6.6 crash taught us not to make.

## What run 023 proved

Run 023 (v0.6.8, ~6 minutes, ~5.2 minutes in the ring, CPU Passive off, cheats on) logged
25 first-seen lines. The interaction test `sub_82655818` was called from 6 sites, every first
call returning 0. 19 distinct moves started through the two hooked starters. Zero
executor-site lines. Zero move-1250 lines. The user confirmed they reversed several times
in that match ("Ya, sempat reversal beberapa kali", 22:57 WIB). The run was long and active,
so the finding stands.

Two things this does and does not rule out:

- Ruled out (every-hit logging): the executor path never ran, and move 1250 never started.
  The reversal in live play uses neither.
- Not ruled out: a later nonzero return from one of the 6 sites. First-seen notes record
  only each site's first call result, so a nonzero return during an actual reversal was
  invisible in this log. The refined probe closes exactly this gap.

## What the 6 interaction-test callers do

All addresses are codegen VAs (flat mapping: VA = image base + file offset). The test itself
is `sub_82655818`; it takes five arguments (r3..r7, logged as a..e) and returns 0, 1 or 2.
It returns 1 only when the state match fires — the two structs are in a matching
interaction state — and it writes a mode byte (1, 2 or 3) to [struct+0xA1B] as it goes.
It reads no button. The RT press feeds one of the fields the state match reads, upstream;
that mapping is still the open gap (see "Still not known").

The test has 46 direct `bl` callers (raw-word scan of `.text`, verified against the emitted
code — the hunt's 47 counted one caller twice; corrected here and in the patch). Only 6 of
them ever called it in run 023.

| Site (flat VA) | What it is | Args in run 023 | What a nonzero return does here |
|---|---|---|---|
| `0x8267D350` | Interaction validity check in `sub_8267D180` | a, 1, 1, d, 1 | Result kept in r30; if [d+0x158] != 0 the mode byte [a+0xA1B] is cleared to 0. Then a long place-byte chain (values 0/4/5). No move is started. |
| `0x825517B0` | Interaction handler, 62 instructions | a, 1, 0, d, 0 | **Prime candidate.** On nonzero, a switch on [r31+0x1C] (0..5) assigns the paired moves **362/772** through `sub_824EEAB8` in 3 of 4 branches; the fourth calls `sub_82671568` instead. |
| `0x8253F018` | One branch of a 1,960-instruction state machine | a, 0, 0, d, 1 | On nonzero with r26 == 30 or 40, writes 1333 to [[r31+0x1C]] and calls `sub_8267F500` — a stats/recording function, not a move start. No move is started here. |
| `0x825D6624` | "Can this move be reversed" evaluator, next to the state match | a, 1, 0, d, 1 | On nonzero, calls `sub_8267F648` and `sub_82539088`, then a chain of seven move-validity checks (`sub_8256E110`, `sub_82567788`, `sub_82569B88`, `sub_8256E168`, `sub_825677C8`, `sub_82569C28`, `sub_8256E1B0`) against the move in [[r31+0x1C]]. It judges; it does not start anything. |
| `0x825541A8` | Inside the find-the-nearest-opponent helper `sub_82554150` | a, 2, 0, 0, 1 | **Prime candidate.** Same arguments as the executor's reversal check (b=2, c=0, d=0, e=1). On nonzero, place checks, then either move 545 through `sub_824F37B0` or the paired moves **362/772** through `sub_824EEAB8`. |
| `0x825582C8` | Interaction setup in `sub_825581A8` | a, 1, 0, d, 1 | On any result, calls `sub_824F8FC0` with (d, [a+0x4C4], result) — a validator that looks the state up in a table and runs four more validity checks. It gates; it does not start anything. |

Two of the six sites can produce a reversal on a nonzero test, and both produce the same
pair: `0x825517B0` and `0x825541A8` both assign moves **362/772**. That pair is the leading
reversal candidate. It is not proven — 362/772 may also be an ordinary grapple pair, since
the helper assigns it whenever the test returns nonzero during normal nearest-opponent
validation. Only the phone trace can separate the two uses, by frame.

The other four sites are evaluators, not executors: they read the test result, update a mode
byte or a counter, or judge whether a move can be reversed, and none of them starts a move.
That is consistent with the run-023 log — all six returned 0 on first call, and no reversal
move appeared through the hooked starters.

## What move/state a successful RT reversal actually uses

The reversal is a **paired move assignment**, not a single move start. `sub_824EEAB8`
(flat VA; PE-table `0x824F38B8`) takes (first wrestler, second wrestler, move in r5, move in
r6) and assigns each move through `sub_82670268` (flat `0x8266B468`): that function looks the
move up by id in a table, instantiates it against the wrestler's [char+0x4C4] state, and
writes the move id into the instance. It never calls the two single-character starters
(`sub_825370C8` / `sub_82537040`), so every move it assigns was invisible to the probe.

Pairs the static code assigns through it (move in r5, move in r6):

| Pair | Assigned from |
|---|---|
| 362 / 772 | `0x825517B0` nonzero path (3 of 4 switch branches); the nearest-opponent helper's later branch |
| 332 / 333 | The nearest-opponent helper's early path |
| 560 / 423 | The move dispatcher in `wwe2k14_recomp.331.cpp` |
| 378 / 379 | Same dispatcher, another branch |
| 678 / 679 | Same dispatcher, another branch |
| 323 / 772 | Same dispatcher, another branch |

`sub_824EEAB8` has 159 direct `bl` callers. It is the game's general two-wrestler move
assignment — grapples, reversals, double-team moves all go through it — so the pair alone
does not name a reversal. The probe logs every call with both moves, both wrestlers, the
caller and the frame; the user's reversal times pick the pair out of that list.

The five move-starter callers from run 023 are all generic dispatch, not reversal-specific:

| Caller | What it is | Moves seen in run 023 |
|---|---|---|
| `0x826A4010` | "Start the move in slot [r31+0x18]" in `sub_826A3ED8` | 100–103 (basic moves) |
| `0x826BE9BC` | Central move dispatcher, move id from the stack | 50042, 50140, 50149, 50464, 51058, 51328 |
| `0x826BE910` | Same dispatcher, another branch | 50261, 50393 |
| `0x8253C868` | Per-frame move executor reading a queued move from a struct | 50293, 50326, 50596 |
| `0x826D4540` | "Start the queued move for this wrestler" in `sub_826D44A0` | 800, 805, 810 |

None of these is a reversal site. The 50xxx moves are high-id match moves (signatures and
finishers live in that range); 100–103 are basic moves; 800/805/810 arrived within half a
second of each other and look like one sequence. The reversal is not among them.

One more note on the move notes: first-seen is keyed by (entry, move), not by caller, so
a move's first-seen line names only its first caller. A move started from a second site
later in the match leaves no line. The 19 moves in run 023 are the distinct moves, not the
distinct callers.

## The refined probe (the patch)

`work/auto-reverse-round2.patch` — four files, no manifest change, no CONFIG entry. It is
a probe, not a fix: it only reads and logs, and every hook calls the original first.

Two new log lines, both every hit:

- `82655818 NONZERO from <lr>: a=... b=... c=... d=... e=... -> <result>` — every
  nonzero return from the interaction test, from any site. This closes the first-seen gap:
  if one of the six sites returns nonzero during a reversal, this line names it.
- `pair assign 824EEAB8: a=... b=... moves <x>/<y> caller <lr>` — every paired-move
  assignment, with both wrestlers, both moves and the caller. This opens the door the old
  probe never watched: if the user reverses and a pair appears at that frame, that pair
  is the reversal.

The existing lines are unchanged: executor-site lines still log every hit, move-1250 lines
still log every hit, first-seen lines still log once per site or move. The nonzero line
does not double-log executor sites (they keep their own line), and a site first named by a
nonzero line is marked seen, so a later zero call from the same site does not repeat it.

The fourth hook is `sub_824EEAB8`. It needs no manifest entry: codegen already emits its
thunk — 159 direct `bl` callers put it in the graph by bl-target discovery — and the
emitted code is the real function, not a fragment. Verified in the round-5 codegen run
(`codegen-run-r5/generated/default/`, see below): the thunk at `wwe2k14_recomp.41.cpp:4400`
is 44 lines, prologue through `blr`, with both `bl sub_8266B468` calls exactly as the disc
disassembly has them, and no `Unresolved`/`error`/`fatal` anywhere in the run.

Deliberately not hooked: the follow-up dispatcher `sub_82602588` (flat VA). Its body spans
past its `.pdata` entry's end — the switch targets sit past the entry boundary — which is
the exact pattern that crashed the game with the state-match thunk in v0.6.6. Its switch
value is also not needed to pin the reversal: the pair log and the nonzero log do that.
Its switch mapping is confirmed anyway (disc disassembly + the dead report's emitted code):
[struct+0xE4] == 1 → `sub_825FF9B8`, 2 → `sub_825FC9F8`, 3 → `sub_825FFBB8` (reversal site 1),
4 → `sub_825FFCF0` (reversal site 2), 5 or 6 → `sub_825FCAD8`, 7 → `sub_825FB330`.
It has 8 direct `bl` callers, not 5 as the dead report said
(`0x824F1DD8`, `0x824F2DE4`, `0x824F438C`, `0x825EC5B0`, `0x825EC714`, `0x826050A0`,
`0x826D9514`, `0x826D96E4`).

## Corrections to earlier reports

- The interaction test has **46** direct `bl` callers, not 47. The raw-word scan of `.text`
  reproduces 46, and the emitted code agrees (the test's call sites are the same 46).
  The patch corrects the count in `reversal_probe_core.h` and `reversal_probe.h`.
- The follow-up dispatcher has **8** direct `bl` callers, not 5 (same scan).
- The `.pdata` entries are 8-byte {FunctionStart, UnwindInfo} records: the second word is
  unwind info (`0x4000XXXX`), not an end address. A function's end is the next entry's
  start. An early draft of the round-2 helper parsed the second word as an end address
  and classified everything as a gap; the corrected parse is in
  `~/workspace/scratch-v066-crash/rev2.py` (the helper also had a branch-target bug:
  a PPC branch target is the branch instruction's own address plus the displacement,
  not +4 — the first draft's scan found zero callers for every target until that was
  fixed).
- With the corrected parse, every address in this hunt classifies INTERIOR to its
  `.pdata` entry — including the interaction test, both move starters, the state match,
  the gate, the dispatcher and `sub_824EEAB8`. INTERIOR alone does not block a hook: the
  interaction test is INTERIOR and its hook has fired on the phone since v0.6.6. What
  matters is whether the emitted thunk is the real function, which is why the codegen
  run is part of the verification.

## Host verification

Worktree: clean `31298c3` (`/tmp/wwe2k14-r5`), patch NOT applied to the real tree.
`git status` clean in the real repo; the only new files are this report and the patch.

- Reversal selftest: **17 passed, 0 failed** (13 before + 4 new checks for the two new
  log lines), **9 plants caught** (7 before + 2 new), wiring checks pass (4 hooks, 4
  `REX_EXTERN`s, every hook calls the original). `tools/reversal/reversal_probe_selftest.py`.
- Presets: **39/39**. Logs sweep: **27/27**.
- Director: **183/183** (unit checks run, PASSED).
- `git apply --check` on a clean `31298c3` worktree: **PASS**; the patch also applies
  cleanly there (4 files modified) and the selftest passes on the applied tree (17/17).
- Codegen run (`codegen-run-r5`, ReXGlue v0.10.0, current `31298c3` manifest, 12 entries,
  no `0x825DB0C0`, no `0x824EEAB8`): exit 0 in 528.3 s; 693 files written; zero
  `Unresolved` / `error` / `fatal` in stdout (0/0/0; no separate `codegen.log` — stdout
  is the record, as in the re-addressing round); zero `Unresolved` / `REX_FATAL` in the
  generated code; the `sub_824EEAB8` thunk is byte-identical to the crash round's
  (`wwe2k14_recomp.41.cpp:4400`, 44 lines). The manifest is unchanged, so this run
  reproduces the crash round's fixed-manifest output for the entries that matter.

Honest limits: `src/reversal_probe.h` itself cannot compile on this VM — it needs the
CI-only ReXGlue headers (`rex/hook.h`, `rex/logging.h`) — so the CI build is the compile
check for the hook, as it was for every earlier probe round. The core header and the test
compile and pass here. The probe's first-seen sets are per-match (function-local statics),
so a long session does not grow them without bound; the every-hit lines are bounded by
how often the game calls those functions, which for the pair assign is once per
two-wrestler interaction start, not once per frame.

## Phone procedure (what the user must do next)

Ship this probe in the next build (it rides with whatever else ships; it changes no
gameplay and needs no new launcher setting — it logs whenever a match runs).

1. Play one normal match. Reverse at least 3 times, and note the clock time of each
   reversal (or just reverse as often as you can and say roughly when).
2. Send the `logs/` zip as usual.

What the log will show, and what it decides:

- A `NONZERO` line names the triggering site. If it is `0x825517B0` or `0x825541A8`,
  that site is the reversal path. If no `NONZERO` line appears at all despite reversals,
  the reversal does not go through the interaction test at all, and the hunt moves to
  the pair log alone.
- A `pair assign` line at (or just after) a reversal's frame names the pair. If it is
  `moves 362/772`, the leading candidate is confirmed. If it is another pair, that pair
  is the answer instead. If several pairs appear near each reversal, the one that appears
  at every reversal and at no other time is the one.
- The two lines together give the fix: hook the triggering site (or the pair assign
  itself) and force the pair the way the game's own code does it — the same shape as the
  cheat tab's director verbs, which call the game's own add/set functions rather than
  writing fields by hand.

## Still not known

- The RT input mapping. The test reads no button; the press feeds one of the state-match
  fields ([B+0x4C4], [A+0x28], [A+0x24]) upstream. The probe observes the effect (a
  nonzero return, a pair assignment), not the input. The fix will not need the mapping
  if it forces the pair directly — but if the game's own reversal gate checks the input
  field, the fix will need it, and that is a live phone trace (or a targeted static hunt
  from the input side), not something this round can settle.
- Whether 362/772 is the reversal pair or an ordinary grapple pair. The probe run
  decides it.
- Whether the dispatcher cases 3/4 (the executor's cases) ever run in any match type.
  Run 023 says no for a normal singles match. Other match types (tag, multi-man) may
  differ; the probe does not cover that question, and it does not need to — the live
  reversal is already pinned to the pair path.

## Method and evidence

- Disc image: `~/workspace/scratch-v066-crash/image.bin` (SHA-1
  `f783c72becabab1f78ca98f7ab767145ca4eacdb`), the AES-128-CBC decryption of
  `default.xex` (title 545408B2). The ISO was never modified.
- Disassembly helper: `~/workspace/scratch-v066-crash/rev2.py` (capstone 5.0.7,
  corrected `.pdata` parse, corrected branch-target math). Dumps:
  `rev2-dumps.txt` (test body, dispatcher switch, the 6 test callers),
  `rev2-dumps2.txt` (test success path, nearest-opponent helper, `sub_824F38B8`,
  `sub_824F8FC0`, `sub_8267F500`), `rev2-dumps3.txt` (`sub_824F8FC0`,
  `sub_82670268`, the 5 move-starter callers).
- Emitted code: `~/workspace/scratch-v066-crash/codegen-run-fixed/generated/default/`
  (crash round) and `codegen-run-r5/generated/default/` (this round, current manifest).
  All 11 run-023 LRs were located in the emitted code first, then confirmed in the disc
  disassembly; the two agree on every call site.
- Phone log: `~/workspace/scratch-logs-v068-test/logs/logs/wwe2k14_023.log` (run 023,
  v0.6.8), 25 first-seen lines, re-read for this round.
