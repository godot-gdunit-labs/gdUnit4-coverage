#!/usr/bin/env bash
# Local one-off gdcov build with auto-retry, mirroring build-coverage-runner.yml's
# scons flags (see RUNNER_BUILD_TEST_WORKFLOW.md - CI is normally the build
# authority; local MSVC throws non-deterministic C1001 internal-compiler errors,
# so this script retries instead of treating one crash as final).
#
# Usage:
#   ./build_gdcov_local.sh                  # build, -j4, 5 retries
#   ./build_gdcov_local.sh --sync-patch      # reset+reapply the patch first, then build
#   ./build_gdcov_local.sh -j 2 -n 3         # override jobs / max attempts
#   ./build_gdcov_local.sh --debug-symbols   # build with debug symbols (CI builds without)
#   ./build_gdcov_local.sh --source ../godot-4.8-rc1 --version-status rc1 --sync-patch
#
# The patch is taken from engine-patch/<major>.<minor>/, matching the version
# of the source checkout (godot-source by default).
#
# Builds with the newest MSVC toolset of Visual Studio 2026, like the CI image
# does. Older toolsets (Visual Studio 2022, MSVC 14.44) produce a much slower
# GDScript VM, so their timings are not comparable with CI builds.
#
# Never raise -j past a modest cap or drop --max-attempts to 0/omit retries:
# a bare/full-core local engine build has crashed this machine before (RAM
# exhaustion from many parallel cl.exe instances).

set -uo pipefail

JOBS=4
MAX_ATTEMPTS=5
SYNC_PATCH=0
DEBUG_SYMBOLS=no
SOURCE=""
VERSION_STATUS=""

while [ $# -gt 0 ]; do
  case "$1" in
    -j|--jobs) JOBS="$2"; shift 2 ;;
    -n|--max-attempts) MAX_ATTEMPTS="$2"; shift 2 ;;
    --sync-patch) SYNC_PATCH=1; shift ;;
    --debug-symbols) DEBUG_SYMBOLS=yes; shift ;;
    --source) SOURCE="$2"; shift 2 ;;
    --version-status) VERSION_STATUS="$2"; shift 2 ;;
    *) echo "unknown arg: $1" >&2; exit 1 ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
if [ -n "$SOURCE" ]; then
  SRC="$(cd "$SOURCE" && pwd)"
else
  SRC="$REPO_ROOT/godot-source"
fi

if [ ! -d "$SRC" ]; then
  echo "godot source checkout not found at $SRC" >&2
  exit 1
fi

MINOR="$(sed -n 's/^major = \([0-9]*\)$/\1/p' "$SRC/version.py").$(sed -n 's/^minor = \([0-9]*\)$/\1/p' "$SRC/version.py")"
PATCH="$REPO_ROOT/engine-patch/$MINOR/gdcov-coverage-mode.patch"
if [ ! -f "$PATCH" ]; then
  echo "no engine patch for Godot $MINOR at $PATCH" >&2
  exit 1
fi

if [ -n "$VERSION_STATUS" ]; then
  export GODOT_VERSION_STATUS="$VERSION_STATUS"
fi

if ! command -v scons >/dev/null 2>&1; then
  echo "scons not found on PATH" >&2
  exit 1
fi

MSVC_ARGS=()
VSWHERE="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
VS2026=""
if [ -x "$VSWHERE" ]; then
  VS2026="$("$VSWHERE" -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath | tr -d '\r')"
fi
if [ -n "$VS2026" ]; then
  MSVC_ARGS=(msvc_version=14.5)
  TOOLSET="$(tr -d '\r' < "$(cygpath -u "$VS2026")/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt" 2>/dev/null)"
  echo "Using Visual Studio 2026, MSVC toolset $TOOLSET ($VS2026)"
else
  echo "WARNING: Visual Studio 2026 with C++ build tools not found, SCons picks the default Visual Studio." \
    "Builds with older toolsets run GDScript much slower than the CI build." >&2
fi

if [ "$SYNC_PATCH" -eq 1 ]; then
  echo "Resetting patched files and reapplying $PATCH ..."
  ( cd "$SRC" && git checkout -- core/debugger/script_debugger.h core/extension/gdextension_interface.cpp \
      platform/windows/godot_res.rc platform/windows/godot_res_template.rc )
  git -C "$SRC" apply --verbose --ignore-whitespace "$PATCH"
fi

rm -f "$REPO_ROOT"/scons-local-build*.log

MAIN_LOG="$REPO_ROOT/scons-local-build.log"
SUCCESS=0
attempt=0

while [ "$attempt" -lt "$MAX_ATTEMPTS" ]; do
  attempt=$((attempt + 1))
  LOG="$REPO_ROOT/scons-local-build.attempt$attempt.log"
  ERRLOG="$REPO_ROOT/scons-local-build.attempt$attempt.err.log"
  echo "=== ATTEMPT $attempt / $MAX_ATTEMPTS starting ===" >> "$MAIN_LOG"

  # A crashed prior build can leave a stale vc140.pdb that fails the NEXT
  # build with an unrelated C1051 ("outdated PDB format") - clear it first.
  rm -f "$SRC/vc140.pdb"

  ( cd "$SRC" && scons platform=windows target=editor arch=x86_64 "${MSVC_ARGS[@]}" \
      accesskit=no d3d12=no debug_symbols="$DEBUG_SYMBOLS" redirect_build_objects=no \
      cache_path="$SRC/.scons_cache" cache_limit=4 \
      -j"$JOBS" ) > "$LOG" 2> "$ERRLOG"
  exit_code=$?

  echo "=== ATTEMPT $attempt exit code $exit_code ===" >> "$MAIN_LOG"

  if [ "$exit_code" -eq 0 ]; then
    SUCCESS=1
    break
  fi
done

if [ "$SUCCESS" -eq 1 ]; then
  echo "RETRY_LOOP_RESULT: SUCCESS after $attempt attempt(s)" | tee -a "$MAIN_LOG"
  ls -la "$SRC"/bin/*.exe
  exit 0
else
  echo "RETRY_LOOP_RESULT: FAILED after $MAX_ATTEMPTS attempts - stop retrying locally, use CI (build-coverage-runner.yml) instead" | tee -a "$MAIN_LOG"
  exit 1
fi
