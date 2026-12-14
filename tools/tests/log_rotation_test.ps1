# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs tools\tests\log_rotation_test.cpp (the session logs keep current + _prev + crash_*,
# src\launcher_mobile\log_rotation.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\log_rotation_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\log_rotation_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'log_rotation_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\log_rotation_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
