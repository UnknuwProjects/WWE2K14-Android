# v0.6.2 (dynamic resolution restored): dynres_wiring_test.cpp on host clang — the wiring end to end
# (launcher setting -> flag -> cvar -> Start() and OnThermal), the real headers against the small
# shims in tools\tests\shim\rex. The nlohmann header comes from the SDK, like ladder_test
# (run_ladder_test.ps1); on a host without the SDK the test falls back to the minimal shim in
# tools\tests\shim\nlohmann (the test never calls Load/Save, so the shim only has to compile).
#   pwsh -File tools\tests\dynres_wiring_test.ps1
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\..\..\tools\env.ps1" | Out-Null
$R = Split-Path (Split-Path $PSScriptRoot)
$out = Join-Path $R 'out\android\cpu_semantics\dynres_wiring_test.exe'
New-Item -ItemType Directory -Force (Split-Path $out) | Out-Null
$shim = Join-Path $R 'tools\tests\shim'
$json = "$R/thirdparty/rexglue-sdk-src/thirdparty/inja/third_party/include"
& clang++ -w -std=gnu++20 -D_CRT_SECURE_NO_WARNINGS -DNOMINMAX -DWIN32_LEAN_AND_MEAN "-I$json" "-I$shim" (Join-Path $PSScriptRoot 'dynres_wiring_test.cpp') -o $out
if ($LASTEXITCODE) { throw 'build failed' }
& $out
exit $LASTEXITCODE
