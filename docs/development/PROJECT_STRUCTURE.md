# Project Structure & External Dependencies

## Overview

The repository holds the sources, tests, scripts and documentation. External
dependencies, the gdUnit4 addon and all build output stay out of Git.

## Directory Layout

```text
gdUnit4-coverage/
├── src/                           # Native GDExtension (C++)
│   ├── coverage/                  # Coverage data model, line analysis, LCOV export/parse
│   ├── editor/                    # Editor plugin, commands, gutter, report panel, runner download
│   ├── integration/               # Coverage singleton, line hit recorder, gdcov runner spawn, test support
│   ├── coverage_settings.h        # Project setting keys and defaults
│   ├── gdunit4_contract.h         # gdUnit4 script paths and meta keys the extension relies on
│   ├── gdunit4_events.h           # GdUnitEvent type ids, read from the installed gdUnit4
│   ├── godot_version.h            # Godot version helpers
│   ├── message_severity.h         # Severity of user-facing messages (EditorToaster values)
│   └── gdunit4_coverage.cpp/.h    # GDExtension entry point
├── addons/
│   ├── gdunit4_coverage/          # GDScript plugin + .gdextension manifest
│   │   └── bin/                   # Built extension libraries (NOT tracked)
│   ├── gdunit4_coverage_e2e/      # Editor end-to-end test driver (env-gated)
│   └── gdUnit4/                   # gdUnit4, installed by scripts/install_gdunit4.py (NOT tracked)
├── engine-patch/                  # gdcov engine patch per Godot minor (<major>.<minor>/), local build scripts
├── tests/                         # gdUnit4 test suites
├── examples/                      # Sample script used by the tests
├── demo/                          # Minimal standalone project for the example CI workflow
├── scripts/                       # Build, setup and install helpers
├── docs/                          # Documentation, see docs/README.md
├── assets/                        # Images used by the README and docs
├── .github/workflows/             # CI, gdcov builds, release pipeline
├── .github/actions/               # Composite actions shared by the workflows
├── .github/ci-config.json         # Supported Godot versions, pinned godot-cpp release, runners
├── SConstruct                     # SCons build configuration
├── project.godot                  # Godot project used for development and tests
├── runcoverage.cmd / rune2e.cmd   # Test runners (coverage run, editor E2E)
│
├── build/                         # Object files of the extension build (NOT tracked)
├── bin/                           # Local gdcov runner binaries (NOT tracked)
├── godot-source/                  # Godot source, only needed to build gdcov (NOT tracked)
└── .external/
    └── godot-cpp/                 # C++ bindings the extension builds against (NOT tracked)
```

## What Is Not Tracked

`.gitignore` keeps these out of Git:

- the external sources `.external/`, `godot-source/` and the installed `addons/gdUnit4/`
- the build output: `build/`, `addons/gdunit4_coverage/bin/` and compiled files
  (`.obj`, `.dll`, `.so`, `.dylib`, …)
- the local `gdcov` binaries in `/bin/` and `/.local-gdcov/`
- Godot's `.godot/` cache and the `*.uid` files
- test and coverage output (`reports/`, `coverage-reports/`, `*.lcov`)
- IDE and OS files

## External Dependencies

| Path                   | Content                                                                       | Needed for                                                    |
| ---------------------- | ----------------------------------------------------------------------------- | ------------------------------------------------------------- |
| `.external/godot-cpp/` | godot-cpp at the commit pinned as `godot-cpp.ref` in `.github/ci-config.json` | building the extension                                        |
| `godot-source/`        | the Godot engine source at a release tag                                      | building `gdcov` locally (`engine-patch/build_gdcov_local.*`) |
| `addons/gdUnit4/`      | gdUnit4 at the release pinned in `scripts/install_gdunit4.py`                 | running the tests                                             |

## Setup Instructions

### 1. Clone Repository

```bash
git clone https://github.com/godot-gdunit-labs/gdUnit4-coverage.git
cd gdUnit4-coverage
```

### 2. Check Out the External Sources

```bash
# godot-cpp and the Godot source (4.7-stable)
python scripts/download_godot_source.py
# or godot-cpp only, enough to build the extension
python scripts/download_godot_source.py --cpp-only

# gdUnit4 for the tests
python scripts/install_gdunit4.py
```

On Windows, `.\scripts\setup_windows.ps1` checks the toolchain and runs both scripts.

### 3. Build the Extension

```bash
python scripts/build.py
```

The [build guide](BUILD.md) covers the toolchain and the `scons` options. The library is
written to `addons/gdunit4_coverage/bin/`, the object files to `build/obj/`.

### Update

After `git pull`, rebuild the extension. When `godot-cpp.ref` in `.github/ci-config.json` changed, check out
godot-cpp again with `python scripts/download_godot_source.py --cpp-only --force`.

### Clean Build

```bash
scons target=template_debug platform=windows arch=x86_64 --clean
```

## Continuous Integration

`.github/workflows/ci-pr.yml` calls `ci-platform-tests.yml` once per platform, which fetches godot-cpp at the
commit pinned in `.github/ci-config.json`, installs gdUnit4 with `scripts/install_gdunit4.py`, builds the
extension and runs the test suites on the `gdcov` runner. `build-coverage-runner.yml` builds
the `gdcov` runners, `release.yml` builds and packages a release of a commit on `main`.
