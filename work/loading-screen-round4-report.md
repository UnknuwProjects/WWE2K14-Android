# Loading-screen tip hunt, round 4 — the GN page never runs; the versus page does

**Verdict:** the display site is still not pinned, but the hunt moved: the round-3 probe's
silence is now explained, the caller it named is identified, and the page that actually runs
during the match loading screen is found — the **versus page**, not the GN page. The patch
with this report is a **probe, not a fix**: five read-only first-seen hooks on the versus
page's vtable (slot 4 setup plus slots 5–8). The next phone run shows which of those methods
fires in the tip window, and that method becomes the round-5 target. No address is guessed.

**Phone log:** run 023 (v0.6.8), `wwe2k14_023.log`, ~6 min match. Loading window sequence 75,
frames 2549–3507; match starts at frame 3507. All addresses below are flat codegen/runtime
VAs unless marked PE-table VA. The 2K14 disc `.text` shift is 0x4E00 (see §3).

## 1. Why the ctor + GN hooks stayed silent

All three round-3 hook targets exist as thunks in the emitted code
(`codegen-run-fixed`, reused from the v0.6.6 crash round):

| Hook | Emitted thunk | Runs in run 023? |
|---|---|---|
| load `sub_82803080` | `wwe2k14_recomp.26.cpp:10011` | Yes — 15 times, frames 217–231, boot only |
| "ctor" `sub_82807D68` | `wwe2k14_recomp.167.cpp:9726` | **No — zero lines** |
| GN `sub_828079A0` | `wwe2k14_recomp.277.cpp:10114` | **No — zero lines** |

The hook symbols are correct — the load hook firing proves the PE-name mapping works, and
the other two use the same naming scheme with emitted bodies at the same addresses. The
silence is real: the functions never ran. Three separate reasons, each verified:

**(a) `sub_82807D68` is not a constructor.** Its full emitted body (`recomp.167.cpp:9726–9820`)
never stores a vtable pointer. It is a setup function: if `[obj+136] != 0` it calls the GN
function `sub_828079A0`, zeroes `[obj+136]`, and returns; otherwise it takes an init path
(calls `sub_8281B028`; if nonzero sets `[obj+36]=1`, calls `sub_8281B518`, calls vtable slot
4 and slot 26 on the object, calls `sub_8281B008`, then more). Round 3's "constructor" label
and its claim that the ctor "sets the object's two vtables" are wrong. The function is
reachable only through a vtable: it sits at **slot 4 of the vtable at 0x82034A20**
(`image.bin` file offset 0x34A20, `.rdata`), alongside the shared base slots
0–3 (`0x833435B0`, `0x8293A178`, `0x829F80D8`, `0x82B2A2C0`).

**(b) The GN function has exactly one caller, and it never ran.** The only call to
`sub_828079A0` anywhere in the emitted code is inside `sub_82807D68` (`recomp.167.cpp:9753`).
`sub_82807D68` itself has **no direct callers** anywhere in the emitted code. Pages are built
by calling vtable slot 4 on the page object, and in run 023 the builder never took the GN
case — so the GN page (`/LOAD/GN%02d`) was never built in this flow.

**(c) The GN page is the wrong page for this flow.** The screen the user sees during
sequence 75 is the **versus screen**, built by a different builder case. Its setup function
`sub_8284D098` runs during sequence 75 (frame 3274) and sets the wrestler names plus "VS."
through GetString (ids 43010 `'???'` and 40463 `'VS.'`, via the element-text helper
`sub_8284CD18`, which `sub_8284D098` calls twice at `recomp.154.cpp:11515` and `11560`).
The GN class's update methods (vtable slots 15/16/17: `0x82803150`, `0x828031A0`,
`0x82803230`) belong to a class that never runs in a Quick Match flow.

## 2. What `0x82C303C4` is, and where it leads

`0x82C303C4` is a return address inside **`sub_82C302A0`** (`recomp.3.cpp:17492`), a
PAC-manager/framework function in the `0x82C3xxxx` region. It enters a critical section
(`RtlEnterCriticalSection` on a global lock), sets `[global+140]=1` and `[obj+104]=1`, and
walks element lists calling **vtable slot 1** (`[vtable+4]`, `bctrl`) on each object — three
such call sites in the function (return addresses `0x82C302F4`, `0x82C3031C`, `0x82C303C4`).
All 15 tiprobe lines in run 023 carry `lr=82C303C4`, the third loop.

So the load method `sub_82803080` is a **shared element-load implementation** (it does
element-name matching against `"MipmapData"`, `"ShapeName"`, `"TextureName"`, `"MipmapBias"`,
`"NumOfData"`), reached through a slot-1 path on **boot-layout elements** — not
GN-class-specific, and not the tip display. It fires at boot only (frames 217–231) because
that is when the boot layout's elements are walked; the versus screen's elements are loaded
by a different path (zero load-method lines during sequence 75).

**Open sub-question (recorded, does not change the conclusion):** the big-endian value
`0x82803080` occurs only **twice** in all of `image.bin` (file offset 0x345B0 = GN vtable
slot 14, and offset 0x1F6F98 = a data word) — no static vtable holds it at slot 1. How the
slot-1 call resolves to it at runtime (a derived-class vtable sharing the GN table's tail —
e.g. a vtable pointer of 0x820345AC would put the load method at slot 1 — or a runtime-built
table) is unproven; a grep of the emitted code for `0x820345AC` stores found nothing. The GN
class itself never ran, so this gap only matters if the shared load method is ever needed
as a hook point again.

The GN vtable itself was re-verified by reading `image.bin` at file offset 0x34578
(`.rdata`, delta 0): slot 0 = `0x828035C0`, slot 14 = `0x82803080`, slot 15 = `0x82803150`,
slot 16 = `0x828031A0`, slot 17 = `0x82803230`, slot 21 = `0x4C47414C` (`"LGAL"`). The
"secondary vtable" `0x8203456C` is the same table shifted −12 bytes (its slot 17 is the same
word as primary slot 14).

## 3. Coordinate correction (round 3's "flat VAs" were wrong)

The true codegen/runtime VAs are the **PE-named ones**: ctor `0x82807D68`, GN `0x828079A0`,
load `0x82803080`. Proven by prologue disassembly with Capstone at the matching file
offsets (`.text` shift 0x4E00: file offset = VA − 0x82000000 − 0x4E00):

- `0x82807D68` → file offset 0x807D68: `mflr r12; stw r12,-8(r1); std r31,-16(r1);
  stwu r1,-96(r1); lwz r11,136(r3)` — a real prologue.
- `0x828079A0` → 0x8079A0: `mflr r12; bl __savegprlr_28; stwu r1,-160(r1); mr r28,r3;
  li r4,16` — a real prologue.
- `0x82803080` → 0x803080: byte-identical to the emitted `sub_82803080`.

Round 3's "flat" values (ctor 0x82802F68, GN 0x82802BA0, load 0x827FE280) point **mid-function
into other code** (0x802F68 = `mtlr r12; blr`, the end of another function; 0x802BA0 =
`cmpwi r11,2; bne...`; 0x7FE280 = a string-compare loop). The refined rule: the −0x4E00 shift
applies **only** to addresses read off `image.bin` through its PE section table
(disassembler VAs). It does **not** apply to stored pointer values (vtable entries, data
words) or to emitted-code function names — those are already true (flat/runtime/codegen)
VAs. Round 3 misapplied it to the three tiprobe targets; the hook symbols (PE-named) were
correct all along, which is why the load hook works.

## 4. What displays the tip during sequence 75 — not pinned yet

What is known about the tip window (run 023, sequence 75, frames 2549–3507):

- The versus setup `sub_8284D098` runs at frame 3274 and sets names + "VS." via GetString.
  The tip's ids (4081/4090) never appear in the getter log — the tip is not set through
  GetString.
- The tip leaf exists **only** in `LoadHD.pac` / `LoadSD.pac` (leaf 10). A decoded search of
  the menu PACs for the tip title (`CATAPULT CATCH FINISHERS`) found it in `LoadHD.pac`
  leaf 10 of ~80 loading screens (all 67,212 B) and **nowhere** in `menuHD.pac`,
  `MnLayHD.pac`, or `MatchHD.pac`.
- `LoadHD.pac` is first opened at **frame 3492** in run 023 — ~15 frames (0.24 s) before
  the match starts at frame 3507. Run 021 shows the same pattern (opened at 2843, 15 frames
  before match start at 2858). The tip must therefore be read from the PAC buffer **after**
  it loads, so the reader sits downstream of the PAC load, in the code that runs at/after
  frame 3492 (or a per-frame update of the versus-screen class that checks the PAC state).
- The 12 immediate-747 sites in the emitted code are the same 12 round 3 found; none is
  identifiable as the tip pick (no `* 12` multiply pattern in the emitted code, and the
  game's random function is not named `rand` there).
- The PACH record byte-swap parser at flat `0x82C38E78` (PE `0x82C3DC78`) is **not in the
  codegen graph** (no `DEFINE_REX_FUNC`), so it has no hookable thunk. Hooking it would
  need a CONFIG entry for a non-graph address — the exact mechanism that split a function
  and aborted the game in v0.6.6 — so it is not a probe target.

**Evidence gap, stated plainly:** the function that reads leaf 10 after `LoadHD.pac` loads
and writes the tip title/body onto the loading screen's elements is not identified offline.
The getter probe cannot see it (no GetString call), the PAC-load log only timestamps the
open (frame 3492), and no static signature (747 count, record stride, random pick) isolates
it. Guessing an address would be exactly the mistake this hunt exists to avoid.

## 5. The versus page's vtable — the probe targets

Reading `image.bin` at file offset 0x37F68 (`.rdata` → guest VA `0x82037F68`, duplicated at
0x61808 → `0x82061808`) gives the versus page's vtable. Slots 0–3 are the shared base
(`0x833435B0`, `0x8293A178`, `0x829F80D8`, `0x82B2A2C0` — the same prefix as the GN page's
vtable at `0x82034A20`); slots 4–8 are the page's own methods:

| Slot | Function | `.pdata` | In graph? | Notes |
|---|---|---|---|---|
| 4 | `sub_8284D098` | START | yes (`recomp.154.cpp:10915`) | Setup; runs at frame 3274, sets names + "VS." |
| 5 | `sub_82847E70` | START | yes (`recomp.30.cpp:10312`) | Calls `sub_827E57C8`, `sub_827E62A8` (page-management helpers near the builder) |
| 6 | `sub_8284CB30` | START | yes (`recomp.104.cpp:10621`) | Near the element-text helper `sub_8284CD18` |
| 7 | `sub_8284B1B0` | START | yes (`recomp.286.cpp:10601`) | — |
| 8 | `sub_8284B490` | START | yes (`recomp.212.cpp:10456`) | — |

All five are `.pdata` STARTs (classified from the image's `.pdata` section: 58,341 function
starts, big-endian u32s, first `0x82250000`, last `0x83596C48`) and all five have emitted
thunks, so **no CONFIG entry is needed and none is added**. (A note on method: the `.pdata`
entries are big-endian, like the rest of the XEX image — parsing them little-endian gives
garbage end addresses; the round-3 report's `.pdata` note should be read with that in mind.)

For comparison, the GN page's vtable at `0x82034A20` has slot 4 = `sub_82807D68`, slot 5 =
`0x82809538`, slot 6 = `0x828076B8`, slot 7 = `0x82807760`, slot 8 = `0x828077D8` — all
`.pdata` STARTs, all in the graph — but the class never runs in a Quick Match flow, so its
slots are **not** hooked here. They stay available if a future run takes the GN page (a
different game mode may build it).

A second table at file offset 0x1F8F20 holds `{function pointer, 0x4000xxxx}` pairs and
registers both `sub_8284CD18` and `sub_8284D098` (plus `sub_8284CAF0`, `sub_8284CB30`,
`sub_8284D5F8`, `sub_8284D720`, `sub_8284D790`, …) — corroboration that the versus setup and
its text helper are registered entry points, not inlined code. No direct `bl` to
`sub_8284D098` exists in the emitted code, so like the GN setup it is reached through a
table/vtable, not a direct call.

## 6. The probe patch (`work/loading-screen-round4.patch`, NOT applied)

Five read-only hooks in `src/gfx_menu.h`, after the round-3 hooks, same pattern (call the
original first, then log; gated behind the existing "Lacak teks game" cvars;
`[tiprobe]` tag). Each logs its **first run only** (mutex-guarded `g_tiprobe_seen` set,
mirroring the getter probe's `g_text_seen`), with caller `lr` and frame — at most five
lines per run, so the log stays clean even if slots 5–8 run every frame:

- `versus slot4 8284D098 first seen lr=… frame=…` — pins the versus page build and reveals
  the slot-4 caller (the page manager's dispatch).
- `versus slot5 82847E70 first seen …` / `slot6 8284CB30 …` / `slot7 8284B1B0 …` /
  `slot8 8284B490 …` — whichever fires in the tip window (frames 3492–3507 in run 023, or
  the corresponding window in the next run) is the tip-setter suspect for round 5.

The three round-3 hooks are left untouched: the load hook is still useful (boot-only
firing is itself a signal), and the ctor/GN hooks document the negative (they should stay
silent in a Quick Match flow — if either ever fires, the GN page was built, which changes
the hunt).

**Phone procedure (one Quick Match, "Lacak teks game" ON, same as run 023):**

1. Play one 1P-vs-CPU Quick Match and send the log.
2. Decisive lines: the five `versus slot… first seen` lines and their frames. The slot
   whose first-seen frame lands in (or just after) the `LoadHD.pac` open is the round-5
   target: read its body fully, find the leaf-10 read and the element write, and hook the
   display site to substitute Indonesian by `str_id`.
3. Expected negatives: ctor/GN hooks stay silent; the load hook fires at boot only;
   `LoadHD.pac` opens ~15 frames before match start, as in runs 021/023.

## 7. What was not redone

- Hooking the generic PACH leaf reader (round-3 approach (b)): the parser is not in the
  codegen graph, so a read-only probe on it is not available without a CONFIG entry, and
  CONFIG entries for non-graph addresses are the proven crash risk. Not attempted.
- Patching the PAC data (round-3 approach (c)): the PAC lives in the user's read-only ISO;
  the launcher would have to copy and rebuild the 56 MB file. Still rejected without the
  user's say-so, and unnecessary while the display site is unpinned.
- Re-hooking the state-match function: not touched (its CONFIG thunk aborted the game —
  `work/v066-crash-report.md`).

## 8. Host verification

- `git apply --check` on a clean `31298c3` worktree: **PASS** (patch regenerated from the
  applied tree, so the hunk headers and index line are canonical).
- Presets test: **39/39** on the patched tree (33 + the 6 low-30fps checks v0.6.8 added).
- Logs sweep: **27/27** on the patched tree.
- `git status` clean; HEAD still `31298c3` (v0.6.8). No build, commit, tag, or push.
- No codegen run was needed: the patch touches no CONFIG entry and no hook address outside
  the codegen graph — all five targets already have emitted thunks, and all five are
  `.pdata` STARTs. The CI build remains the compile check for `src/gfx_menu.h` (it needs
  the ReXGlue headers, which are not on this VM); the hooks mirror the round-3 pattern
  line for line, and the new `g_tiprobe_mutex` / `g_tiprobe_seen` pair mirrors the
  `g_text_mutex` / `g_text_seen` pair already in the file.
- Syntax check of the new hooks against a stub modelling the SDK macros: **PASS**
  (same check as round 3).

## 9. Corrections to earlier reports

- Round 3's "flat VAs" (ctor 0x82802F68, GN 0x82802BA0, load 0x827FE280) are wrong — 0x4E00
  too low (§3). The hook symbols were right; the report's numbers were not.
- Round 3's "constructor" label for `sub_82807D68` is wrong — it never stores a vtable
  pointer (§1a). It is the GN page's slot-4 setup method.
- Round 3's claim that the loading screen "is the GN class" is wrong for the flow the user
  actually plays: the match loading screen is the versus page; the GN page is never built
  in a Quick Match (§1c, §5).
- The auto-reverse report's "zero direct `bl`/`b` callers" style of reasoning does not apply
  here: `sub_8284D098` has zero direct callers yet demonstrably runs (via its vtable slot),
  and `sub_82807D68` has zero direct callers and demonstrably does not run (via the hook).
  Direct-caller counts are not evidence of running; the hook log is.
