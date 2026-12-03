# Usage Guide

## Overview

Coverage runs are explicit — pick one of the "Run ... with Coverage"
commands rather than tests tracking coverage automatically every time.
This keeps normal (non-coverage) test runs at full speed, and lets you
scope a coverage run to exactly the tests you care about.

Before your first run, make sure the gdcov runner is set up
(**Project → Tools → GdUnit4 Coverage: Setup Coverage Runner**) — see
[Installation](INSTALLATION.md#step-4-set-up-the-gdcov-runner).

## Running Tests with Coverage

There are four entry points, all producing the same result:

- **Project → Tools → GdUnit4 Coverage: Run Tests with Coverage** — runs
  your full gdUnit4 test suite
- **gdUnit4 Inspector** → right-click a test/suite → **Run Tests with
  Coverage** — runs the selected tests
- **Script Editor** → right-click while editing a test file → **Run
  Tests with Coverage** — runs the current test file
- **FileSystem dock** → right-click a folder or test file → **Run Tests
  with Coverage** — runs everything under the selection

The Command Palette offers the same runs under `GdUnit4/…`; its
**Run FileSystem Tests with Coverage** runs the current FileSystem dock
selection.

Each of these spawns the gdcov runner, streams results live to the
gdUnit4 Inspector over gdUnit4's own TCP server, and — when the session
closes — writes the LCOV report and updates the editor gutter.

A run started via the Inspector or context menus for a subset of tests
is a **partial run**: it merges into the existing LCOV report. Scripts
this run did not touch keep their prior record; touched scripts merge
line by line (each line keeps the higher hit count, a branch arm taken
earlier stays taken), unless their executable lines changed since the
report, then they are measured from scratch. The full **Run Tests with
Coverage** command from the Tools menu is always an overall run.

To end a run early, or a gdcov runner that hangs without finishing its
session, press the stop button of the gdUnit4 inspector or use
**Project → Tools → GdUnit4 Coverage: Stop Coverage Run** (Command
Palette: `GdUnit4/Stop Coverage Run`). A stopped run writes no report.

## Viewing Coverage

### In the Editor Gutter

Open any tracked GDScript file — the gutter (left margin) colors each
line by its coverage:

<p align="center">
  <img
    src="../assets/gutter.png"
    alt="Coverage gutter in the Godot script editor: green lines were
      fully executed, amber lines were only partially covered (some
      branch arms taken, others not), and red lines were not executed
      at all"
    width="360"
  />
</p>

- **Green** — line executed by tests
- **Amber** — line partially covered (e.g. only some branch arms taken)
- **Red** — line not executed

Display style is configurable. Easiest: click the gear icon
("Coverage settings") in the **Coverage Report panel**'s toolbar to pop
up the settings dialog shown below — the same options also live under
**Project Settings → Gdunit4 Coverage → Visualization → View Mode** if
you'd rather edit them there. View Mode picks gutter only (default),
gutter + line color tint, or line tint only. The execution count of
each line can be shown in the gutter too (`Show Hit Counts`).

The gutter is applied automatically when a session closes. Reopened a
script afterward and lost the coloring? **Project → Tools → GdUnit4
Coverage: Show Last Report** reloads the last LCOV report into the
currently open editor without rerunning tests.

<p align="center">
  <img
    src="../assets/settings.png"
    alt="GdUnit Coverage Settings dialog showing Report, Runner, Filter,
      and Visualization sections, including the View Mode dropdown and
      Covered/Partial/Uncovered color swatches"
    width="380"
  />
</p>

### Coverage Report Panel

Click the **GdUnit Coverage** tab in the bottom dock (next to the
GdUnit Console) to open the panel. It loads on its own — no command
needed: the last report at editor start, then a fresh one after every
coverage run.

- **Summary cards** — Overall coverage, Line coverage, Branch coverage,
  Functions called. Each shows a percentage, covered/total detail, and
  a progress bar.
- **Source tree** — directory → script → function, with columns for
  Lines, Line %, Branches, Branch %. Double-click a row to open that
  script or function in the editor.
- **Scope button** — left of the filter box. The tree shows all tracked
  scripts of the report (file system icon). After a partial run, click it to
  show only the scripts that run covered (history icon), click again to go
  back; the choice stays for later runs. The tooltip names the active scope.
  After an overall run or an editor restart there is no last run to show and
  the button is disabled.
- **Filter box** — narrows the tree by script path within the active
  scope; the clear button (x) on its right empties it.
- **Run banner** — appears above the summary cards while a coverage run
  is in progress: a spinner, overall or partial run, a progress bar over
  the finished tests of the run (`12 / 40 tests`) and a **Stop** button. The last report
  stays visible and usable meanwhile; the summary cards are dimmed and
  marked *(previous)* until the run has finished. Then the banner shows
  the new values with their change since the run started, for example
  `Lines 53.8% (+1.2)`. A stopped run, or one that ended without a new
  report, says so and leaves the report unchanged. The banner hides
  itself after 20 seconds, or close it with its x button.

Percentages are color-coded against configurable thresholds
(**Project Settings → Gdunit4 Coverage → Report → Threshold Good/Warn
Percent**).

## Exporting Coverage

The LCOV report is written automatically at the end of every coverage
session to **Project Settings → Gdunit4 Coverage → Export → Lcov Path**
(default `user://coverage/coverage.lcov`). LCOV includes line, function,
and branch records, and can be:

- Loaded by CI/CD tools (GitHub Actions, GitLab CI, etc.)
- Viewed with `genhtml` or other LCOV-compatible viewers
- Uploaded to services like Codecov or Coveralls

You can also export or merge an extra copy from GDScript:

```gdscript
# Overwrite the file entirely
GdUnit4CoverageApi.export_lcov("user://coverage/extra.lcov")

# Merge this session's data into an existing file
GdUnit4CoverageApi.export_lcov_merged("user://coverage/extra.lcov")
```

## Clearing Coverage Data

The **Clear** button of the GdUnit Coverage panel deletes the report
after a confirmation. Partial runs merge into that report, so clearing
starts the accumulation from scratch.

## Filtering What Gets Tracked

Set the project settings `gdunit4_coverage/filter/include_paths` and
`exclude_paths`. The default exclude is the gdUnit4 addon `res://addons/gdUnit4/`, so the
test framework does not count as covered code. Everything else is measured, your own addons
below `res://addons/` included; add your test folder or third-party addons you do not want in
the report to `exclude_paths`. The plugin's own folder `res://addons/gdunit4_coverage/` is never
tracked, also when you replace the default excludes. A prefix matches whole path segments, so
`res://src` covers `res://src/player.gd` but not
`res://src_old/player.gd`. Untracked scripts get no per-line tracking
and do not appear in the report.

Never tracked, independent of the filters: directories with a
`.gdignore` file and nested projects (directories with their own
`project.godot`) - the same folders the Godot editor skips.

A coverage run that tracks no script at all ends with a warning in the run banner and in the
Output panel, naming the active filters.

## API Reference

See [API.md](API.md) for the complete `GdUnit4CoverageApi` reference.

## Examples

See [EXAMPLES.md](EXAMPLES.md) for practical workflows, including CI/CD.

## Troubleshooting

See [TROUBLESHOOTING.md](TROUBLESHOOTING.md) for common issues.

## Performance

Coverage runs on the **gdcov** runner, which records line hits
in-process — no bytecode instrumentation, no debugger round trips. Every
executed GDScript line calls the line hook (a table lookup, and a
counter increment for a tracked line), and the run uses the debugger
flag `-d`, which adds the engine's own per-line debugger work.

## Support

- 🐛 [Report Issues](https://github.com/godot-gdunit-labs/gdUnit4-coverage/issues)
- 💬 [Ask Questions](https://github.com/godot-gdunit-labs/gdUnit4-coverage/discussions)
