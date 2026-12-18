# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# S175: builds and runs tools\tests\entrance_watchdog_test.cpp (the
# entrance watchdog, src\entrance_watchdog.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\entrance_watchdog_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\entrance_watchdog_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'entrance_watchdog_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\entrance_watchdog_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
