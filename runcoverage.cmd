@echo off
setlocal enabledelayedexpansion

:: gdUnit4-Coverage test runner.
:: Runs gdUnit4 tests with automatic line coverage tracking on the gdcov runner
:: (a patched Godot editor build that records GDScript line hits in-process).
::
:: Requirements:
::  - GODOT_BIN (or --godot_binary) must point at a gdcov runner binary that
::    matches the project's Godot minor. A stock Godot binary runs the tests but
::    records no coverage.
::
:: How it works: the runner is launched with
::   -d                     activates the EngineDebugger (is_active() -> true),
::                          which the gdcov in-process coverage path requires
::   --ignore-error-breaks  keeps script errors raised by the tests from
::                          dropping into an interactive debugger break
:: The coverage session hook then arms in-process tracking and exports the LCOV
:: report (gdunit4_coverage/export/lcov_path, default user://coverage/coverage.lcov)
:: on session shutdown. There is no coverage server and no --remote-debug.
::
:: Not headless: gdUnit4 refuses --headless ("Headless mode is not supported").
:: Scope coverage with gdunit4_coverage/filter/include_paths|exclude_paths.
::
:: Usage is identical to addons/gdUnit4/runtest.cmd, e.g.:
::   runcoverage.cmd -a res://tests/

set "godot_binary="
set "filtered_args="

:parse_args
if "%~1"=="" goto end_parse_args
if "%~1"=="--godot_binary" (
    set "godot_binary=%~2"
    shift
    shift
) else (
    set "filtered_args=!filtered_args! %~1"
    shift
)
goto parse_args
:end_parse_args

if "!godot_binary!"=="" (
    set "godot_binary=%GODOT_BIN%"
)
if "!godot_binary!"=="" (
    echo Godot binary path is not specified.
    echo Please either:
    echo   - Set the environment variable: set GODOT_BIN=C:\path\to\gdcov.exe
    echo   - Or use the --godot_binary argument: --godot_binary C:\path\to\gdcov.exe
    echo Note: coverage requires the gdcov runner; a stock Godot records no coverage.
    exit /b 1
)
if not exist "!godot_binary!" (
    echo Error: The specified Godot binary '!godot_binary!' does not exist.
    exit /b 1
)

:: The plugin is plain GDScript - no C# build step needed, and no Mono/.NET
:: Godot build is required to use it (only building the GDExtension itself,
:: via scons, needs a C++ toolchain).

:: Run the tests on the gdcov runner with coverage activated.
"!godot_binary!" --path . -s -d --ignore-error-breaks res://addons/gdUnit4/bin/GdUnitCmdTool.gd !filtered_args! -- --gdunit4-coverage
set exit_code=%ERRORLEVEL%
echo Run tests ends with %exit_code%

:: Run the copy log command
"!godot_binary!" --headless --path . --quiet -s res://addons/gdUnit4/bin/GdUnitCopyLog.gd !filtered_args! > nul
exit /b %exit_code%
