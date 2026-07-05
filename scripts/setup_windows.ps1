# Setup build environment for Windows
#
# Usage: .\scripts\setup_windows.ps1

Write-Host "Setting up gdUnit4-Coverage build environment for Windows" -ForegroundColor Cyan
Write-Host ""

$ErrorActionPreference = "Stop"
$projectRoot = (Get-Item $PSScriptRoot).Parent.FullName

# ========================================
# 1. Check Prerequisites
# ========================================

Write-Host "Checking prerequisites..." -ForegroundColor Yellow

# Check git
Write-Host "  Checking git..." -NoNewline
try {
    $gitVersion = & git --version 2>&1
    if ($?) {
        Write-Host " OK" -ForegroundColor Green
    } else {
        throw "git check failed"
    }
} catch {
    Write-Host " FAILED" -ForegroundColor Red
    Write-Host ""
    Write-Host "Error: git not found"
    Write-Host "Download from: https://git-scm.com/download/win"
    exit 1
}

# Check Python
Write-Host "  Checking Python..." -NoNewline
try {
    $pythonVersion = & python --version 2>&1
    if ($?) {
        Write-Host " OK" -ForegroundColor Green
    } else {
        throw "python check failed"
    }
} catch {
    Write-Host " FAILED" -ForegroundColor Red
    Write-Host ""
    Write-Host "Error: Python not found"
    Write-Host "Download from: https://www.python.org/downloads/"
    exit 1
}

Write-Host ""

# ========================================
# 2. Install SCons (if needed)
# ========================================

Write-Host "Checking SCons..." -ForegroundColor Yellow -NoNewline
if (Get-Command scons -ErrorAction SilentlyContinue) {
    Write-Host " OK (already installed)" -ForegroundColor Green
} else {
    Write-Host " Installing..." -ForegroundColor Yellow
    & python -m pip install scons
    if ($LASTEXITCODE -eq 0) {
        Write-Host "  OK SCons installed" -ForegroundColor Green
    } else {
        Write-Host "  FAILED Failed to install SCons" -ForegroundColor Red
        exit 1
    }
}

Write-Host ""

# ========================================
# 3. Check Visual Studio
# ========================================

# SCons locates MSVC through vswhere itself, cl.exe need not be in PATH.
Write-Host "Checking Visual Studio C++ build tools..." -ForegroundColor Yellow -NoNewline

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = $null
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}

if ($vsPath) {
    Write-Host " OK ($vsPath)" -ForegroundColor Green
} else {
    Write-Host " FAILED" -ForegroundColor Red
    Write-Host ""
    Write-Host "No Visual Studio installation with the C++ build tools found."
    Write-Host "Install Visual Studio or the Visual Studio Build Tools with the"
    Write-Host "'Desktop development with C++' workload."
    Write-Host ""
    Write-Host "Download from: https://visualstudio.microsoft.com/downloads/"
    exit 1
}

Write-Host ""

# ========================================
# 4. Check out godot-cpp and the Godot source
# ========================================

Write-Host "External sources" -ForegroundColor Yellow -NoNewline
$godotCppDir = Join-Path $projectRoot ".external\godot-cpp"
if (Test-Path $godotCppDir) {
    Write-Host " OK (godot-cpp already present)" -ForegroundColor Green
} else {
    Write-Host " Checking out..." -ForegroundColor Yellow
    & python (Join-Path $PSScriptRoot "download_godot_source.py")
    if ($LASTEXITCODE -ne 0) {
        Write-Host "  FAILED Failed to check out godot-cpp and the Godot source" -ForegroundColor Red
        exit 1
    }
}

Write-Host ""

# ========================================
# 5. Install gdUnit4 addon (pinned release)
# ========================================

Write-Host "gdUnit4 addon" -ForegroundColor Yellow -NoNewline
$gdUnit4Dir = Join-Path $projectRoot "addons\gdUnit4"
if (Test-Path $gdUnit4Dir) {
    Write-Host " OK (already installed)" -ForegroundColor Green
} else {
    Write-Host " Installing..." -ForegroundColor Yellow
    & python (Join-Path $PSScriptRoot "install_gdunit4.py")
    if ($LASTEXITCODE -eq 0) {
        Write-Host "  OK gdUnit4 installed" -ForegroundColor Green
    } else {
        Write-Host "  FAILED Failed to install gdUnit4" -ForegroundColor Red
        exit 1
    }
}

Write-Host ""

# ========================================
# 6. Summary
# ========================================

Write-Host "Setup Complete!" -ForegroundColor Green
Write-Host ""
Write-Host "Environment Summary:" -ForegroundColor Cyan
Write-Host "  Python:    $(& python --version)"
Write-Host "  SCons:     $((& scons --version | Select-String 'SCons: v') -replace '.*SCons: (v\d+\.\d+\.\d+).*', '$1')"
Write-Host "  MSVC:      $vsPath"
Write-Host "  Project:   $projectRoot"
Write-Host ""

Write-Host "Next steps:" -ForegroundColor Yellow
Write-Host "  1. Build the extension (close a running Godot editor first):"
Write-Host "     python scripts/build.py"
Write-Host ""
Write-Host "  2. Open the project in Godot 4.7 (a standard, non-.NET build):"
Write-Host "     & <path to Godot> -e --path ."
Write-Host ""

Write-Host "For more information, see docs/development/BUILD.md" -ForegroundColor Cyan
