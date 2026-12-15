# Copyright (c) 2026 UnknuwProjects
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds and runs tools\tests\android_resolutions_test.cpp (the five Android
# resolution rows and the nearest-row rule for a stored 1440P / 4K pair).
# The nlohmann shim in tools\tests\shim is enough: the test never calls
# Load/Save, so the SDK's real header is not needed. 0 game runs.
#   pwsh -NoProfile -File tools\tests\android_resolutions_test.ps1
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
. "$root\tools\env.ps1" *> $null
$out = Join-Path $root 'out\android_resolutions_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'android_resolutions_test.exe'
& clang++ -std=c++20 -O1 "-I$root\src" "-I$root\tools\tests\shim" "$PSScriptRoot\android_resolutions_test.cpp" -o $exe
if ($LASTEXITCODE -ne 0) { 'compile failed'; exit 2 }
& $exe
exit $LASTEXITCODE
