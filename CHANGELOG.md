# Changelog

All notable changes to gdUnit4 Coverage will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Changed

- The default exclude filter leaves out only the gdUnit4 addon `res://addons/gdUnit4/`, instead of the whole `res://addons/` folder and the
  gdUnit4 test folder, so your own addons are measured. Add your test folder or third-party addons you do not want in the report to
  `exclude_paths`.

### Fixed

- A coverage run that tracks no script, because the filters exclude every script, now says so in the run banner and in the Output panel,
  naming the active filters, instead of ending with an empty report.

## [1.0.0] - 2026-12-03

The first stable release of gdUnit4 Coverage: line, function and branch coverage for GDScript tests run with gdUnit4, recorded inside the
engine by the gdcov coverage runner. gdUnit4 Coverage is fully open source under the MIT License.

### Requirements

- Godot 4.7 or later, standard build. gdcov is published for the latest stable release of every Godot minor since 4.7 and for the latest
  release candidate of a minor without a stable release yet, currently 4.7.2 and 4.8-rc1.
- gdUnit4 v6.2.3 or later.
- Windows (x86_64), Linux (x86_64) and macOS (Apple Silicon and Intel).

### Added

- Coverage recording inside the engine by the gdcov runner, without changing the code under test: real execution counts per line, exact also
  for code run on worker threads, including member and static variable initializers that run before the test session.
- Line, function and branch coverage, with branch arms for `if`/`elif`/`else` including implicit fall-through and for `match` patterns.
  Declarations, comments and continuation lines do not count as uncovered code.
- LCOV reports with line, function and branch records for `genhtml` and CI coverage services. Partial runs merge into the existing report line by
  line.
- Coverage runs from the Tools menu, the gdUnit4 inspector, the script editor, the FileSystem dock and the Command Palette, and a
  **Stop Coverage Run** command. Test suites that use editor classes such as `EditorInterface` run with coverage too.
- A coverage panel with summary cards, a filterable source tree, function call counts, a run banner with progress and the change against the
  previous run, and a scope switch between all tracked scripts and the scripts of the last partial run.
- Coverage colors in the script editor gutter, with optional hit counts and markers for partially taken branches.
- **Setup Coverage Runner**: downloads the gdcov build that matches the running Godot version, verifies its checksum and installs it for all
  projects, prompted on startup when no runner is set up.
- Include and exclude filters as project settings. The gdUnit4 test folder, folders with a `.gdignore` file and nested projects are excluded by
  default.
- The `GdUnit4CoverageApi` GDScript API to read the summary and per-script coverage, reset coverage, and export or load LCOV reports.
- Coverage for command-line and CI runs through the gdUnit4 session hook, with an example GitHub Actions workflow.

## [0.1.3] - [0.1.4]

### Added

- A hint in the "Setup Coverage Runner" popup and console log warning that
  antivirus/security software may flag or block a freshly installed gdcov
  binary on its first run, with a link to [Troubleshooting][ts-hang]
- The spawned gdcov runner now writes its own engine log, making failures
  that happen before it can stream any events back much easier to diagnose

### Fixed

- A rare crash in trial mode when a test suite exceeded the trial's file
  cap, caused by a data race in the discard path
- gdcov is now verified by its filename instead of being executed to check
  it, avoiding running an unverified binary
- Errors that decline a coverage run are now always logged to the editor
  Output panel, not just shown as a toast that can be missed

### Documentation

- Added a "What Is gdcov?" section to [How It Works](docs/HOW_IT_WORKS.md)
  explaining exactly what the coverage patch does and does not do
- Added a troubleshooting entry for antivirus/security software blocking
  gdcov, with screenshots walking through cause and fix

## [0.1.0] - [0.1.2]

### Added

- Line-by-line code coverage tracking for GDScript, recorded in-process by
  the **gdcov** patched-engine runner — see
  [How It Works](docs/HOW_IT_WORKS.md) for how it works
- LCOV format export (line, function, and branch records) for standard tool
  compatibility
- Visual coverage feedback in the Godot script editor: gutter coloring plus
  a Coverage Report panel
- gdUnit4 integration via a test session hook — coverage runs from the
  editor Tools menu, the gdUnit4 Inspector, the script editor context menu,
  or the FileSystem dock
- `CoverageApi` GDScript API for manual export, filtering, and reset

---

**Note:** Versions before 1.0.0 were beta releases.

[ts-hang]: docs/TROUBLESHOOTING.md#coverage-window-opens-then-hangs-forever

<!-- markdownlint-configure-file { "MD024": { "siblings_only": true } } -->
