<p align="center"><img src="assets/launcher/wwe2k14_logo.png" alt="WWE 2K14" width="520"></p>

# WWE 2K14: Native Android Recomp

An unofficial native Android port of the **Xbox 360 version of WWE 2K14**, statically recompiled to ARM64 and
rendered with Vulkan, built with the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk). WWE 2K14 never had a
PC release (2K15 was the first WWE game on PC), and it never had an Android one either — this is a preservation
project first and a creative toolkit second.

**No game files are included.** It runs only from your own copy of the Xbox 360 disc, dumped by you.

## What works

- The game natively: menus, matches start to finish, entrances with titantrons, the Royal Rumble, Hell in a Cell and
  the Elimination Chamber, 30 Years of WrestleMania, Create-a-Wrestler, saves, sound and controllers.
- Touch controls and controller support, Vulkan rendering.
- The game's own five languages (English, Deutsch, Français, Español, Italiano).
- A launcher in the style of the game's menus:
  - **Quick Match**: every match type from the game's PLAY menu, set up in the launcher, straight into the ring.
  - **Mods**: your own videos as titantrons and title reveals, and PNG pictures imported as real Create-a-Logo logos.
  - Settings (graphics, display, frame rate), a first-run wizard and a problem reporter.
- Extras: a free camera (CineCam), match replays and re-shoots.

How to play a build: install the APK from
[Releases](https://github.com/UnknuwProjects/WWE2K14-Android/releases), grant All Files Access, and pick your
`default.xex` in the launcher. What changed: [docs/release/CHANGELOG.md](docs/release/CHANGELOG.md).

## Building from source

The easiest build is GitHub Actions: push a tag `android-vX.Y.Z` (matching `android/VERSION`) and the workflow
builds a release APK and publishes it. A manual workflow run builds a dev APK instead. Both need the `XEX_KEY`
secret (the passphrase for `ci/default.xex.enc`); release builds also need the release keystore secrets
(`KEYSTORE_BASE64`, `KEYSTORE_PASSWORD`, `KEY_ALIAS`, `KEY_PASSWORD`).

To build on a Windows PC instead:

1. **Your game files.** Install the disc to an Xbox 360, copy the files to the PC (e.g. with FATXplorer), and put
   them in `game_data\extracted\` (it holds `default.xex`). `game_data\` is ignored by git.
2. **Tools:** Windows 10 / 11, standalone LLVM / Clang 20+, CMake 3.25+, Ninja, Visual Studio 2022 (Windows SDK),
   Python 3.12 (`tools\env.ps1` sets them up).
3. **The ReXGlue SDK v0.10.0** from source in `thirdparty\rexglue-sdk-src`, with this project's patches
   (`patches\rexglue-sdk\`), built and installed with `tools\build_sdk.ps1`.
4. **Codegen and PC build:** `pwsh -File tools\build.ps1` recompiles the game's code (the generated C++ goes to
   `generated\`, ignored by git: it comes from your own copy) and builds `wwe2k14.exe` and `wwe2k14_launcher.exe`.
   The PC build is part of the chain: codegen runs there first.
5. **Android build:** `pwsh -File tools\android\build_all.ps1 -Run <name>` builds the SDK, game library and
   launcher, and packages `out\android\apk\wwe2k14-android-dev.apk` (add `-Release` for the release APK).

## Layout

| Folder | What it holds |
|---|---|
| `src\` | The app around the recompiled game: fixes, settings, the scenario launcher, CineCam, replays, mods |
| `src\launcher\` | The PC launcher (Dear ImGui, Direct3D 11) |
| `src\launcher_mobile\` | The Android launcher and touch controls |
| `android\` | The Android app: manifest, Java code, `VERSION` |
| `config\` | Codegen hints and fixes for the recompiler |
| `patches\` | Changes to the ReXGlue SDK (renderer, presenter, performance) |
| `tools\` | Build, test, analysis and release scripts |
| `db\ids\` | Character, arena and match type id tables |
| `assets\` | The launcher's logo |

## Credits

- [wwe2k14-recomp](https://github.com/Jarrodfeng/wwe2k14-recomp) by [Jarrodfeng](https://github.com/Jarrodfeng), the PC
  recompilation this port is based on.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), the recompiler and runtime this is built on, with portions
  from [Xenia](https://xenia.jp).
- [360tools](https://github.com/sp00nznet/360tools): stub templates and the recompilation workflow.
- [Dear ImGui](https://github.com/ocornut/imgui), [SDL](https://libsdl.org), [FFmpeg](https://ffmpeg.org),
  [stb_image](https://github.com/nothings/stb), [nlohmann/json](https://github.com/nlohmann/json). Full list:
  [THIRD_PARTY_NOTICES.md](docs/release/THIRD_PARTY_NOTICES.md).
- Icon art: [SteamGridDB](https://www.steamgriddb.com) (fan-made).

## Licence

This project's own code is under the [GNU General Public License v3.0 or later](LICENSE) (GPL-3.0-or-later). Anyone
who shares a changed version must share its source under the same licence. It does not cover the game (WWE 2K14 and the
code recompiled from it belong to their owners), the WWE 2K14 logo and icon art, or third-party libraries (their
own licences: [THIRD_PARTY_NOTICES.md](docs/release/THIRD_PARTY_NOTICES.md)). The upstream wwe2k14-recomp code this
port is based on stays under its BSD 3-Clause License, with Jarrod's copyright notice kept in place; BSD is
GPL-compatible, so the project as a whole is GPL.

## Disclaimer

A non-commercial fan preservation project: no donations, no paid builds. Not affiliated with or endorsed by WWE, 2K,
Take-Two Interactive, Yuke's or Visual Concepts. WWE 2K14 and all related names, logos and characters belong to their
owners. This repository contains no game code or data: you need your own copy of the game.
