# Update notes box cannot be scrolled by finger

## The bug

Reported by the user 2026-12-06 11:26 WIB (screenshot `workspace/user/files/387325_0_zb1o.jpg`):
in LOGS AND UPDATES, the "New release: WWE 2K14 Android v0.6.6" notes box shows only its
first text. The "What's New" section below the intro is unreachable — the box does not
scroll when dragged by finger.

Two pieces of good news from the same screenshot: the update check found v0.6.6 (no 403
this time), and the note renders as clean plain text (the v0.6.5 plain-text fix works —
no raw HTML/Markdown tags). This is not a v0.6.6 regression: the box never scrolled by
finger. The fix is for v0.6.7.

## The mechanism (confirmed from the code)

The box is a scrollable ImGui child with a real scroll region:

- `src/launcher_mobile/mobile_main.cpp:3377` — `ImGui::BeginChild("update_notes", ImVec2(0, D(260)), ImGuiChildFlags_Borders)` + `launcher::RenderMarkdown(...)` (lines 3377–3385). `RenderMarkdown` (`src/launcher/markdown_imgui.h:252`) draws with `ImDrawList::AddText` and ends with `ImGui::Dummy(ImVec2(wrap_w, y))`, so the child gets a scroll region.
- The screenshot proves the scroll region exists: a thin purple scrollbar thumb is visible at the top-right of the box, short (long content) and at position 0. The box HAS a scrollbar — the finger drag just never moves it.

The root cause: ImGui has no touch scrolling (comment at `mobile_main.cpp:1034`). The launcher
scrolls by finger only through `kinetic::FingerScroll` (`src/kinetic_scroll_imgui.h`), which
is called for the PAGE only, via `TouchScroll()` (`mobile_main.cpp:1036-1044`, called at
line 870, immediately after `BeginChild("##page")` at line 867 and BEFORE the page content
is drawn). The page itself has `ImGuiWindowFlags_NoScrollbar`.

`FingerScroll` claims a drag when the mouse is over the window, using
`ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ...)` (`kinetic_scroll_imgui.h:44`).
From the page, that test is true for a drag starting inside ANY child — including the notes
box. So a drag that starts inside the notes box is claimed by the page (owner = page) and
scrolls the whole page instead. The notes box never gets a `FingerScroll` call, so the only
way to move it is dragging its thin scrollbar thumb.

The same defect affects the launcher-log viewer (`"##logview"`, `mobile_main.cpp:3297`, same
`D(260)` + `Borders` pattern, `ImGui::TextWrapped` inside, no `FingerScroll`).

Why the page's `TouchScroll` cannot simply move after the content: it runs before the
widgets on purpose. The widgets read `drag_cancelled_` when they run (`Button`, `Toggle`,
`SliderInt` all gate on `!drag_cancelled_`, e.g. `mobile_main.cpp:1145, 1242, 1265`), and the
slider only commits its value when `drag_cancelled_` is false (`mobile_main.cpp:1240-1244`:
a touch that stops a fling must not move the slider). Moving `TouchScroll` after the content
would let a tap that stops the page's fling move the slider under the finger. So the page's
call stays where it is, and the claim is fixed instead.

## The fix

Patch: `work/update-notes-scroll.patch` (305 lines, 3 files, **not applied**). It fixes both
children and the claim order, without moving the page's `TouchScroll`.

### 1. `src/kinetic_scroll_imgui.h` — a hover flag for parents holding scrollable children

`FingerScroll` gains an optional parameter, defaulting to today's behaviour (the Arena Viewer
and Superstar Importer callers are untouched):

```cpp
inline bool FingerScroll(WindowScroll& w, float dp, bool touch_only, bool may_start = true,
                         bool hover_child_windows = true) {
  ...
  const ImGuiHoveredFlags hover = (hover_child_windows ? ImGuiHoveredFlags_ChildWindows : ImGuiHoveredFlags_None) |
                                  ImGuiHoveredFlags_AllowWhenBlockedByActiveItem;
```

The header comment records the nested rule: a window holding a scrollable child passes
`hover_child_windows=false` and does not start while the child is being dragged (`may_start`);
the child, in turn, does not start while its parent (or a sibling) is dragging. A drag then
belongs to the window it started in, even when the finger wanders out of it.

### 2. `src/launcher_mobile/mobile_main.cpp` — the page, the two children, and the fling bookkeeping

- `TouchScroll()` (line 1037): the page now passes `hover_child_windows=false` and
  `may_start = !slider_active_ && !notes_scroll_.dragging && !log_scroll_.dragging`. It still
  runs before the content, so the slider guard and the no-pressed-look rule are unchanged.
- Two new members next to `scroll_` (line 4709): `kinetic::WindowScroll notes_scroll_, log_scroll_;`.
- `update_notes` (line 3386) and `##logview` (line 3303): each calls `FingerScroll` right after
  its `BeginChild`, OR'd into `drag_cancelled_` so a press that began in the box never taps a
  widget below it:
  ```cpp
  drag_cancelled_ |= kinetic::FingerScroll(notes_scroll_, D(1), false, !scroll_.dragging && !log_scroll_.dragging);
  drag_cancelled_ |= kinetic::FingerScroll(log_scroll_, D(1), false, !scroll_.dragging && !notes_scroll_.dragging);
  ```
  (No slider guard is needed for the children: a slider cannot be held while the finger is in
  the box — one finger, one position — and neither box contains a slider.)
- `Busy()` (line 383): `if (notes_scroll_.Moving() || log_scroll_.Moving()) return true;` — a
  flung notes box / log viewer keeps the app drawing, the same as the page's fling.
- `scroll_reset_` (line 870): the children's scrolls are stopped with the page's on a page
  change, so a fling does not carry onto the next page.

What the fix does NOT change: the page scroll, the tab bar, the slider guard, the fling
behaviour, the drag-cancels-press rule, the scrollbar itself (still there, still draggable),
and the `D(260)` box size. The only other `BeginChild` regions in the launcher are the two
boxes fixed here, so no other page loses a drag.

## Host verification

All run in scratch worktrees at `4725c93`; the real tree is clean.

- `tools/tests/kinetic_scroll_imgui_test.cpp` — **43 passed, 0 failed**, including 9 new
  nested cases in a `NestedRig` that mirrors the launcher's call pattern exactly (page first
  with `hover_child_windows=false`, two children inside, each with its own `WindowScroll`):
  a drag inside a child scrolls that child only; a drag in the page scrolls the page only;
  a drag that starts in a child and wanders out keeps scrolling the child; a drag that starts
  in the page and wanders over a child keeps scrolling the page; a drag that starts in a
  child, scrolls it, then drags back down over the other child scrolls back without the other
  child or the page ever claiming it; a flick in a child flings the child only; a touch that
  catches a child's fling is not a tap and stops it; a tap after the fling stops is a tap;
  a touch inside a child stops the page's fling.
- `tools/tests/kinetic_scroll_test.cpp` (the fling maths) — **21 passed, 0 failed**.
- `tools/tests/presets_test.cpp` — **33 passed, 0 failed**.
- `tools/tests/logs_sweep_test.cpp` — **27 passed, 0 failed** ("all passed").
- The patch was applied to a fresh clean worktree and the ImGui test re-run there:
  **43 passed, 0 failed** — the patch as delivered is complete and self-contained.
- `git apply --check` of the patch against clean `4725c93`: **PASS**.

Two test-only notes: the ImGui test now guards the `RendererHasTextures` backend flag and
builds the font atlas explicitly on ImGui < 1.92 (the SDK's 1.92 grows the atlas on demand;
the host copy used here is 1.91.0 from the CoD project's `_deps`). Both guards are no-ops
on the SDK's 1.92.

One honest limit: `mobile_main.cpp` itself could not be compiled on this VM — it needs the
Vulkan SDK headers (`vulkan/vulkan_core.h` is not in the NDK sysroot), the SDK's ImGui 1.92,
and the CI-only third-party tree. The header it depends on (`kinetic_scroll_imgui.h`) was
compiled and exercised by the test above, and the `mobile_main.cpp` edits are confined to
six small, reviewed spots (see the diff). The CI build is the proof for the launcher TU,
as before.

## Phone proof (for the user, after the v0.6.7 build)

1. Open LOGS AND UPDATES. The "New release" notes box: drag on the notes text — the box
   scrolls, and the "What's New" section (cheats tab, "Lacak teks game", meter fallbacks,
   live toggles, Indonesian tips, storage move) becomes reachable. Drag elsewhere on the
   page — the page scrolls, the box stays put.
2. Flick the notes box — it flings on after the finger lifts, like the page.
3. Turn on VIEW THE LAUNCHER LOG, drag inside the log box — it scrolls the same way.
4. A tap inside either box still works as a tap (the boxes hold no buttons; the point is
   that nothing below them fires by accident when a drag ends over it).
5. The page's own scrolling, the sliders (crowd density, resolution), and the tab bar behave
   exactly as before.

## What was NOT done

No build, no commit, no tag, no push, no re-trigger. No monitor or goal touched. No 2K17
work touched. The v0.6.6 force-close at every entrance (`[FATAL] Unresolved branch from
0x825DB0C8 to 0x825DB0D0`, reported by the user 11:32) is a separate issue handled by another
coordinator — it is unrelated to this fix (different files, different cause) and this patch
does not touch it.
