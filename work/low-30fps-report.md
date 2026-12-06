# 30 fps default for the LOW tier (v0.6.8)

Date: 2026-12-06. Branch `unknuw-v0.5.1`, on top of HEAD `e996b99`
(v0.6.7). Patch: `work/low-30fps.patch` (6 files, +62/−14, **not applied**).
**Not committed, not pushed, no build.**

## 1. Why this exists

Run 020 (v0.6.7, the user's phone: Xiaomi 22101316G, Dimensity 1080,
Mali-G68 MC4, 120 Hz, 1080×2400) played a full match at LOW with the crowd
already at 0, shadows / depth of field / film grain off, and dynamic
resolution on. It held 60 fps for ~85 s, then fell to 25–58 fps (worst
5 s window 24.7 fps at t=150 s), recovering only partly to 43–58 fps late.
Frame averages by bucket: 12.0 → 18.9 → 23.7 ms (early / middle / late);
GPU work only 9.7 → 10.7 → 12.7 ms; game CPU 2.8 → 6.5 → 7.6 ms; present
gap 16.8 → 21.8 → 24.8 ms. Overall: avg frame 16.8 ms, p95 32.3 ms, 52%
of frames over 16.7 ms, 4% over 33.3 ms. `gpu_mhz` is empty, so thermal
throttling is suspected but not proven. Memory was fine (available 2.62 GB
→ 1.40 GB worst, no LOW_MEMORY).

Two things follow. First, the crowd is not the main cost: density 0 was
confirmed in the run's launcher log and the match still got heavy. Second,
60 fps solid for a full match is not reachable through settings on this
phone — everything is already at its minimum, and dynamic resolution was
already at its floor (360 rows). This is the phone run audit finding F3
(`work/v066-audit-report.md`) was waiting on: "prove with a phone run on
`frame_rate = 3` (30 fps mode) comparing p95; fix direction is a 30 fps
default for the LOW tier."

## 2. Design: a default, not a forced lock

**30 fps is the LOW tier's default. A player who wants 60 can still pick
it.** Three reasons:

- The user's phone held 60 for the first ~85 s. A player who plays short
  matches may prefer 60, and taking the choice away would punish them for
  the late-match drop.
- The existing design already says so: the LOW preset offers 30 and 60
  only (`FpsLockShown`), and Session 95's rule is "the individual settings
  take priority but yes they start with our safe low defaults."
- The v0.6.1 change that set LOW's lock to 60 ("dynamic resolution drops
  the picture on its own when the GPU is heavy") is now disproven by run
  020 for this phone class — but it was a real observation on other
  hardware, so 60 stays on the row instead of being removed.

The one thing a default must do, and this patch does, is **reach the
phones that already have settings saved**. Changing the struct defaults
(`frame_rate = 1`, `fps_lock = 0` in `mobile_settings.h`) would only reach
fresh installs: the user's file already holds 1 / 0, and a saved value
wins over a default. The audit's crowd note made the same point about the
crowd slider. So the patch uses the existing one-time migration pattern
instead (see §3).

## 3. What changes

### The gap this closes

The LOW **preset** already said 30 fps (`frame_rate = 3`), but the AUTO
tier — what every phone actually runs — never applied it. AUTO → LOW on a
phone only wrote the starting crowd (70%) once (`ApplyLowStart`); the
frame rate stayed at the struct defaults, 60 everywhere with no lock.
Run 020's PLAY line proves it: `--wwe2k14_quality_note=LOW_auto_phone`
with no `--wwe2k14_step_hz` flag at all.

### The files

| File | Change |
|---|---|
| `src/launcher_mobile/presets.h` | LOW preset: `fps_lock` 60 → 30; note EN/ID "locked to 60 FPS" → "locked to 30 FPS"; header comment corrects the v0.6.1 rationale with the run 020 numbers. New pure predicate `Low30Applies(quality_tier, frame_rate, fps_lock)`. |
| `src/launcher_mobile/ingame_panel.h` | The panel's mirrored LOW preset: same `fps_lock` 60 → 30 and note change. The panel keeps its own copy of the table (the game cannot include the launcher's header); changing only the launcher's copy would leave the two sides disagreeing about what LOW means. |
| `src/launcher_mobile/mobile_settings.h` | New flag `low30_applied` (load + save) and `ApplyLow30(Settings&)`, mirroring `ApplyLowStart`. |
| `src/launcher_mobile/mobile_main.cpp` | `Start()`: a one-time block next to the tier-defaults block. |
| `tools/tests/presets_test.cpp` | LOW expectations 60 → 30; 6 new checks (see §6). |
| `work/launcher-indonesian-translation-cpp.csv` | Row 576: the LOW note text, EN + ID. |

### The migration, exactly

`Low30Applies` returns true only when all three hold:

- the tier is LOW (`quality_tier != 2`, so AUTO and LOW move, STANDARD does not);
- `frame_rate == 1` (the untouched default);
- `fps_lock == 0` (the untouched default, off).

When it applies, `ApplyLow30` writes `frame_rate = 3` and `fps_lock = 30`
and returns true. `Start()` runs it once per LOW file, guarded by the new
`low30_applied` flag, and saves.

The old `tier_defaults_applied` flag cannot be reused: it is already true
on the user's phone (the crowd move ran long ago), so a migration gated
on it would never fire. The new flag is deliberately **not** set for
STANDARD files — the block only runs when the tier is LOW — so a player
who switches to LOW later still gets the default.

Who moves and who does not:

- The user's phone (AUTO, `frame_rate = 1`, `fps_lock = 0`): **moves** to
  3 / 30 on the first launcher start after the update.
- A fresh install: **moves** (struct defaults are 1 / 0, tier LOW).
- A player who picked the LOW preset (frame_rate 3, fps_lock 60) or any
  explicit rate (60, 120, 30FPS): **stays**. An explicit pick is never
  overwritten.
- STANDARD tier: **stays** at 60, and the flag is left unset.

MEDIUM and HIGH are untouched: same `frame_rate = 1`, same `fps_lock =
60`, same step rate. The patch changes nothing about 60 fps behaviour
for them.

### What the launcher and the panel show after the change

- The launcher's FRAME RATE row shows `30FPS (EXPERIMENTAL)` selected and
  the FPS LOCK row shows `30 FPS` selected for a migrated LOW file. The
  LOW note under FPS LOCK ("LOW offers 30 and 60 only: 30 is the
  steadiest on a weak phone.") is already accurate and unchanged.
- The panel reads the same keys from `launcher_settings.json` at open, so
  it shows the same values with no panel code change beyond the mirrored
  preset table. Picking LOW in the panel now writes lock 30 (it wrote 60
  before), and picking 60 on the row still works in both places.
- A manual change sticks: the migration runs once, and the flag stops it
  from ever running again.

### Side effects, checked

- **Ladder history resets once.** `SettingsHash()` hashes the full
  `GameArgs` output, and the migration adds the step-30 flags, so the
  history starts clean — intended, since the old history measured fps at
  60. The fps card ("LOCK TO 30 FPS") only fires when `fps_lock == 0`, so
  it stays silent for migrated players.
- **No shader precompile.** `PrecompileKey` does not include the frame
  rate, so the update does not make the user sit through one.
- **SAFE MODE is untouched.** Rung ≥ 2 already forces 30 for that launch;
  the migration changes nothing there.

## 4. Pacing: why 30 fps presents cleanly

The 30 fps mode itself is not new code — the launcher already emits it
for `frame_rate = 3` and for a 30 lock, and the host already handles it.
This patch only changes who gets it by default. What was checked:

- **Step rate** (`src/renderer_host/host_start.cpp`, BuildOptions): with
  `--wwe2k14_step_hz=30` the step cvars are cleared, the game keeps its
  60 updates a second, and the host draws one picture per two vblanks
  (`draw_vblanks = 2`). The cap is the game's own clock, so it is exact
  rather than a present-time guess. At 30 the GPU gets 33 ms a picture
  instead of 16 ms.
- **120 Hz screen** (`src/android_frame_rate.h`): the game declares a
  fixed 60 fps source to SurfaceFlinger (`WantedHz` returns 60 unless
  the step is 120), and the screen runs at a multiple of 60 — 60 or
  120 Hz. 30 fps frames divide both evenly (every other refresh at
  60 Hz, every fourth at 120 Hz), so the user's 120 Hz panel shows them
  with no judder and the screen never switches mid-game. The header's
  own comment says exactly this.
- **60 Hz screen**: 30 fps is every other refresh. Same even division,
  no judder.
- **Dynamic resolution** (`src/dynamic_res.h`): the controller already
  knows the 30 fps target — `Target()` is 33.3 ms "in 30 fps entrances
  and with the 30 fps choice" — and judges steps on GPU time over 1 s
  windows (about 30 frames at 30 fps, still enough samples). Nothing
  fights the lock. One positive interaction: at 30 fps the GPU runs at
  ~11–13 ms against a 33.3 ms budget, so the controller will likely step
  the picture back **up** from the 360-row floor toward the chosen
  height — a better picture at the same smooth rate, not a conflict.
  Heat still only holds the picture from probing back up; late frames
  are what step it down.
- **Pace gate** (`src/android_pace.h`): `gpu_d3d_pace_gate` stays on under
  TRUE NATIVE, and the presenter's N "follows the game's frame rate (60,
  or 30 in entrances / with the 30 fps choice)". No change needed.
- **Entrances** stay at 30 fps, as they do in the 30 mode today
  (`entrance_60fps = false`, `step_hz_entrance = 60`).

## 5. What this does not do

- It does not force 30 fps on anyone. LOW offers 30 and 60; 60 stays
  pickable.
- It does not touch MEDIUM / HIGH, the 120 fps path, SAFE MODE, the
  crowd, dynamic resolution, or the `output` pass.
- It does not remove the `30FPS (EXPERIMENTAL)` label. The label stays
  until a device run with the lock on proves the 30 mode holds steady —
  that is the phone test in §7, and removing the label before it would
  claim evidence that does not exist yet.

## 6. Host verification

Worked in a scratch worktree at `e996b99`; the real tree is clean.

- `tools/tests/presets_test.cpp`: **39 passed, 0 failed** (33 before + 6
  new). The new checks pin: the LOW preset resolves to 30 steps with
  stock entrances and direct loads; MEDIUM and HIGH still resolve to 60
  everywhere; `Low30Applies` is true only for AUTO/LOW tiers with the
  untouched default rate, and false for STANDARD and for every explicit
  rate tried (30FPS, LOW preset's old 60 lock, lock 60, lock 30,
  120FPS, STANDARD).
- `tools/tests/logs_sweep_test.cpp`: **27 passed, 0 failed** (regression
  sanity; untouched code).
- The patch was applied to a fresh clean worktree at `e996b99`:
  `git apply --check` PASS, and the applied tree is byte-identical to
  the verified worktree on all 6 files. The presets test re-run there:
  **39/39**.
- `git diff --check` flags one line: the CSV row's trailing carriage
  return. The CSV is uniformly CRLF (all 739 lines); the flag is the
  file's pre-existing line-ending style, preserved byte-for-byte by the
  edit, not a defect introduced here.
- Brace / paren / bracket balance is 0 on all five code and test files
  (`mobile_main.cpp` parens read −2, the same as HEAD — parens inside
  string literals and comments, pre-existing).

Honest limits, as with the earlier presets round: `mobile_settings.h`
needs `nlohmann/json.hpp`, which is not in this tree, and
`mobile_main.cpp` needs the SDK's ImGui and the CI-only third-party
tree, so neither compiles on this VM — the CI build is the compile
check for them. `ApplyLow30` itself (three lines in `mobile_settings.h`)
was verified by reading, not by running; the decision it makes
(`Low30Applies`) is what the host test pins. The panel's mirrored table
change is a value swap in a `constexpr` initializer, likewise read, not
compiled, here.

## 7. Phone proof (after the v0.6.8 build)

Same match and arena as run 020, ~4 minutes in-ring, with the LOW tier
as the user already has it (no setting to change — the migration applies
itself on the first launcher start; the log line `settings: LOW 30 fps
default applied once: frame_rate 3 fps_lock 30 (moved from 60/unlocked)`
confirms it, and the PLAY line should carry `--wwe2k14_step_hz=30`):

- Expect a **stable ~30 fps** through the whole match: frame avg at or
  under 33.3 ms, p95 at or under ~40 ms, and the late-match degradation
  (24.7 fps worst window in run 020) gone or much smaller.
- Expect the dynamic-resolution step to climb back up from the 360-row
  floor (`draw_rows` in `frames_*.csv`) as the GPU headroom allows.
- Watch the feel and the heat: the phone should run cooler than the
  60 fps attempt, and the game should feel steady rather than swinging.
- If 30 fps still judders, the next suspect is not the frame rate — it
  is the CPU-side growth run 020 showed (game CPU 2.8 → 7.6 ms) or the
  present gap, and that needs a different investigation.

## 8. Next step

v0.6.8 = this patch, then commit, tag `android-v0.6.8`, and run — needing
the user's go-ahead. The ship also needs the CHANGELOG `## [v0.6.8]`
section and the VERSION bump, as with v0.6.7. After the phone test in §7
passes, the follow-up is removing the `30FPS (EXPERIMENTAL)` label.
