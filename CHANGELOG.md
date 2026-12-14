# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [v0.7.2-beta.3] - 2026-12-14

### Added

- Strike leak probes (Session 166): beta.2 proved the strike force — seven windows forced, six became counters with no RT press at all. The one leak is now traced byte by byte: its move sits outside the game's own strike predicate ranges, where all six successes sit inside, and the flipped validity opened a dispatcher that routed into a hold entry instead of the counter evaluator. A further force is not proven safe offline, so this beta watches that hold entry and the dispatcher's distance check, log-only, announced before their filters. One normal match decides why the successes pass that path.
- Editor evidence in the log bundle (Session 166): the report zip used an explicit file list that never included the touch layout, so the new editor and combos left no trace in phone logs. A small `logs/touch_editor.txt` now records the editor opening, combos created, changed and deleted, layouts saved and the editor closing, and both zip paths include it.
- Freeze watchdog, two levels (Session 166): ten quiet seconds in a normal match turned out to be common — nine episodes in beta.2, all recovered. Quiet over ten seconds is now counted with a snapshot and no log; only over twenty seconds dumps the state. Smack, shove and lift sites stay unnamed and are not forced.

This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days.

## [v0.7.2-beta.2] - 2026-12-14

### Added

- Strike force, narrow on purpose (Session 164): beta.1 showed what decides a user strike counter — a fresh RT press. Validity let the user through 6 of 6 with a fresh press and refused 21 of 21 without one, and the b=0, c=0 validity shape is the routing gate into the strike evaluators. This beta flips that one result, 0 to 1, only at the validity caller, only b=0 and c=0, only a human defender against a CPU attacker, only with Auto Reverse on, never for referees and never while CPU Passive is on. A kill switch, `--wwe2k14_strike_validity_force=false`, restores beta.1 exactly, and every force is logged with a match counter. This reopens the validity site Session 144 closed, without contradicting it: that closure was about the decider, which never reads validity; what is tested here is the strike routing gate beta.1 found. Efficacy is the open question — a natural validity pass became a counter only a third of the time, so the force may still eat the hit. The phone test is one normal match without pressing RT for strikes; the log decides.
- Grapple freeze watchdog (Session 164): the wrestler pose freeze has now happened three times — grapple, a skipped CPU counter, then no moves at all while the game, renderer and audio keep running, cured only by restarting the match. A log-only watchdog arms on grapple and pair-skip activity and dumps the last move, pair and skip, the cheats and both wrestlers' state once per episode when moves go silent for over ten seconds while the match clock still runs; pausing does not trigger it. Game behaviour is unchanged.

This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days.

## [v0.7.2-beta.1] - 2026-12-14

### Added

- Strike counter probes, upstream this time (Session 157): beta.8 proved the eligibility predicate always lets the user through, so forcing it would change nothing — the decision fails earlier. Strike has no polling like grapple; its counter sites sit inside event-driven hit evaluators. Three new log-only probes watch the 523 evaluators and the chain around them, announced before their filters, and the match summary carries the deciding count, `validity-zero-predicate-burst`. One normal match with Auto Reverse on separates the shapes: validity refuses while the user is eligible, validity is never called, or another evaluator claims the hit first. Strike is still manual in this beta.
- Breakpoint probes (Session 158): losing by submission twice asked for an anti-breakpoint cheat. The hold class, the tap-out script, the recorder and the finish mapper are mapped, and refusing the recorder for a human loser looks like the right guard — but what the script does after a refused recorder is unproven, so no toggle ships yet. Log-only probes record every finish, the submission meter and the tap-out and escape scripts. One match where the CPU applies a submission decides the meter's owner and rate.
- Touch editor, redesigned (Session 159): the full-width strip is gone. A floating card sits in the middle and steps aside from the control being edited, fading while you drag or pinch; sliders show their percent with step buttons, switches explain themselves, and Cancel, Reset this and Done live in the card footer. The editor language now follows the launcher and panel choice instead of being read once. Add combo is in at last: up to four gold pills that press two game buttons at once, labelled for the PlayStation or Xbox style, with their own size, opacity, hide, sticky and snap. Old layouts load exactly as before, and older builds skip the new combo lines safely.

This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. The stable v0.7.1 release waits while strike reversal is proven first.

## [v0.7.1-beta.9] - 2026-12-13

### Added

- Crowd posing and culling on the GPU (Session 156, adopted from upstream v0.5.3): the crowd is posed once per class and palette in a compute pass and culled with one dispatch a frame, instead of the CPU listing every spectator each frame. The members that survive are exactly the ones the CPU path kept, and live density from beta.8 still applies per member. Two things differ from upstream on purpose: there is a kill switch, `--wwe2k14_crowd_gpu=false`, and a full CPU fallback — switch off, density 0, no compute, a refused pipeline or a failed buffer all return the frame to the old path exactly, where upstream would leave empty stands. The log carries a `[crowd][gpu]` census line, ACTIVE or CPU fallback with the reason, so the phone run can prove which path ran. This is the last beta slot before the stable release, and it is the test: upstream measured this on an Adreno phone, never on Mali, so whether compute behaves on Mali-G68 with the MaliSX2 driver is exactly what this beta decides. If it misbehaves, the release default can be flipped without another round. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days.

## [v0.7.1-beta.8] - 2026-12-13

### Added

- Loading-screen tips in Indonesian (Session 151): the tip display point is found at last. Tips are read through the loading screen resource manager's own text getter, and every caller reaches it through one thunk, which is why five rounds of probes never saw it. The getter now answers from the Indonesian payload that already ships, with a liveness announce before any filter and a kill switch, `--wwe2k14_tip_indonesian=false`. The payload covers 607 of the 747 tip ids; the rest are people's names, places and events that stay original and fall back safely. One quoted label is corrected to match its menu entry. Unproven on a phone yet; one normal match in Indonesian decides.
- Crowd density, live at last (Session 153): the panel slider only ever saved the value to a file, so changing crowd mid-match did nothing until a restart — proven on the phone, where a match kept running at 50% after the slider was set to 0. The slider now lives in the live section and applies as it moves, 0% empties the arena for real, and presets apply their crowd live too; the rest of a preset still needs a restart and says so. Unproven on a phone yet, including the hitch when raising crowd from 0% mid-match.
- Strike counter probes (Session 154): grapple reversal is automatic and CPU counters are blocked, but a user strike counter is still manual, and beta.7 proved it never passes the decider. The strongest force candidate is the eligibility predicate gating the 523 counter sites, but nothing yet proves it is reached, or that it refuses, on the windows where the user fails — so this beta does not force anything. Three log-only probes watch the predicate, its paired value function and the 444/457 switch caller, announced before their filters, and the match summary carries the deciding count. One normal match separates the three shapes: the decision sits upstream, a selective force is safe to build next, or the predicate alone is not enough. Strike is not automatic in this beta, and saying so plainly is part of the change.

This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days.

## [v0.7.1-beta.7] - 2026-12-13

### Added

- Auto Reverse probes, the hold rule at last (Session 150): beta.6's first phone run proved the pair block and record-after-release, but the check-B probe stayed silent — and the silence proved nothing, because its announce sat inside the return-address filter. The wiring was right; the decider's two check-B calls turn out to be alternatives inside a conditional table selection, and the bypass branches skip check A, check B and the table yet still install the 595/772 counter, which is most likely the path beta.6's single decider event took. Check B now announces and reports first-seen per caller before the filter, so one match decides whether the hook lives. A new tail-check probe sits where every decider path passes — table and both bypasses — and records the final move pair, the result and the inputs for each evaluation, announced before its filter and counted in the match summary; that is the hold-versus-counter data two betas failed to collect, and the thing standing between us and a user strike force. Pair 451/772, seen for the first time on beta.6, is classified from the same switch as 444/457 and joins the family-A skip list; 560/772 and 172/772 stay log-only, the first because it leans towards an ordinary attack rather than a counter. Everything here is log-only apart from the 451 skip. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the next normal match collects the hold rule without anyone having to land a manual reversal.

## [v0.7.1-beta.6] - 2026-12-13

### Added

- Record after release (Session 148, adopted from upstream v0.5.4.2): the game no longer waits on the renderer at the end of every frame. The present now only latches the scene, the update thread is released, and the record build plus the post Tick run after that release on the same swap thread, in the same record-before-Tick order as before; a present outside the barrier window, or on another thread, still builds the whole scene at the present exactly as before. Three latch-safe contributors come with it (guest model, stage effects gate, weapon rows) so a frame can never mix two moments. The deferred-tail machinery this rides on was already in our tree and near-identical to upstream, which is why the change stays small. Kill switch `--wwe2k14_record_after_release=false` restores the old behaviour exactly; the log carries a `[rdr][tail]` census line whose deferred-emit violations must stay at zero, and slow-frame lines gain a `record after release` segment, so the phone run can prove the path is live. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; upstream's roughly 11 ms saving on heavy frames was not measured on any phone, so the phone run decides whether the frame tail really shrinks on Mali without pacing or audio regressions.

## [v0.7.1-beta.5] - 2026-12-12

### Added

- Auto Reverse, the pair block for real (Session 147): beta.4's log-only classification came back clean from the phone — all 31 counter pairs classified, every CPU leak flagged would-skip, and all 11 forced user reversals flagged would-keep — so the same classification now skips the pair assignment itself while AUTO REVERSE is on: the counter pair is never installed and both wrestlers stay in their current interaction move. The guard is per family, exactly as measured: reverser-first pairs (595, 596, 207, 208, 444, 457, 523, 524 over 772 — the last three classified from the beta.4 data) skip when the first wrestler is CPU, attacker-first pairs (362 and the case-3 79x moves over 772) skip when the first wrestler is human, and 772/772, 323/772 and still-unclassified pairs such as 172/772 are never skipped. Every skip logs a `pair block skipped:` line; with the toggle off nothing is skipped and the would-skip / would-keep lines keep recording as in beta.4. The dead decider-entry hook from beta.4 is removed — the phone proved it never fires, because the decider is reached by fall-through and its entry has no caller — and the decider-input probe moves to check B, a function the decider actually calls twice, filtered to the decider's two return addresses and still log-only. The grapple force, the CPU handler and counter-site blocks, the gate force, the validity probe, and the tip probe are unchanged. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether CPU counters stop without either wrestler getting stuck, and whether the check-B lines name the hold rule.
- Touch controls, the PES-style button editor (Session 146): the move-the-controls editor now works like the PES one. Tap a control to select it (green ring) and a panel under it carries its size and opacity sliders plus show/hide, sticky and snap switches; opacity is per control, a hidden control is not drawn and does not catch touches in the game (it shows dimmed in the editor so it can be turned back on), sticky holds a button or trigger until tapped again, pinch resizes, the face buttons move and resize on their own instead of as one cluster, and reset-one / reset-all sit next to cancel and done. The saved layout file only gains optional lines, so a layout saved by an older build loads exactly as before. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the editor feels right under real fingers.

## [v0.7.1-beta.4] - 2026-12-12

### Added

- Auto Reverse, S137 verification and three probes (Session 144): a full offline read of the validity caller, function B, and the decider proves the validity flip cannot drive the counter pair — the decider never reads the test result or its stored form, and the pair is assigned before the validity phase runs, with no path back from the validity phase to the decider — so the S137 verdict (no flip) stands, but its mechanism was wrong: the §3 listing it quoted was shifted, and the `mr r30, r3` it relied on does not exist in the disc image. This beta therefore does not force anything new; it only watches, with three log-only probes. The decider-input probe (a new hook on the decider entry) logs the table-selection inputs every time the decider runs — the two wrestlers' current moves, the stack argument, the entry registers, and the stored validity result — so one phone match shows which input combination holds instead of countering. The pair-block probe classifies every counter pair by family (S143) and logs `pair block would skip`, `would keep`, or `unclassified`; the original pair assignment still runs, so the game plays exactly as before, and the classification only becomes a real skip in a later beta if the phone verdict allows it. The new-site probe logs every test call from the site at LR 0x8254EB44 and every gate call from its gate at LR 0x8254EB58, so one phone match shows whether that site ever fires at all. The grapple force, the CPU handler and counter-site blocks, the gate force, the validity probe, and the tip probe are unchanged. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the decider-input lines name the hold rule, whether every CPU leak is flagged would-skip with zero user pairs flagged, and whether the new site fires.

## [v0.7.1-beta.3] - 2026-12-11

### Added

- Panel UI tidied (Session 138/140/141): the settings that apply live — dynamic resolution, the performance overlay, menu touch, "Lacak teks game", and permanent blood — no longer sit under "APPLIES AFTER RESTART" and no longer ask for a restart; the tabs are reordered to GRAPHICS, CONTROLS, CHEATS, MODS, DRIVER, LANGUAGE, STORAGE, and the footer now puts CLOSE first and RESTART last. Two graphics presets join LOW/MEDIUM/HIGH, copied from the PES row's extremes: RATA TANAH, the lightest settings of all (360p, no crowd, no effects, locked to 30 FPS), and RATA KANAN, the heaviest (1080p, 16x filtering, all effects on, locked to 60 FPS, SGSR off following the maxed preset in PES). The touch controls gain a BUTTON STYLE switch — Xbox letters or PlayStation shapes — which only changes how the buttons are drawn; the layout and the game bindings are untouched, and it applies live without a restart. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the live settings really apply without a restart, whether permanent blood visibly follows the toggle mid-match, and whether RATA KANAN with SGSR off looks worse than HIGH.

## [v0.7.1-beta.2] - 2026-12-11

### Added

- Auto Reverse, CPU block (Session 137): session 054 proved the direction fix (10/10 forced reversals are the user's) but also proved CPU reversals still slip through — two through the validity site, and a third the pair log never saw, through the single-char counter site (lr 0x825D5F30), which installs 595 on a CPU reverser plus 772 on the other wrestler. The block is the mirror of the handler force: a 1 from the interaction test with a CPU reverser is flipped to 0, with the toggle on, at the two sites whose caller gates on the test result and whose test r3 is the reverser — the handler and the counter site — so the CPU takes the site's zero path and installs no counter. The validity site is deliberately not blocked: its caller does not gate the decider on the test result, so a flip there changes nothing, and the two validity lolos (one grapple, one strike) stay open until their deciding site is named. The nearest-opponent helper (lr 0x825541A8) is mapped and left alone: its 362/772 pair has never fired on the phone and its reverser is r31, not the test's a. Gate force, validity probe, and tip probe unchanged. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether any CPU reversal still slips through.

## [v0.7.1-beta.1] - 2026-12-11

### Added

- Auto Reverse, arah force dibalik (Session 134): disassembly + video run 045 + hitung ulang sesi 051 membuktikan reverser adalah `a` (test r3), bukan `d` — sejak beta.4 syarat `com_d == 0` memeriksa attacker, sehingga force menyala tepat saat CPU yang membalik dan tidak pernah saat user yang membalik (ketujuh baris `auto reverse forced` yang pernah ada adalah reversal CPU). Syaratnya kini `com_a == 0`, label log dibalik menjadi `a={} (human) reverses d={}`, dan selftest mengunci pemetaan yang benar. Gate force, probe validitas, dan probe tip tidak berubah. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the forced lines now read `a=Cena (human) reverses d=Taker`.

## [v0.7.0-beta.9] - 2026-12-10

### Added

- The loading-tip probe, fifth round: run 040 showed all four running versus-page slots first run before LoadHD.pac opens (slot4 frame 3951, slot5 4021, slot6 4039, slot7 4044; open at 4143) and slot8 never runs, so no slot is pinned as the tip setter — and a full read of all five slot bodies plus a depth-2 census of their 57 callees finds no leaf-10 read and no tip-text write anywhere in the versus call tree (the only text path sets the wrestler names and "VS." through GetString). There is therefore NO Indonesian tip in this beta: the five versus slots only get every-hit logging, each with its state word (slot4's switch 0-11, slot7/slot8's load-wait state, slot6's flag) and capped at 500 hits per slot, so one phone match shows which slot runs at or after the LoadHD open and in which state. No new hook, no new setting, no gameplay change; the "Lacak teks game" toggle still gates the probe. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides which slot runs after the load.

## [v0.7.0-beta.8] - 2026-12-10

### Added

- The validity-site liveness probe: a NONZERO from the validity site (the test call inside the validity-caller, lr 0x8267D350) precedes every user reversal the phone logged (6/6: five 595/772 grapple, one 457/772 strike with move 822), so this beta set out to flip it into a force — but the disassembly proves the flip does not drive the counter pair. The decider's counter/lock choice reads the defender's move, [a+0x164] and [a+0x3A4], none of which the validity evaluation writes, and the validity result's only downstream effects are a write-only counter and an effect call, so the 6/6 is a common cause (the game's reversal-window state drives both the test and the decider), not the test driving the decider. There is therefore NO force in this beta: the validity site only gets a liveness probe — every call counted (total, nonzero, per b/c window), first-seen once per (b, c, result), the first three result-0 examples per match with their RT-edge distance, NONZERO every hit as before — so the next round can tell a live site returning 0 (the game refusing a reversal the user asked for) from a site that never runs. No new hook, no new setting, no gameplay change; the handler and gate forces are untouched. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the validity site is live and what its 0-vs-1 split per window is.

## [v0.7.0-beta.7] - 2026-12-10

### Added

- The strike-reversal probe, second round: run 042 proved the beta.6 probe blind in two ways — a strike reversal that starts a move over 1000 twice is hidden after its first start (first-seen only), and a whole third move starter (sub_82537280, 56 call sites) was never hooked at all, including the two test-gated slot-63 branches that run through it. This beta closes both gaps: any move that starts within 120 frames after an RT press is now logged on every start, whatever its id, and the third starter is hooked the same way as the other two, so one phone match names the move, the caller and the starter behind a strike reversal. No gameplay change, no new setting; the Auto Reverse forces are untouched. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the strike reversal's site can be named.

## [v0.7.0-beta.6] - 2026-12-09

### Added

- The strike-reversal probe: Auto Reverse still only covers grapple reversals, because the user's RT reversals leave no trace in any hook — a strike reversal is a different mechanic and its deciding site is still unnamed. This beta only makes it visible: the cheats tick logs each RT press edge with the match clock, and a base move (under 1000) is logged on every start instead of first-seen only, so one phone match names the move that starts right after an RT edge and the caller that started it. No new hook, no new setting, nothing in gameplay changes. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the strike reversal's site can be named.

## [v0.7.0-beta.5] - 2026-12-09

### Added

- AUTO REVERSE, second force site (the dispatcher gate). The beta.4 phone run proved the handler force never fires when the user stands still: the CPU's grapples on a passive user run through the move dispatchers, which assign pairs directly and never create the handler's interaction object with a human defender. The only reversal branch in that path is the dispatcher's: it asks the grapple reversal gate before assigning 362/772, and assigns the pair only on nonzero. The gate hook flips a 0 to a 1 the same way the handler hook does — original first, dispatcher site only, toggle on, partner human — and logs every gate call it forces or answers nonzero, plus once per caller otherwise, so one phone match shows whether the gate fires during CPU grapples at all. The handler force is unchanged (it still covers active play). This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the gate fires and whether the forced 362/772 lands cleanly.

## [v0.7.0-beta.4] - 2026-12-09

### Added

- AUTO REVERSE, the fifth CHEATS toggle (off by default, live, in-match only). The reversal probe's answer to its own pre-build question is that there is no trigger press to wait for — a human reversal never carries one — so the cheat does not wait for a press: when the game opens a reversal window, the interaction test's 0 is flipped to 1 for a human reverser, and the game runs its own reversal from there. It never fires for a CPU wrestler, never outside a window the game opened, and never while the toggle is off. Each forced reversal is logged once as `[wwe2k14][director] auto reverse forced`, marked `forced=1` on the probe's handler line, and counted as `forced N` in the per-match summary; the probe itself is unchanged while the toggle is off. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. Unproven on a phone yet; the phone run decides whether the reversal lands cleanly and how often case 3 (the 79x pair) shows up under force.

## [v0.7.0-beta.3] - 2026-12-08

### Added

- The pre-build Auto Reverse probe: the reversal probe now logs every interaction-test call from the handler, including return 0, with the right trigger as the game sees it, whether each wrestler is human or CPU, the candidate fields that could carry the trigger, and the match clock; each nonzero test is correlated with the pair assignment that follows it (362/772, a 79x pair for case 3, or other); each wrestler's move table is logged once per match; and a per-match summary is logged at the next match. This answers, before any forcing hook is built, whether the trigger is a press or a hold, how often case 3 runs, whether the human identity is as assumed, and whether the move table is shared across wrestlers. Nothing in gameplay changes: the probe is read-only and has no setting. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days.

## [v0.7.0-beta.2] - 2026-12-08

### Added

- Upstream performance round, cherry-picked from v0.5.4 / v0.5.4.1 (not a merge). The performance hint is now told each frame's real work instead of its full 16.7 ms length, so the governor can lower the clocks on light frames; when the phone refuses every hint session, the busy threads fall back to the faster cores instead of staying on the slowest cluster; the audio threads run at Android's audio priority, with a health line every 10 s (frames asked vs given, silence inserted, picture drift); and the owner-timing thread sleeps to the next vblank instead of waking every 200 µs. The audio mix-ahead stays at 16 frames (~85 ms), above upstream's 12 — that part was not copied. Each item has an off switch (--wwe2k14_android_perf_hint_work=false, --wwe2k14_audio_health=false, --wwe2k14_android_perf_hint=false, --wwe2k14_owner_timing=false). This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. None of this is measured on a phone yet; the phone run decides.

## [v0.7.0-beta.1] - 2026-12-07

### Added

- Thermal-aware dynamic resolution. The battery temperature now feeds the dynamic-resolution controller: when the battery reaches 42 °C the render height steps down one level, and it steps back up once the battery cools below 40 °C. The limit is a setting (GRAPHICS → UPSCALING → battery temperature limit, 35–50 °C, default 42 °C), and the game logs each crossing. The old thermal-headroom step is unchanged. This is a beta build, not a release: the APK is an Actions artifact only and expires after seven days. The 42 °C default is a first estimate from a single observed value (40.4 °C); the phone run decides whether it holds.

## [v0.6.9] - 2026-12-06

### Added

- Two read-only diagnostic probes, for the hunts the v0.6.8 phone run left open. The loading-screen probe now watches the versus page — its setup plus slots 5-8 — and logs each method's first run with its caller and frame, so the next phone run names the method that draws the tip. The reversal probe now logs every nonzero interaction-test return and every paired-move assignment, so one match pins both the triggering site and the pair (the leading candidate is 362/772). Neither probe changes gameplay or adds a setting. The loading tip is still English in this release, and Auto Reverse is not here yet — both fixes follow once the traces name their targets. To run the traces, turn on "Lacak teks game" (LOG DAN UPDATE → DIAGNOSTIK), play one match, and send the log; for the reversal trace, reverse at least three times and note the times.

### Changed

- The LOW frame-rate choice no longer says EXPERIMENTAL. The v0.6.8 phone run held 30 fps steady through a six-minute match (30.0 fps on average, 28.1 fps in the match window), so the label has served its purpose. The 30 fps choice itself is unchanged, and 60 stays pickable.
- The signing fingerprint file now records the release key instead of the old debug key, so the APK check compares against the key that actually signs the releases.

## [v0.6.8] - 2026-12-06

### Added

- The LOW tier now starts at 30 fps. One phone run held 60 fps for about 85 seconds, then fell to 25-58 fps with dynamic resolution already at its floor; a second run held 47.9-59.1 fps, so the drop is not deterministic. 30 fps is the steadier default for weaker phones, and a stabilizer rather than the only way out. This is a default, not a lock: 60 stays pickable, and a frame rate the player already picked is never overwritten. The move runs once, on the first start after the update, for LOW files whose rate is still the untouched default.
- The reversal probe now records more than the executor's two sites: every test site that ever calls the interaction test, and every move that ever starts, is logged once. The executor path the old probe watched never ran in two phone matches even though a reversal happened, so this wider trace is what names the real reversal path. It is a diagnostic probe, not an Auto Reverse fix.
- A trace probe for the loading-screen tip: three read-only hooks on the loading screen's own class, logging when it runs. The tip is still English in this release — the probe only traces where the tip is drawn, and the fix follows once the trace names the site. Turn on "Lacak teks game" (LOG DAN UPDATE → DIAGNOSTIK), play one match, and send the log.

## [v0.6.7] - 2026-12-06

### Fixed

- Matches no longer force-close on entrance. v0.6.6 aborted every time a match started: one of the registered functions sat in the middle of a switch function and split it, so its branches came out as aborts. That registration and the probe hook on it are gone.
- The cheats and the reversal probe now point at the real functions. The v0.6.6 addresses were read in the wrong coordinate system, so the cheats hooked mid-function fragments and did nothing. The eight addresses are corrected — the four director functions return to their original addresses — and the probe's executor sites move with them.
- The update notes box and the launcher log viewer scroll by finger now. The page used to claim every drag that started inside them, so only their thin scrollbars moved. Each box scrolls on its own, and the page still scrolls everywhere else.

## [v0.6.6] - 2026-12-06

### Added

- Cheats tab in the in-game panel: Infinite Finisher, Infinite Signature, CPU Passive, and OMG Ring Break. The toggles apply at once, no restart, and the two infinite ones cover every human player in the match, 1P and 2P alike. Team matches refuse them, and a cheated win still counts in Universe and career saves.
- A "Lacak teks game" switch in LOG DAN UPDATE (DIAGNOSTIK) that logs which getter reads each loading-screen text, so the tip reader can be named from the phone log.
- The performance overlay's meters now fall back when Android keeps /proc/stat and the thermal zones from the app: CPU from the clocks, RAM from the ActivityManager, power from the BatteryManager, temperature from every readable thermal zone. A meter with no source still shows "--", never a made-up number.
- Dynamic resolution, menu touch, and check-for-updates now apply at once from the panel instead of needing a restart.

### Fixed

- The loading-screen tips are Indonesian now. The first attempt hooked the wrong two getters; this release hooks the remaining two, so the tip table reads through the Indonesian table. 21 tip translations were corrected along the way.
- The app-data folder moves into the ISO folder (Download/WWE 2K14/) for players whose root still points at the old apkvision subfolder. The move happens once, on the next start, and the old folder is removed when empty. The "USE GAME FOLDER" button now targets the game folder instead of 0/WWE2K14.

## [v0.6.5] - 2026-12-05

### Fixed

- The update note in the launcher no longer shows raw HTML and Markdown tags. The release notes GitHub serves are HTML plus Markdown, and the launcher now flattens them to plain text first, so the LOG DAN UPDATE page reads the note instead of its markup.
- Storage is back where it started: all app data lives in the game folder again, and the logs sit in a `logs` subfolder inside it. The v0.6.4 move to `0/WWE2K14` never landed the logs where they belonged, so this release reverts the root and keeps the logs next to the game files, in their own folder.
- The loading-screen tips are now Indonesian. They come from their own tip table, not the main string table, so they stayed English while the menus were already translated. 125 tip strings are translated, and the game now reads them through the Indonesian table too.
- PanVK is gone from the driver feed. On Mali it rendered broken frames — the game itself drew fine, but the picture fell apart on the way to the screen — and no automatic check can catch that, so it is no longer offered. MaliSX2 and the phone's own driver are unaffected.

## [v0.6.4] - 2026-12-05

### Added

- The DLC installer now checks the storage permission before opening the picker. Without All files access it says so plainly and opens the permission screen, instead of reporting "Moved 0 of 4 file(s)" with no reason.

### Fixed

- Indonesian now loads from the disc image. The game never received the translation-file flag because it had no registered setting; one line registers it, so the 11,303 Indonesian strings load straight from the app.
- The app-data folder moves to 0/WWE2K14 for players whose data still lives in the game folder. The move happens once, on the next start, and the disc image and game files stay where they are.

## [v0.6.3] - 2026-12-05

### Added

- Dynamic resolution is back. The launcher's DYNAMIC RESOLUTION setting is wired to the game again, so the picture steps down a notch on its own while the phone cannot keep up, and steps back up when it can. The trigger counts GPU overload as well as late frames, and sustained heat steps the picture down one step a minute.
- A DYNAMIC RESOLUTION row in the launcher (GRAPHICS → UPSCALING) and in the in-game panel (GRAPHICS), on by default, applying after restart. Picking a preset never forces it back on.

### Changed

- Every release now publishes as a full release (Latest), not a pre-release. The release notes come from this changelog, so the what's-new is written for players, not copied from commit subjects.

## [v0.6.2] - 2026-12-05

### Added

- Indonesian in the game, without extracting. The game now loads the Indonesian translation straight from the app, so it works from the disc image (ISO) too — no repack, no game-folder copy.
- The launcher is in Indonesian too. All 973 launcher strings follow the LANGUAGE setting, and switch back to English when you pick another language.
- Better diagnostics. The game log now records the picked language, so the next report shows whether Indonesian was really on.

### Fixed

- The panel's DRIVER tab is honest now. Turnip and PanVK no longer appear when the app doesn't actually bundle them, and "Your phone's own driver" is translated.
- The FPS bar drags with the panel closed. In a match and in the menus — and dragging it no longer moves the camera.

## [v0.6.1] - 2026-12-05

### Added

- Launcher rebuilt: a bottom tab bar (HOME / GRAPHICS / CONTROLS / LIBRARY / HELP), a home dashboard with GAME FILES, MODS and UPDATES status cards, a LIBRARY hub, an in-app launcher log viewer, and the driver picker with your GPU shown next to the choices. The hero now reads "MOD BY UNKNUW".
- In-game panel rebuilt in the game's own style — black, red and gold, ALL CAPS, sharp corners, no arrows, tap rows directly — with six tabs, drag scrolling by text or scrollbar, and all 83 panel strings in Indonesian.
- Menus now fill the screen with a stretch; the match stays undistorted Hor+.
- Small inline frame-time graph at the right end of the FPS bar, GameHub-style.
- GPU breakdown logging: a "by role" line every 600 frames and a filled gpu_work_ms column, so a report shows what the GPU time actually is.
- Shader seed plumbing: the launcher now copies a shipped shader_list.txt into the game folder before a play. No seed file exists yet, so it does nothing until one is harvested on PC — then first-effect compile stalls get prewarmed.

### Changed

- The LOW preset now locks to 60 FPS instead of 30: with dynamic resolution the game holds a smooth 60 by dropping resolution when heavy, instead of chopping at 30.

### Fixed

- The Indonesian repack hid its own entries behind the TIME row, so readers stopping at TIME saw zero Indonesian strings. Entries are written before TIME now, and the repack is verified.
- The FPS bar can be dragged again: the touch filter no longer swallows a drag that starts on the bar.
- Audio stutter: the audio queue cushion doubled (8 to 16 frames, about 85 ms), and a stall log now records every gap over 16 ms, warns at once over the cushion, and prints a 60-second summary.
- Match-start preload: the evtobj prewarm may now run while the loading card is up, instead of waiting until after the first event props.
- The ADPF failure log no longer prints a meaningless errno 0; it shows the target and the threads tried.

## [v0.6.0] - 2026-12-05

### Added

- Indonesian in the game: 11,303 menu and message strings plus 1,981 cutscene captions, installed into the game folder by the launcher.
- All app data now lives in 0/WWE2K14 (logs in 0/WWE2K14/logs), with a one-time migration for existing installs.
- Mods are moved, not copied: installing a mod moves the file you picked into the mods folder, so it never takes double space.
- Performance presets LOW / MEDIUM / HIGH plus an FPS lock (OFF / 30 / 60 / 120).
- GPU driver packs in the launcher: Turnip, MaliSX2, PanVK and more, per GPU family, with a recommended pick for your phone.
- Launcher and in-game menu rebuilt to match the game, with a graphics slider (50–400%) and a restart button that plays again by itself.
- FPS HUD: a Winlator-style bar with nine meters, each on or off, draggable and pinnable.
- Widescreen fill without stretching the picture, and the picture no longer snaps when a match starts.

### Changed

- The project is now licensed under GPL-3.0-or-later.

## [v0.5.2.1] - 2026-12-04

### Added

- Four-part versions: v0.5.2.1 ships as versionCode 5021, so it installs as an update over v0.5.2 and v0.5.1.

### Fixed

- Merged upstream v0.5.2 and v0.5.2.1: black screen from boot on Mali phones (including older graphics drivers); stage screens black on frame-skipping phones; own music in the Jukebox (CUSTOM MUSIC tab); 256×256 logos no longer limited to two; rename extra attires; LT/RT on the letter strip; stuck loading after a match when the winner uses your own music; Macho Man fringe; Create an Arena Edit Parts logo drop; mini-tron copy on the stage floor; cutscene stutter at camera cuts; invisible wrestler after Superstar Threads / Create a Superstar; fewer entrance hitches; phone keyboard coming up by itself; faster tron preview building; report zips naming undrawn cloth; invisible alternate attires fixed.

## [v0.5.1] - 2026-12-04

### Added

- First release. Our own Android port: package com.unknuw.wwe2k14.unofficial, self-update pointed at this repo, and the GitHub Actions build that produces the APK from a tag.
- Tron video plays at the right frame rate and rotation.
- Custom music: new songs play in replays and re-shoots, songs loop, and the preview plays dry.
- Official signing: v1, v2 and v3, with the release keystore, so the APK is signed like a proper release build.
