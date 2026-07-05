<#
.SYNOPSIS
  Local one-off gdcov build with auto-retry, mirroring build-coverage-runner.yml's
  scons flags (see RUNNER_BUILD_TEST_WORKFLOW.md - CI is normally the build
  authority; local MSVC throws non-deterministic C1001 internal-compiler errors,
  so this script retries instead of treating one crash as final).

.PARAMETER MaxAttempts
  Retry ceiling. Do not raise past 5 without reassessing the approach (see
  RUNNER_BUILD_TEST_WORKFLOW.md loop limits) - if it still fails, stop and use
  the CI workflow instead of pushing this higher.

.PARAMETER Jobs
  scons -j value. Keep this capped - a bare/full-core local engine build has
  crashed this machine before (RAM exhaustion from many parallel cl.exe
  instances). Never omit -j / pass the full core count here.

.PARAMETER DebugSymbols
  Builds with debug symbols (debug_symbols=yes) for debugging the engine. CI
  builds without them.

.PARAMETER Source
  Godot source checkout to build. Default is godot-source in the repository
  root. Use a separate checkout per Godot version, e.g. a release candidate
  checked out at the commit its godotengine/godot-builds release names.

.PARAMETER VersionStatus
  Version status the build reports, e.g. "rc1" for a release candidate, so the
  runner identifies itself like the official build. Default is the status of
  the checkout ("stable" on a stable tag).

.PARAMETER SyncPatch
  Resets the 4 patched engine files to pristine and reapplies
  engine-patch\<major>.<minor>\gdcov-coverage-mode.patch fresh, so the local checkout matches
  whatever the patch file currently contains (use after editing the patch, or
  whenever local and CI binaries need to match exactly).

.EXAMPLE
  .\build_gdcov_local.ps1 -SyncPatch
  .\build_gdcov_local.ps1 -Jobs 2 -MaxAttempts 3
  .\build_gdcov_local.ps1 -Source D:\godot-4.8-rc1 -VersionStatus rc1 -SyncPatch

.NOTES
  Builds with the newest MSVC toolset of Visual Studio 2026, like the CI image
  does. Older toolsets (Visual Studio 2022, MSVC 14.44) produce a much slower
  GDScript VM, so their timings are not comparable with CI builds.
#>
param(
    [int]$MaxAttempts = 5,
    [int]$Jobs = 4,
    [string]$Source,
    [string]$VersionStatus,
    [switch]$SyncPatch,
    [switch]$DebugSymbols
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$src = if ($Source) { (Resolve-Path $Source).Path } else { Join-Path $repoRoot "godot-source" }
$logDir = $repoRoot

if (-not (Test-Path $src)) {
    throw "godot source checkout not found at $src"
}

$versionPy = Get-Content (Join-Path $src "version.py")
$major = ($versionPy | Select-String '^major = (\d+)$').Matches[0].Groups[1].Value
$minor = ($versionPy | Select-String '^minor = (\d+)$').Matches[0].Groups[1].Value
$patch = Join-Path $repoRoot "engine-patch\$major.$minor\gdcov-coverage-mode.patch"
if (-not (Test-Path $patch)) {
    throw "no engine patch for Godot $major.$minor at $patch"
}

$scons = (Get-Command scons.exe -ErrorAction SilentlyContinue).Source
if (-not $scons) {
    throw "scons.exe not found on PATH"
}

$msvcArgs = @()
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$vs2026 = $null
if (Test-Path $vswhere) {
    $vs2026 = & $vswhere -products * -version "[18.0,19.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
}
if ($vs2026) {
    $msvcArgs = @("msvc_version=14.5")
    $toolset = Get-Content (Join-Path $vs2026 "VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt") -ErrorAction SilentlyContinue
    Write-Host "Using Visual Studio 2026, MSVC toolset $toolset ($vs2026)"
} else {
    Write-Warning "Visual Studio 2026 with C++ build tools not found, SCons picks the default Visual Studio. Builds with older toolsets run GDScript much slower than the CI build."
}

if ($SyncPatch) {
    Write-Host "Resetting patched files and reapplying $patch ..."
    Push-Location $src
    git checkout -- core/debugger/script_debugger.h core/extension/gdextension_interface.cpp `
        platform/windows/godot_res.rc platform/windows/godot_res_template.rc
    Pop-Location
    git -C $src apply --verbose --ignore-whitespace $patch
}

Get-ChildItem (Join-Path $logDir "scons-local-build*.log") -ErrorAction SilentlyContinue | Remove-Item -Force

if ($VersionStatus) {
    $env:GODOT_VERSION_STATUS = $VersionStatus
}

$mainLog = Join-Path $logDir "scons-local-build.log"
$attempt = 0
$success = $false

while ($attempt -lt $MaxAttempts) {
    $attempt++
    $log = Join-Path $logDir "scons-local-build.attempt$attempt.log"
    $err = Join-Path $logDir "scons-local-build.attempt$attempt.err.log"
    "=== ATTEMPT $attempt / $MaxAttempts starting ===" | Out-File -FilePath $mainLog -Append -Encoding utf8

    # A crashed prior build can leave a stale vc140.pdb that fails the NEXT
    # build with an unrelated C1051 ("outdated PDB format") - clear it first.
    $pdb = Join-Path $src "vc140.pdb"
    if (Test-Path $pdb) { Remove-Item $pdb -Force -ErrorAction SilentlyContinue }

    Push-Location $src
    $debugSymbolsArg = if ($DebugSymbols) { "debug_symbols=yes" } else { "debug_symbols=no" }
    $sconsArgs = @("platform=windows", "target=editor", "arch=x86_64") + $msvcArgs + @(
        "accesskit=no", "d3d12=no", $debugSymbolsArg, "redirect_build_objects=no",
        "cache_path=$src\.scons_cache", "cache_limit=4", "-j$Jobs")
    $p = Start-Process -FilePath $scons `
        -ArgumentList $sconsArgs `
        -RedirectStandardOutput $log -RedirectStandardError $err `
        -NoNewWindow -PassThru -Wait
    Pop-Location

    "=== ATTEMPT $attempt exit code $($p.ExitCode) ===" | Out-File -FilePath $mainLog -Append -Encoding utf8

    if ($p.ExitCode -eq 0) {
        $success = $true
        break
    }
}

if ($success) {
    "RETRY_LOOP_RESULT: SUCCESS after $attempt attempt(s)" | Tee-Object -FilePath $mainLog -Append
    Get-ChildItem (Join-Path $src "bin\*.exe")
} else {
    "RETRY_LOOP_RESULT: FAILED after $MaxAttempts attempts - stop retrying locally, use CI (build-coverage-runner.yml) instead" |
        Tee-Object -FilePath $mainLog -Append
    exit 1
}
