# Editor Gutter Visualization

## Overview

The editor gutter feature provides immediate visual feedback of code coverage directly in the Godot script editor.
After running tests from the editor (or any run that produces an LCOV report),
developers see color-coded line indicators showing which lines were executed during testing.

## Visual Feedback

Coverage is displayed in one of three view modes (`gdunit4_coverage/visualization/view_mode`):

- **Gutter Only** (default) — colored stripe gutter left of the code
- **Gutter And Line Colors** — gutter plus full-line background tint (the configured colors dimmed to 35% alpha so the code stays readable)
- **Line Colors Only** — background tint only, no gutter

The colors are configurable (`visualization/color_covered`, `color_uncovered`, `color_partial`):

- **Green** (default) — Line executed during tests (covered)
- **Red** (default) — Line not executed (uncovered)
- **Yellow** (default, `color_partial`) — Branch line where some but not all arms were taken (from the LCOV `BRDA` records)
- *(no marker)* — Line carries no coverage information (comments, blank lines, ...)

`func` declaration lines are marked too: green/red by whether the function was ever called,
with the call count shown when `show_hit_counts` is on (from the `FN`/`FNDA` records - declarations never carry `DA` records themselves).

### Hit Counts

With `visualization/show_hit_counts` enabled, the gutter widens and renders the execution count of each covered line as text inside the colored bar,
right-aligned in the editor code font. The gutter width adapts to the largest count of the displayed script.
Counts are only drawn for covered lines — a red bar already communicates zero.

The gdcov runner records **real per-line execution counts**: every execution of a tracked line increments its counter,
so a loop body executed 100 times shows `100`.

The report addresses lines by number. When the executable lines of a script changed since the coverage run,
the gutter is not shown for that script and the Output panel says so once per report; a new coverage run shows it again.

### Live Updates

The plugin listens to `ProjectSettings.settings_changed` and re-applies the visualization immediately when any visualization setting changes — no editor restart
or test re-run needed.

## How It Works

The whole display pipeline is implemented in the native extension (`src/editor/coverage_editor_integration.cpp`) as `GdUnit4CoverageEditorIntegration`,
which the addon's `plugin.gd` hosts while the plugin is enabled in Project Settings > Plugins:

1. **Test Execution** — gdUnit4 runs the tests; the coverage session hook collects line hits and exports the LCOV report on session shutdown
2. **Session Close** — the editor plugin listens to gdUnit4's `gdunit_event` signal; on `SESSION_CLOSE` it polls until the report is final: for a run started by
   the coverage commands until the spawned gdcov runner has exited, for any other session until the export stamp (written after every LCOV export) has changed.
   Debug runs and non-coverage runs export nothing, so nothing is displayed
3. **Parsing** — the LCOV file is parsed by the extension (`LcovParser`,
   also exposed as `GdUnit4Coverage.load_lcov(path)`) into `{ "res://script.gd": { "lines": { line: hits }, "functions": …, "branches": … } }`
4. **Visualization** — a custom-draw gutter (`gdunit4_coverage`) is applied to the currently visible script editor; switching scripts re-applies the display via
   the `editor_script_changed` signal

## Manual Control

Entries in the editor **Tools** menu:

- **GdUnit4 Coverage: Run Tests with Coverage** — reproduce gdUnit4's editor test run (all tests) but on the configured gdcov runner (editor setting
  `gdunit4_coverage/runner/gdcov_path`): the runner streams its events back over gdUnit4's TCP server (so the inspector and console update live) and records
  coverage in process. The gutter is shown automatically on `SESSION_CLOSE`.
  This entry is registered by the native `GdUnit4CoverageEditorIntegration`; see [gdUnit4 Integration](INTEGRATION.md#editor-coverage-runs)
- **GdUnit4 Coverage: Stop Coverage Run** — terminate a running gdcov runner, e.g. one that hangs without closing its session,
  and close the session in the inspector (a `GdUnitSessionClose` event, as gdUnit4's own stop sends).
  The stop button of the gdUnit4 inspector toolbar does the same during a coverage run
- **GdUnit4 Coverage: Setup Coverage Runner** — download and install the gdcov runner matching the editor's Godot minor
- **GdUnit4 Coverage: Show Last Report** — (re)load the last LCOV report and display it
- **GdUnit4 Coverage: Clear Display** — remove the coverage gutter from all open script editors

Plus Command Palette entries under `GdUnit4/`, registered by `GdUnit4CoverageCommands`:

- **Run Inspector Tests with Coverage** — run the tests currently selected in the gdUnit4 inspector tree with coverage, same mechanism as above
- **Run ScriptEditor Tests with Coverage** — run the test suite open in the script editor
- **Run FileSystem Tests with Coverage** — run the current FileSystem dock selection
- **Stop Coverage Run** and **Setup Coverage Runner** — as in the Tools menu

## Configuration (Project Settings)

Display-related settings (see the [API Reference](NATIVE_API.md#project-settings) for the complete list including filters):

- `gdunit4_coverage/editor/show_coverage_gutter` (bool, default `true`) — automatically display coverage after a test session
- `gdunit4_coverage/export/lcov_path` (default `user://coverage/coverage.lcov`) — report location the display loads from
- `gdunit4_coverage/visualization/view_mode` (enum, default *Gutter Only*) — *Gutter Only* / *Gutter And Line Colors* / *Line Colors Only*
- `gdunit4_coverage/visualization/color_covered` / `color_uncovered` / `color_partial` (Color) — coverage colors; `color_partial` marks partially taken branch
  lines
- `gdunit4_coverage/visualization/show_hit_counts` (bool, default `false`) — render per-line hit counts inside the gutter

## Edge Cases

**Multiple Files** — Coverage data is kept for all files in the report; the display follows the currently visible script editor.

**Stale Coverage** — The gutter persists until the next coverage run or an explicit *Clear Display*.
Sessions that do not produce a new report (debug runs, plain `runtest` runs) intentionally leave the previous display untouched.

**Edited Files** — Line data refers to the state at test time. When the executable lines of a script changed since the run,
its coverage is not shown until the next coverage run.

## Future Enhancements

- File-level coverage percentage display in status bar
- Diff mode showing only changed lines
