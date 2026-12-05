# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs tools\tests\logs_sweep_test.cpp (the SDK's game log, swept out of the old logs home,
# src\launcher_mobile\logs_sweep.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\logs_sweep_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\logs_sweep_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'logs_sweep_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\logs_sweep_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
