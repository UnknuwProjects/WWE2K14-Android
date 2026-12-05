# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# v0.6.0: builds and runs tools\tests\presets_test.cpp (the graphics presets and the FPS lock, src\launcher_mobile\presets.h).
# 0 game runs.
#   pwsh -NoProfile -File tools\tests\presets_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\presets_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'presets_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\presets_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
