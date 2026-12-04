# Build + install our patched ReXGlue SDK (thirdparty\rexglue-sdk-src, branch wwe2k14-local) and stage the DLLs and
# PDBs next to the game. Log: logs\sdk_build_<Run>.log. Installs to thirdparty\rexglue-sdk-vulkan: the prefix is
# explicit here because the SDK sets one only through its CMake presets (which this script does not use) — without
# it the install went to CMake's Windows default (C:\Program Files\ReXGlue) and nothing downstream found it.
#   pwsh -File tools\build_sdk.ps1 -Run s6a               incremental build + install
#   pwsh -File tools\build_sdk.ps1 -Run s6a -Reconfigure  re-run CMake with our Release flags first (full rebuild)
# Release flags (Session 6): -g -gcodeview + /DEBUG so every SDK build is profileable (no separate symbol build to
# keep in sync); /OPT:REF /OPT:ICF restore the link optimisations /DEBUG would otherwise turn off. Debug info does not
# change clang's generated code.
# Session 8 (task 2): -Pin "note" adds the freshly staged DLL hashes (+ the installed rexglue.exe) to tools\sdk_pins.json
# with the SDK commit and the matching patch file, after a successful build + stage; tools\build.ps1 refuses unpinned
# DLLs. -PinPatch names the patch file yourself (default: detected, see Find-SdkPatchMatch in tools\sdk_pins.ps1);
# -PinId names the entry (default pin-<commit7>-<MMdd-HHmm>). Commit the SDK change first so the pin names a real commit.
param([string]$Run = 's6', [switch]$Reconfigure, [string]$ExtraCxxFlags = '', [string]$Pin = '', [string]$PinPatch = '',
      [string]$PinId = '', [string]$PinAllowDirty = '')
# -PinAllowDirty "reason": pin even though the SDK tree has uncommitted changes (refused otherwise; the entry is marked).
if ($PSBoundParameters.ContainsKey('Pin') -and -not $Pin.Trim()) { 'build_sdk.ps1: -Pin needs a note, e.g. -Pin "s8 rebase onto upstream v0.11"'; exit 2 }
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\env.ps1' *> $null
$ErrorActionPreference = 'Continue'
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\runlock.ps1'
. "$PSScriptRoot\harness\thread_share.ps1"
. "$PSScriptRoot\admit\Admit.ps1"
$repo = 'C:\Users\Jarrod\wwe2k14-recomp'
$sdk = "$repo\thirdparty\rexglue-sdk-src"
$installDir = "$repo\thirdparty\rexglue-sdk-vulkan"
$log = "$repo\logs\sdk_build_$Run.log"
[void][System.IO.Directory]::CreateDirectory("$repo\logs")
# Session 8: the whole build + install + staging holds the run lock (no SDK build or DLL restage during a game run).
$lock = Enter-RunLock -Name "build_sdk.ps1 $Run"
try {
Set-Location $sdk
$t0 = Get-Date
if ($Reconfigure) {
    # The SDK's core code uses SSSE3/SSE4.1 intrinsics (memory.cpp calls
    # _mm_shuffle_epi8), and Clang refuses them unless the ISA flags are
    # on: MSVC accepts them with no flag, which is why the dev machine
    # never needed this. The repo's own PC tooling compiles against the
    # SDK with -msse4.1 (tools/android/cpu_semantics/run.ps1); -msse4.1
    # implies SSSE3, -mssse3 is listed explicitly so the requirement is
    # visible here.
    $cxx = "-O3 -DNDEBUG -g -gcodeview -mssse3 -msse4.1 $ExtraCxxFlags".Trim()
    # Ninja + Clang, like the win-amd64-release preset: on a clean checkout
    # there is no CMakeCache yet, so without -G and the compilers CMake
    # picks its Windows default (the Visual Studio generator with MSVC) and
    # the SDK's CMakeLists refuses it ("ReXGlue requires the Clang
    # compiler"). The dev machine never sees this because its build folder
    # already has a cache with clang in it.
    # -DCMAKE_BUILD_TYPE=Release is required, not optional: Ninja is a
    # single-config generator and ignores the --config Release on the
    # build command, so without a build type the _RELEASE flags above
    # never apply at all. That is why run #10 failed with the same six
    # SSSE3 errors as run #9 even though -mssse3 -msse4.1 were already
    # in CMAKE_CXX_FLAGS_RELEASE / CMAKE_C_FLAGS_RELEASE.
    # -DREXGLUE_USE_VULKAN=ON is required, not optional: the SDK only
    # adds the glslang/SPIRV toolchain (thirdparty/glslang, SPIRV
    # headers) when the Vulkan backend is on, but our Session 92 patch
    # builds pipeline/shader/translation_store.cpp unconditionally and
    # it includes spirv_translator.h -> spirv_builder.h ->
    # <SPIRV/SpvBuilder.h>. On Windows the SDK defaults to D3D12=ON,
    # Vulkan=OFF, so a clean checkout fails at [736/779] with
    # 'SPIRV/SpvBuilder.h' file not found (run #11). The dev machine
    # never sees this because its CMakeCache already has Vulkan=ON.
    # The game renders with Vulkan, so building the Vulkan backend is
    # the right configuration anyway; all of its submodules are
    # already initialized by apply_series.ps1.
    cmake -S . -B out/build/win-amd64 -G Ninja "-DCMAKE_BUILD_TYPE=Release" "-DREXGLUE_USE_VULKAN=ON" "-DCMAKE_C_COMPILER=clang" "-DCMAKE_CXX_COMPILER=clang++" "-DCMAKE_CXX_FLAGS_RELEASE=$cxx" "-DCMAKE_C_FLAGS_RELEASE=-O3 -DNDEBUG -g -gcodeview -mssse3 -msse4.1" `
        "-DCMAKE_SHARED_LINKER_FLAGS_RELEASE=-Wl,/DEBUG -Wl,/OPT:REF -Wl,/OPT:ICF" `
        "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,/DEBUG -Wl,/OPT:REF -Wl,/OPT:ICF" `
        "-DCMAKE_INSTALL_PREFIX=$installDir" *>&1 | Out-File $log
    $code = $LASTEXITCODE
    if ($code -ne 0) {
        "sdk configure failed (exit $code), log: $log"
        Get-Content $log | Select-String 'CMake Error|error' -Context 0, 3 | Select-Object -First 15 | ForEach-Object { $_.ToString() }
        exit $code
    }
}
# S112 RELEASEONE: an exclusive hold, so all the threads, as far as memory admits (tools\harness\thread_share.ps1 Request-ShareJobs; was a fixed 16)
try { $jobs = Request-ShareJobs -Lock $lock -Who "build_sdk.ps1 $Run" -Kind cc.sdk }
catch { "build_sdk.ps1: NOT BUILT, nothing compiled: $($_.Exception.Message)"; exit 75 }
cmake --build out/build/win-amd64 --config Release --target install -j $jobs *>&1 | Out-File $log -Append
$code = $LASTEXITCODE
Release-BuildParallel   # the compile queue's hold ends with the compiles
"sdk build exit: $code  elapsed: $([int]((Get-Date) - $t0).TotalSeconds)s  log: $log"
Get-Content $log | Select-String ': error|FAILED|error:' | Select-Object -First 30 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(300, $_.Line.Length)) }
if ($code -ne 0) { exit $code }

# The install must land where the game build looks for it (env.ps1, build.ps1, and build_game_android.ps1 all
# expect thirdparty\rexglue-sdk-vulkan). Prove it here, while the step can still fail fast: a step that
# reports success without an installed SDK only dies later at build.ps1's REXSDK gate.
$installFiles = @("$installDir\bin\rexglue.exe", "$installDir\bin\rexruntime.dll", "$installDir\bin\rexgpu-xenos.dll",
    "$installDir\lib\cmake\rexglue\rexglueConfig.cmake")
$missing = @($installFiles | Where-Object { -not (Test-Path -LiteralPath $_) })
if ($missing.Count) {
    "sdk install: MISSING in $installDir : $($missing -join ', ')"
    "sdk install: contents of $installDir :"
    Get-ChildItem $installDir -Recurse -File -ErrorAction SilentlyContinue | Select-Object -First 30 | ForEach-Object { "  $($_.FullName)" }
    exit 1
}
"sdk install: rexglue.exe + rexruntime.dll + rexgpu-xenos.dll + rexglueConfig.cmake in $installDir"
$env:REXSDK = $installDir

# Stage DLLs + PDBs next to the game (tools\build.ps1 also stages DLLs, but only from the install dir and without PDBs).
$exeDir = 'C:\Users\Jarrod\wwe2k14-recomp\out\build\win-amd64-release'
[void][System.IO.Directory]::CreateDirectory($exeDir)
foreach ($name in 'rexgpu-xenos', 'rexruntime') {
    foreach ($ext in 'dll', 'pdb') {
        $src = Join-Path "$sdk\out\win-amd64\Release" "$name.$ext"
        $dst = Join-Path $exeDir "$name.$ext"
        if (-not (Test-Path $src)) { "staging: $src not built (skipped)" }
        elseif (-not (Test-Path $dst) -or (Get-FileHash $dst).Hash -ne (Get-FileHash $src).Hash) {
            Copy-Item $src $dst -Force
            "staged: $name.$ext"
        }
    }
}
. 'C:\Users\Jarrod\wwe2k14-recomp\tools\sdk_pins.ps1'
if ($Pin) {
    # The staged DLLs and the installed copies build.ps1 would stage (normally identical; Add-SdkPin refuses if not).
    $pinFiles = @(Get-ChildItem "$exeDir\rex*.dll" -File | ForEach-Object FullName) + @(Get-ChildItem "$env:REXSDK\bin\rex*.dll" -File | ForEach-Object FullName)
    if (Test-Path "$env:REXSDK\bin\rexglue.exe") { $pinFiles += "$env:REXSDK\bin\rexglue.exe" }
    try {
        Add-SdkPin -Note $Pin.Trim() -Files $pinFiles -SdkDir $sdk -Id $PinId -Patch $PinPatch -AllowDirty $PinAllowDirty -Built "build_sdk.ps1 -Run $Run, $((Get-Date).ToString('s')) (log $log)"
    } catch { "sdk pin: NOT added: $($_.Exception.Message)"; $code = 4 }
}
Get-SdkPinLine -ExeDir $exeDir
} finally { Exit-RunLock $lock }
if ($code -ne 0) { exit $code }
