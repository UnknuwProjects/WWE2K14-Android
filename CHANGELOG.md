# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

This changelog is written for players: what changed in the game, the launcher
and the settings. Beta builds are folded into the release that follows them,
so every entry below is a version you can actually download and play.

## [v0.7.5-beta.1] - 2026-12-24

- Diagnostic beta that builds the next frame on a second CPU core
  while the current frame renders, for smoother matches on phones
  with four or more cores.

## [v0.7.4] - 2026-12-24

- Phones with weak Mali GPUs (G31/G51/G52 and Mali-T) no longer run
  the crowd on the GPU, which crashed the graphics driver on the
  first crowd frame. The crowd falls back to the CPU there and
  starts at a safer density, so those phones can get into a match.

## [v0.7.3] - 2026-12-15

- One folder for everything: duplicate and legacy folders fold into
  the game folder on first start. Files move, nothing is deleted,
  collisions keep both copies.
- Your GPU driver choice survives folder cleanup and version changes;
  if a driver file ever goes missing the launcher says so instead of
  silently falling back to the stock driver.
- Logs stay small: the current session plus the previous one, crash
  sessions kept apart, older sessions removed automatically.

## [v0.7.2] - 2026-12-14

This release collects everything from the v0.7.0 and v0.7.1 betas, so it is a
big jump from v0.6.9.

### Added

- **Auto Reverse** (CHEATS tab, off by default): grapple and strike reversals
  now happen on their own when the game opens a reversal window — no RT timing
  needed. While it is on, CPU counters are blocked too, so the CPU does not
  reverse you back.
- **Indonesian loading tips**: the tips on the loading screen are in Indonesian
  now, like the rest of the game. Names, places and event names stay original.
- **New touch button editor**: a floating card edits one control at a time —
  size and opacity per button, hide a button, sticky buttons that stay pressed
  until tapped again, snap, pinch to resize, and the face buttons move and
  resize on their own instead of as one cluster. Reset one control or reset
  them all. Old layouts load exactly as before.
- **Combo buttons**: up to four extra buttons that press two game buttons at
  once, with their own size, opacity, hide, sticky and snap.
- **Tidier settings panel**: tabs are now GRAPHICS, CONTROLS, CHEATS, MODS,
  DRIVER, LANGUAGE and STORAGE, with CLOSE first and RESTART last. Settings
  that can apply live — dynamic resolution, the performance overlay, menu
  touch, permanent blood and crowd density — now apply straight away instead
  of asking for a restart.
- **Two more presets**: RATA TANAH is the lightest of all (360p, no crowd, no
  effects, locked to 30 FPS) for weak phones, and RATA KANAN is the heaviest
  (1080p, 16x filtering, all effects on, locked to 60 FPS).
- **Button style**: touch buttons can show Xbox letters or PlayStation shapes.
  Only the drawing changes — layout and bindings stay the same, and it applies
  live.
- **Live crowd density**: the crowd slider applies while you drag it, even in
  the middle of a match. 0% really empties the arena, and presets apply their
  crowd setting live too.
- **Battery temperature limit** for dynamic resolution (GRAPHICS → UPSCALING,
  35–50 °C, default 42 °C): when the battery gets hot the picture steps down
  one level to cool things off, and steps back up once it cools down.

### Changed

- The crowd is posed and culled with the GPU's help now, which takes work off
  the CPU in full arenas. If a phone or driver cannot do it, the game falls
  back to the old CPU crowd on its own — the stands never end up empty by
  accident.
- Smoother frames in heavy scenes: the game no longer waits on the renderer at
  the end of every frame before carrying on (record-after-release).
- Steadier performance and audio: phones that refuse the performance hints
  fall back to their faster cores instead of staying on the slowest ones, the
  audio threads run at Android's audio priority, and frame timing sleeps
  properly instead of waking up constantly.
- Logs are rotated and kept small, so they no longer grow without limit in
  your game folder.

### Known issues

- Auto Reverse covers grapples and strikes. Smack, shove and lift reversals
  are not automatic yet, and running or downed attacks have no reversal
  window in the game at all, so there is nothing to automate there. A strike
  reversal can still slip through once in a while.
- The wrestlers can occasionally freeze in a grapple pose while the match
  itself keeps running. Restarting the match clears it.

## [v0.6.9] - 2026-12-06

### Changed

- The LOW 30 FPS choice no longer says EXPERIMENTAL. It held a steady 30 FPS
  through a full match on a real phone, so the label has served its purpose.
  The choice itself is unchanged, and 60 FPS stays pickable.

## [v0.6.8] - 2026-12-06

### Changed

- The LOW preset now starts at 30 FPS instead of 60. On weaker phones 60 FPS
  could hold for a minute and then fall apart once the phone heated up; 30 is
  the steadier default. This is only a default, not a lock: 60 stays pickable,
  and a frame rate you already picked is never overwritten.

## [v0.6.7] - 2026-12-06

### Fixed

- Matches no longer force-close on entrance. v0.6.6 crashed every time a match
  started; that is fixed.
- The cheats actually work now. In v0.6.6 they were wired to the wrong place
  and did nothing.
- The update notes and the launcher log viewer scroll by finger, instead of
  only by their thin scrollbars.

## [v0.6.6] - 2026-12-06

### Added

- **Cheats tab** in the in-game panel: Infinite Finisher, Infinite Signature,
  CPU Passive and OMG Ring Break. They apply at once, no restart, and the two
  infinite ones cover every human player, 1P and 2P alike. Team matches refuse
  them, and a cheated win still counts in Universe and career saves.
  (Fixed properly in v0.6.7 — see above.)
- The performance overlay's meters keep working on phones that hide the usual
  system counters: CPU, RAM, power and temperature fall back to other sources.
  A meter with no source shows "--", never a made-up number.
- Dynamic resolution, menu touch and check-for-updates apply at once from the
  panel instead of needing a restart.

### Fixed

- For players whose data still pointed at the old subfolder, the app-data
  folder moves into the game folder (Download/WWE 2K14/) once, on the next
  start.

## [v0.6.5] - 2026-12-05

### Fixed

- The update note in the launcher reads as plain text now, instead of showing
  raw HTML and Markdown tags.
- Storage is back where it started: all app data lives in the game folder
  again, with the logs in a `logs` subfolder inside it.
- PanVK is gone from the driver list. On Mali phones it produced a broken
  picture, so it is no longer offered. MaliSX2 and your phone's own driver are
  unaffected.

## [v0.6.4] - 2026-12-05

### Added

- The DLC installer checks the storage permission before opening the picker.
  Without All Files Access it says so and opens the permission screen, instead
  of failing with no reason given.

### Fixed

- Indonesian loads from the disc image again. A missing setting meant the game
  never received the translation, so the 11,303 Indonesian strings now load
  straight from the app as intended.

## [v0.6.3] - 2026-12-05

### Added

- **Dynamic resolution is back**: the picture steps down a notch on its own
  while the phone cannot keep up, and steps back up when it can. Sustained
  heat steps it down too. There is a DYNAMIC RESOLUTION switch in the launcher
  (GRAPHICS → UPSCALING) and in the in-game panel, on by default, and picking
  a preset never forces it back on.

### Changed

- Every release is now a full release (Latest), not a pre-release, and the
  release notes are written for players instead of copied from commit
  messages.

## [v0.6.2] - 2026-12-05

### Added

- **Indonesian without extracting**: the game loads the Indonesian translation
  straight from the app, so it works from the disc image (ISO) too — no
  repack and no copy in the game folder needed.
- **The launcher is in Indonesian too**: all 973 launcher strings follow the
  LANGUAGE setting, and switch back to English when you pick another language.

### Fixed

- The panel's DRIVER tab is honest now: drivers the app does not actually
  bundle no longer appear, and "Your phone's own driver" is translated.
- The FPS bar drags with the panel closed, in matches and in menus, and
  dragging it no longer moves the camera.

## [v0.6.1] - 2026-12-05

### Added

- **Launcher rebuilt**: a bottom tab bar (HOME / GRAPHICS / CONTROLS / LIBRARY
  / HELP), a home dashboard with GAME FILES, MODS and UPDATES status cards, a
  LIBRARY hub, a built-in log viewer, and a driver picker that shows your GPU
  next to the choices.
- **In-game panel rebuilt** in the game's own style — black, red and gold, all
  caps, sharp corners — with six tabs, drag scrolling, and all 83 panel
  strings in Indonesian.
- Menus now fill the screen; the match itself stays undistorted widescreen.
- A small frame-time graph at the right end of the FPS bar.

### Changed

- The LOW preset locked to 60 FPS instead of 30, leaning on dynamic
  resolution to hold it. (Reversed in v0.6.8, where 30 FPS proved steadier on
  weak phones.)

### Fixed

- Audio stutter: the audio cushion doubled, so short stalls no longer break
  the sound up.
- The FPS bar can be dragged again, and match loading preloads earlier, so
  entrances hitch less.

## [v0.6.0] - 2026-12-05

### Added

- **Indonesian in the game**: 11,303 menu and message strings plus 1,981
  cutscene captions, installed by the launcher.
- **Performance presets** LOW / MEDIUM / HIGH, plus an FPS lock
  (OFF / 30 / 60 / 120).
- **GPU driver packs** in the launcher — Turnip, MaliSX2 and more, matched to
  your GPU family, with a recommended pick for your phone.
- Launcher and in-game menu rebuilt to match the game, with a graphics slider
  (50–400%) and a restart button that plays again by itself.
- **FPS HUD**: a bar with nine meters, each on or off, draggable and pinnable.
- Widescreen fill without stretching the picture, and the picture no longer
  snaps when a match starts.
- Mods are moved, not copied: installing a mod moves the file you picked into
  the mods folder, so it never takes double space.
- All app data in one place, with a one-time migration for existing installs.
  (The exact folder moved around over the next few releases and settled in
  the game folder in v0.6.5.)

### Changed

- The project's own code is now licensed under GPL-3.0-or-later.

## [v0.5.2.1] - 2026-12-04

### Fixed

- A batch of fixes from the upstream PC port: black screen from boot on Mali
  phones, black stage screens on some phones, and invisible wrestlers after
  Superstar Threads or Create a Superstar.
- Your own music works in the Jukebox (CUSTOM MUSIC tab), and loading no
  longer gets stuck after a match when the winner uses your own music.
- Create-a-Logo pictures are no longer limited to two, extra attires can be
  renamed, invisible alternate attires are fixed, and Create an Arena logo
  editing works again.
- LT/RT work on the letter strip, Macho Man's fringe renders, the mini-tron
  copies onto the stage floor, cutscenes stutter less at camera cuts,
  entrances hitch less, the phone keyboard no longer pops up by itself, and
  tron previews build faster.

## [v0.5.1] - 2026-12-04

### Added

- First release of this Android port, with self-update pointed at this repo.
- Tron videos play at the right frame rate and rotation.
- Custom music: new songs play in replays and re-shoots, songs loop, and the
  preview plays dry.
- Properly signed release APK, so it installs and updates like a normal app.
