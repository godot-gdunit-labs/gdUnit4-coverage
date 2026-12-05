# Build & Setup Guide

## Environment Setup

### Godot Installation

**Current Setup:**

- **Godot Version:** 4.7 or later (stable or release candidate), standard (non-.NET) build
- **Installation Path:** any folder. `rune2e.cmd` finds the editor through the
  `GODOT_EDITOR_BIN` environment variable, `runcoverage.cmd` the `gdcov` runner through
  `GODOT_BIN`
- A .NET build also works, but is not required.

### Prerequisites

#### Windows

- **Visual Studio 2022 or 2026**, or the matching **Build Tools**
  - C++ workload with MSVC compiler
  - Windows SDK
  - Building `gdcov` locally (`engine-patch/build_gdcov_local.ps1`) needs
    Visual Studio 2026 and SCons 4.10.1 or newer, the toolchain of the CI build.
    Older toolsets build a much slower GDScript VM.
    Godot 4.8 and later also need the Python module `zstandard` (`pip install zstandard`).
- **SCons** — Build system for GDExtension
  - Install: `pip install scons`
  - Verify: `scons --version`

#### Linux

- **GCC/Clang** — C++ compiler
  - Ubuntu: `sudo apt-get install build-essential`
  - Fedora: `sudo dnf install gcc-c++`
- **SCons**
  - Ubuntu: `sudo apt-get install scons`
  - Fedora: `sudo dnf install scons`

#### macOS

- **Xcode Command Line Tools**
  - Install: `xcode-select --install`
- **SCons**
  - Install: `brew install scons`

> **macOS support:** the extension library (universal x86_64+arm64) and the
> gdcov coverage runner (arm64 only) both build and are tested in CI
> (`ci-pr.yml`, `build-coverage-runner.yml`) and ship as release assets
> alongside Windows/Linux. Neither is code-signed or notarized (no Apple
> Developer account) - Gatekeeper may warn or refuse to run a binary
> downloaded outside the in-editor "Setup Coverage Runner" flow (e.g. via a
> browser). If that happens, right-click → Open once, or run
> `xattr -cr <path>` to clear the quarantine flag.

### gdUnit4 Addon

`addons/gdUnit4/` is not vendored in this repo — install it from a pinned upstream
release before building or testing:

```bash
python scripts/install_gdunit4.py
```

`scripts/setup_windows.ps1` runs this automatically. Re-run with `--force` to reinstall, or
`--version <tag>` to pin a different `godot-gdunit-labs/gdUnit4` release.

## Project Structure

The repository layout is described in [Project structure](PROJECT_STRUCTURE.md). The
build needs `SConstruct` in the repository root and the godot-cpp checkout in
`.external/godot-cpp`; it writes the library to `addons/gdunit4_coverage/bin/`.

## Build Process

### Step 1: Check Out godot-cpp

The build uses godot-cpp `10.0.0-stable`, pinned by its commit in
`.github/ci-config.json`, and binds the 4.7 API through `api_version`. Newer
Godot versions load the extension through GDExtension's forward compatibility.

```bash
python scripts/download_godot_source.py --cpp-only
```

Without `--cpp-only` the script also checks out the Godot engine source into
`godot-source/`, which is only needed to build `gdcov` locally. `scripts/setup_windows.ps1`
runs the full checkout on Windows.

### Step 2: Build the Extension

Close a running Godot editor first, it locks the library and does not reload a new build. From the repository root:

```bash
# Windows
scons target=template_debug platform=windows arch=x86_64
# Linux
scons target=template_debug platform=linux arch=x86_64
# macOS, one universal (x86_64 + arm64) library
scons target=template_debug platform=macos arch=universal
```

`python scripts/build.py` runs the same build for the host platform (`--target`,
`--arch`, `--jobs` and `--clean` adjust it).

The library lands in `addons/gdunit4_coverage/bin/` as
`libgdunit4_coverage.<platform>.<target>.<arch>.dll` / `.so`, or as
`libgdunit4_coverage.macos.<target>.framework` on macOS. The
`addons/gdunit4_coverage/gdunit4_coverage.gdextension` manifest already points at these
paths, nothing has to be added to `project.godot`.

#### Build Targets

- **`target=template_debug`** — the library the editor and the test runs load. It
  contains the editor features, the `gdcov` runner integration and the test support.
- **`target=template_release`** — the library of an exported release game. It contains
  the coverage core only.
- **`platform=windows|linux|macos`** — the target platform. The CI builds each platform
  on its own runner, there is no cross-compilation setup.
- **`arch=x86_64|arm64|universal`** — the target architecture; `universal` on macOS.
- **`werror=yes`** — treats warnings as errors, as the CI build does.

### Step 3: Verify Installation

Open the project in a Godot 4.7 editor:

```powershell
& <path to Godot> -e --path .
```

Check in Godot editor:

1. **Project → Project Settings → Plugins**
   - "gdUnit4 Coverage" is listed and enabled
2. **Project → Tools**
   - The "GdUnit4 Coverage: …" entries are listed, for example "Run Tests with Coverage"
3. **Bottom panel**
   - The "GdUnit Coverage" report panel is available next to the GdUnit Console

## Troubleshooting

### Issue: "SCons not found"

**Solution:**
```powershell
pip install scons
scons --version  # Verify installation
```

### Issue: "MSVC compiler not found"

**Solution:**

- Install Visual Studio or the Visual Studio Build Tools with the "Desktop development
  with C++" workload. SCons finds the installation itself, `cl.exe` does not have to be
  in `PATH`.

### Issue: Extension library not loading in Godot

**Solution:**

1. Check that the library exists at the path `gdunit4_coverage.gdextension` lists for
   your platform, build type and architecture
2. Build `template_debug`: the editor loads the debug library
3. Check the Godot Output panel for the load error
4. Close the editor before rebuilding, a running editor keeps the old library locked

### Issue: "godot-cpp" headers not found

**Solution:**

1. Run `python scripts/download_godot_source.py --cpp-only`, or clone godot-cpp into
   `.external/godot-cpp` by hand and check out the commit pinned as `godot-cpp.ref` in
   `.github/ci-config.json`
2. A checkout at another commit can fail to build: run the script with `--force` to check
   out the pinned commit again

## Development Workflow

### Quick Build & Test

```bash
# 1. Build the C++ extension (editor closed)
scons target=template_debug platform=windows arch=x86_64

# 2. Run the tests with coverage on the gdcov runner (GODOT_BIN = gdcov binary)
./runcoverage.cmd -a res://tests/ -c
```

The [testing guide](TESTING.md) covers the test runs and the editor end-to-end test.

### Incremental Build

**C++ Changes:** run the same `scons` command again, it rebuilds the changed files only.

**GDScript Changes:** none needed — GDScript is interpreted, just reload the project.

### Clean Build

```bash
# Remove the build output of a target
scons target=template_debug platform=windows arch=x86_64 --clean
```

## CI/CD Build

`.github/ci-config.json` defines the supported Godot versions, the pinned godot-cpp
release and the runner of every platform in one place. Every workflow reads it through
the action `.github/actions/ci-config`, which also checks that the pinned commit is the
commit of the named godot-cpp release.

The file has two runner maps. `runners` runs the extension build and the tests, whose
results never leave CI. `gdcov-runners` builds the `gdcov` binaries that users download,
so its Linux runner stays on `ubuntu-22.04`: a Linux binary needs at least the glibc of
the system it was built on, glibc 2.35 there instead of 2.39 on `ubuntu-24.04`, which
keeps `gdcov` running on Ubuntu 22.04 and Debian 12. When GitHub retires that image,
either build in a container with an older glibc or raise the documented minimum.

`.github/workflows/ci-pr.yml` lints the C++ and Python sources and
calls `ci-platform-tests.yml` once per platform, so each platform runs its own chain without
waiting for the others: it builds both targets with `werror=yes`, runs the test suite on
the `gdcov` runner for every listed Godot version, runs the editor E2E test on the stock
editor and checks the coverage reports with `genhtml`. It runs for every pull request on
all platforms, a pull request that only changes documentation skips the build and
tests. The job `result` sums up all jobs under one stable name, use it
as the required check of the branch protection, together with the rule that a branch
must be up to date before merging. Then every commit on `main` is a tested state, so
`main` itself runs no tests, and `release.yml` does not test again: a tag must point to
a commit on `main`, and the release only builds the libs of that commit. The godot-cpp fetch, build cache and build steps live
in the shared action `.github/actions/build-extension`. The extension build and the `gdcov` build share
one SCons object cache scheme, `.github/actions/scons-cache-restore` and `scons-cache-save`: SCons stores every
object under its build signature, so a new source commit, compiler or flag misses only the affected objects,
and every run saves the objects it used under a new key.
`cache-warm.yml` uses the action twice a week to renew the cache of every platform on `main`, so
pull requests and releases build warm, and on a push to `main` that changes the build, to update it
right away. It keeps the SCons object caches of the `gdcov`
builds alive too, provided `build-coverage-runner.yml` was dispatched from `main`.
GitHub disables scheduled workflows of a public repository after 60 days without
activity; re-enable `cache-warm.yml` on the Actions page when that happens.
Coverage for your own project in CI is described in [Examples](../EXAMPLES.md#example-5-github-actions-cicd-integration).

### Setting Up the CI in a New Repository

Releases and caches stay with the repository they were made in. In a new repository
(a fork, or after moving the code), the CI fails until it has its own:

1. Dispatch `build-coverage-runner.yml` from `main` once for every version in
   `godot-versions` of `.github/ci-config.json`. The tests download `gdcov` from the
   `gdcov-<version>` releases of the same repository.
2. Dispatch `cache-warm.yml` from `main` once, or push to `main`, to build the
   SCons object caches of the extension.

## Adopting a New Godot Version (gdcov)

The plugin downloads the `gdcov` runner that matches the user's Godot version
exactly, for their own platform, so every supported Godot version needs a
complete set: Windows (x86_64), Linux (x86_64) and macOS (arm64 and x86_64). Before
declaring support for a new version:

1. Dispatch `build-coverage-runner.yml` from `main` with `godot_version=<tag>` (for
   example `4.8-stable`). It builds all three platforms by default and publishes them to
   a `gdcov-<tag>` release on this repo. A cold build takes over an hour, so run it
   once per version, or when the engine patch changes.
2. Check the run summary says the release is complete. A run with a narrowed
   `platforms` list reports the release as incomplete.
3. Add the version to `godot-versions` in `.github/ci-config.json` and to the
   supported-version lists in the documentation, then run
   the `release` workflow as a dry run. It fails if any `gdcov-*` release is
   missing a platform, and a real tag regenerates the download manifest.

`scripts/build_gdcov_manifest.py --check <sums-root>` runs the same completeness
check locally against downloaded `SHA256SUMS` files.

## Build Options

- **Parallel compilation:** `scons -j8 …` compiles with 8 jobs.
- **Link-time optimization:** `lto=none|auto|thin|full`, from godot-cpp. The default is
  `none`, `auto` with `production=yes`.

## Reference

### Godot 4.7 Documentation

- [GDExtension Guide](https://docs.godotengine.org/en/stable/tutorials/scripting/gdextension/index.html)

### SCons Documentation

- [SCons User Guide](https://scons.org/doc/)
- [godot-cpp](https://github.com/godotengine/godot-cpp)

### Related Build Files

- `SConstruct` — SCons build file in the repository root
- `addons/gdunit4_coverage/gdunit4_coverage.gdextension` — GDExtension manifest
