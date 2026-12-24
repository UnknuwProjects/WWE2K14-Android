# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# S177 MATCHSPLIT: builds and runs tools\tests\host_split_test.cpp (the
# frame split's pure rules, src\renderer_host\host_split.h). 0 game runs.
#   pwsh -NoProfile -File tools\tests\host_split_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\host_split_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'host_split_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "$PSScriptRoot\host_split_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
