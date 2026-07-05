@echo off
setlocal enabledelayedexpansion

:: gdUnit4-Coverage end-to-end test runner.
:: Launches a stock Godot editor with GDUNIT4_COVERAGE_E2E=1, which activates
:: the otherwise inert addons/gdunit4_coverage_e2e plugin. Its driver
:: (addons/gdunit4_coverage_e2e/coverage_e2e_driver.gd) waits for gdUnit4 and the coverage
:: plugin, discovers the tests, selects them in the inspector and executes
:: the "Run Inspector Tests with Coverage" command; the spawned gdcov runner
:: streams its events back and exports the LCOV report, which the driver
:: verifies. The editor quits with exit code 0 on pass, 1 on fail.
::
:: Requirements:
::  - GODOT_EDITOR_BIN (or --godot_binary) must point at a stock Godot editor
::    binary matching the project's Godot version. This is NOT the gdcov
::    runner - the E2E driver points the gdcov editor setting at
::    GDUNIT4_COVERAGE_GDCOV_BIN, or at bin\gdcov-<version>-stable.exe.
::  - The native extension must be built (scons target=template_debug).
::  - Not headless: gdUnit4 declines to load without a display.

set "godot_binary="

:parse_args
if "%~1"=="" goto end_parse_args
if "%~1"=="--godot_binary" (
    set "godot_binary=%~2"
    shift
    shift
) else (
    shift
)
goto parse_args
:end_parse_args

if "!godot_binary!"=="" (
    set "godot_binary=%GODOT_EDITOR_BIN%"
)
if "!godot_binary!"=="" (
    echo Godot editor binary path is not specified.
    echo Please either:
    echo   - Set the environment variable: set GODOT_EDITOR_BIN=C:\path\to\Godot_editor.exe
    echo   - Or use the --godot_binary argument: --godot_binary C:\path\to\Godot_editor.exe
    echo Note: use a stock Godot editor binary, not the gdcov runner.
    exit /b 1
)
if not exist "!godot_binary!" (
    echo Error: The specified Godot editor binary '!godot_binary!' does not exist.
    exit /b 1
)

set GDUNIT4_COVERAGE_E2E=1
"!godot_binary!" --path . --editor
set exit_code=%ERRORLEVEL%
echo E2E test ends with %exit_code%
exit /b %exit_code%
