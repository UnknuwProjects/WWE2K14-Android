# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# S172: builds and runs tools\tests\crowd_gpu_guard_test.cpp (the crowd
# guard, src\crowd_gpu_guard.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\crowd_gpu_guard_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\crowd_gpu_guard_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'crowd_gpu_guard_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\crowd_gpu_guard_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
