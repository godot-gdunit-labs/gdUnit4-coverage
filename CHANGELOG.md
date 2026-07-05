# Changelog

All notable changes to gdUnit4 Coverage will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Breaking Changes

- The project setting `gdunit4_coverage/runner/count_hits` is removed:
  coverage always records real per-line execution counts, so function
  calls, branch arms and the gutter hit counts show how often code ran,
  not only whether it ran. A value left in `project.godot` is removed at
  editor start.
- Coverage is recorded only in a run started for coverage: the gdcov command
  line must end with `-- --gdunit4-coverage`. The editor commands and
  `runcoverage.cmd` pass it; add it to CI command lines that call gdcov
  directly, without it gdcov records no coverage.
- gdUnit4 v6.2.3 or later is required (was v6.2). gdUnit4 v6.2.0 crashes at
  exit when a test suite has a script error (fixed in gdUnit4 v6.2.1); with
  gdcov this showed as a crashed coverage run. The tests and CI run on
  v6.2.3.
- The GDScript API class is renamed from `CoverageApi` to
  `GdUnit4CoverageApi`, so it no longer collides with other global class
  names.
- The API drops the methods left over from the debugger-based approach:
  `enable`, `disable`, `is_enabled`, `register_script`, `record_line`,
  `set_include_filters` and `set_exclude_filters`. Coverage is recorded by
  the extension during a coverage run; use the filter project settings
  instead of the filter methods. The session hook methods `hook_startup`,
  `hook_shutdown` and `is_armed` are no longer part of the API.
- The gdcov path is an editor setting now (**Editor Settings → Gdunit4
  Coverage → Runner → Gdcov Path**), no longer a project setting: the binary
  depends on the machine and its OS and must not end up in version control.
  A path left in `project.godot` is moved to the editor settings on the first
  editor start. "Setup Coverage Runner" installs gdcov into the editor's data
  folder, shared by all projects, instead of the project's `bin/` folder.
- The gdcov download source (`gdunit4_coverage/runner/manifest_url`) is an
  editor setting now. A project file can no longer decide which program
  the editor downloads and runs; a value left in `project.godot` is removed
  with a warning and not used.
- The default exclude filter also leaves out the gdUnit4 test folder
  (`res://test/`, or the folder set in
  `gdunit4/settings/test/test_lookup_folder`), so test code no longer
  counts as covered code. Projects that set `exclude_paths` themselves keep
  their value.
- The session hook file is renamed to `GdUnit4CoverageTestSessionHook.gd`.
  The plugin replaces the old entry in the gdUnit4 session hooks on start.
- The singleton methods `is_coverage_runner` and `is_coverage_run` are
  renamed to `has_gdcov_line_hook` and `was_started_for_coverage`. Neither is
  part of `GdUnit4CoverageApi`.
- The release library (`template_release`) contains the coverage core only,
  without the editor, runner and test support classes. Editor and coverage
  runs load the debug library and are not affected.

### Fixed

- The editor no longer reloads the extension while it runs: on macOS it could
  reload it when the editor window got the focus, which left the coverage
  classes without their methods, so the coverage commands and the report
  panel failed until the editor was restarted. After rebuilding the extension,
  restart the editor.
- The LCOV report is accepted by `genhtml` of lcov 2.4, which rejected it
  with "unexpected category UNK": the `func` line of each function with a
  body is now reported as a line record with the function's call count, like
  gcov and coverage.py do. Line totals grow by one line per function, so line
  coverage percentages shift slightly. Reports written by older versions
  still show in the editor; a partial run measures their scripts anew once.
- Scripts with CRLF line endings are analyzed like LF scripts: lines after a
  trailing backslash and the body lines of a multiline lambda no longer go
  missing, and the gutter no longer marks the report as outdated for them.
- The section headers of the coverage settings dialog follow the editor theme
  and scale with the editor font size.
- `scripts/setup_windows.ps1` runs on Windows PowerShell 5.1 and no longer
  requires `cl.exe` in `PATH`; `scripts/build.py` builds the extension with
  `scons` from the repository root, `scripts/download_godot_source.py` checks
  out godot-cpp at the pinned commit.
- After a partial run, the coverage panel no longer hides the scripts the run
  did not cover: the tree shows all tracked scripts by default. A scope button
  left of the filter box switches it to the scripts of the last partial run
  and back; the text filter narrows within the active scope instead of
  leaving it.
- The plugin's own scripts (`res://addons/gdunit4_coverage/`) are never
  tracked, also in projects that replace the default `exclude_paths`, for
  example to measure their own addons.
- Partial runs merge line by line. Before, a script touched by a partial run
  lost the hits of earlier runs; now each line keeps the higher count and a
  branch arm taken earlier stays taken.
- Implicit `if` fall-through arms (an `if` without `else`) are measured
  correctly without `count_hits`. Before, the arm showed as not taken when
  the condition was true at least once.
- The body lines of multiline lambdas inside brackets
  (`button.pressed.connect(func():`) count as executable lines and get
  their own coverage. Before, they were treated as continuation lines and
  shared the coverage of the statement line.
- Functions of inner classes are reported with their class names
  (`Inner.run`) instead of `run@12`.
- The script editor no longer shows coverage colors on the wrong lines of
  a script that changed since the coverage run; it hides them and says so
  in the Output panel.
- Member variables without a value that are untyped or typed `Variant`
  (`var x: Variant`) no longer count as uncovered lines. Godot generates no
  code for them, so they could never be covered.
- Code that runs before the gdUnit4 session hooks start is covered: member
  initializers of objects gdUnit4 creates at startup and static variable
  initializers of scripts loaded early. Coverage is armed when the extension
  loads instead of in the session hook.
- Plain and debug test runs ("Run Tests", "Debug Tests") no longer run any
  coverage code. Before, the session hook probed for gdcov in every gdUnit4
  session and Godot logged "Attempt to get non-existent interface function:
  'gdcov_set_coverage_line_hook'".
- The coverage panel shows `–` instead of 100% for a metric without
  anything to measure, such as branches of a script without branches.
- LCOV files with LCOV 2.x function records (`FN:<line>,<end line>,<name>`)
  load with the right function names.
- A failed LCOV write is reported reliably. Before, the write error was
  read after the file was closed.

- The coverage report survives an editor restart. Before, opening the
  coverage panel deleted the report file.
- The Clear button of the coverage panel asks before it deletes the report.
- Lines with a comment after `else:` are no longer counted as uncovered, and
  the else branch is measured.
- Functions with their body on the declaration line (`func f(): return 1`)
  get correct call counts.
- `match` patterns with a comment or with their body on the pattern line are
  handled correctly.
- Annotated functions (`@rpc func f():`) are detected, abstract functions are
  no longer listed, and `if(x):` without a space is detected as a branch.
- "Setup Coverage Runner" rejects manifest asset names that would write
  outside the install folder, keeps a working gdcov when the update fails and
  removes a partial download after a failed request.
- The setup prompt also offers the download when the configured gdcov belongs
  to another Godot version.
- Error messages of the coverage commands show up once, as a toast and an
  Output line, instead of also filling the error log.
- The script scan no longer loops forever on linked folders that point back
  to a parent.
- Property accessors (`get:`, `set(value):`) no longer count as uncovered
  lines, and local variables of functions with a multiline signature are
  measured. `enum{A, B}` without a space is no longer an executable line.
- Partial runs re-measure an untouched script whose executable lines changed
  since the report. Before, its outdated record was kept.
- `match` branch arms keep their pattern number in the `BRDA` records also
  when an arm before them cannot be measured.
- `GdUnit4CoverageApi.get_summary()` and `get_script_coverage()` include the
  lines executed so far when called during a coverage run.
- A coverage run that fails to start no longer leaves its session mode
  behind for the next run.
- The gdcov download fails after 60 seconds without progress instead of
  hanging; the manifest request times out after 30 seconds. A failed
  permission change of the downloaded binary fails the setup.
- The session hook no longer reports an error in plain test runs when the
  native extension is missing.
- New **Stop Coverage Run** command (Tools menu and Command Palette) ends a
  running or hanging gdcov run. The stop button of the gdUnit4 inspector
  stops a coverage run too, and the inspector leaves its running state. The
  Command Palette entry "Run FileSystem Tests with Coverage" runs the current
  FileSystem dock selection.
- The coverage panel shows a running coverage run in a banner: progress over
  the run's tests and a Stop button. The previous report stays visible and usable, its summary cards
  marked as previous values. After the run the banner shows the new values
  and their change, for example `Lines 53.8% (+1.2)`.

- Coverage recording is now thread-safe. Lines executed on worker threads are
  counted exactly, none are lost.
- The coverage panel sizes its columns for the editor's font and spacing:
  counters are no longer cut off with "…" and the percent bar shows up to
  100%.
- Coverage line colors stay in the script editor. Before, they vanished about
  a second after opening or editing a script, when the editor validated it.
  Clearing the coverage display also keeps the editor's own warning and error
  line colors now.
- A click in the coverage panel selects the whole row, and selected rows keep
  their percent and bar visible instead of turning gray.
- Coverage runs started from a .NET editor skip C# test suites with a warning.
  Before, the run stopped at the first C# suite, because gdcov runs GDScript
  tests only, and the remaining tests never ran.
- The editor detects new coverage reports reliably, also when two exports
  happen within the same second.
- An interrupted LCOV export no longer leaves a truncated report behind.
- Path filters match whole path segments: `res://src` no longer matches
  `res://src_old/`.
- Disabling the plugin in Project Settings > Plugins now also removes the
  coverage panel, gutter and commands, and unregisters the session hook.

### Changed

- gdcov is published for the latest stable release of every Godot minor
  since 4.7 and for the latest release candidate of a minor without a stable
  release yet, currently `4.7.2-stable` and `4.8-rc1`. "Setup Coverage
  Runner" installs the build that matches the running Godot version and
  falls back to the newest stable or release candidate build of the same
  minor.
- gdcov is also published for Intel Macs (macOS x86_64), so "Setup
  Coverage Runner" works there too.
- The gdcov engine patch is reduced to a single line hook; recording and
  counting moved into the extension. This version needs the matching gdcov
  build: an older gdcov reports "no coverage support", run "Setup Coverage
  Runner" to update it.
- gdcov is now built from the Godot editor target instead of the debug
  export template. Test suites that use editor classes such as
  `EditorInterface` now run with coverage; before, they failed to compile and
  aborted the whole run. The gdcov download is larger as a result.
- Directories with a `.gdignore` file and nested projects (their own
  `project.godot`) are no longer tracked, matching the folders the Godot
  editor skips.
- "Setup Coverage Runner" hashes the download in chunks instead of loading
  it into memory.
- The coverage panel is an editor dock (`EditorDock`) instead of a bottom
  panel control, replacing the deprecated Godot API. It still opens in the
  bottom dock and can be moved like other docks.

## [1.0.0]

### Changed

- The gdcov engine patch is reduced to a single line hook; recording and
  counting moved into the extension. This version needs the matching gdcov
  build: an older gdcov reports "no coverage support", run "Setup Coverage
  Runner" to update it.
- gdcov is now built from the Godot editor target instead of the debug
  export template. Test suites that use editor classes such as
  `EditorInterface` now run with coverage; before, they failed to compile and
  aborted the whole run. The gdcov download is larger as a result.
- gdUnit4 Coverage is now fully open source under the MIT License: the
  native GDExtension and the gdcov engine patch are published together with
  the GDScript plugin in this repository
- There is a single, full version: the trial build and its file cap are gone
- Godot 4.7 is now the minimum supported version

### Added

- macOS support for the extension and the gdcov runner

### Fixed

- A crash at editor exit caused by the runner setup prompt
- Overlapping columns in the coverage report panel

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
