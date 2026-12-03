# Testing and Troubleshooting

All tests are gdUnit4 test suites in `tests/`. There are no separate C++ tests: the C++
code is tested from GDScript through the extension's scripting surface, mostly through
`GdUnit4CoverageTestSupport` (see [Native API](../technical-design/NATIVE_API.md)).

## Test Suites

| Suite                                      | Covers                                                                               |
| ------------------------------------------ | ------------------------------------------------------------------------------------ |
| `tests/line_analyzer_test.gd`              | Candidate lines, functions and branches of `GdScriptLineAnalyzer`                    |
| `tests/line_analyzer_line_endings_test.gd` | `GdScriptLineAnalyzer` on sources with CRLF line endings                             |
| `tests/line_hit_recorder_test.gd`          | The gdcov line hook (real hits, only on gdcov) and the recorder replay               |
| `tests/lcov_report_test.gd`                | LCOV export, merge of partial runs, LCOV parser                                      |
| `tests/coverage_filter_test.gd`            | Include/exclude filters and the script scan                                          |
| `tests/coverage_runner_test.gd`            | `GdUnit4CoverageRunner`: preconditions, version guard, arguments, a real gdcov spawn |
| `tests/coverage_runner_downloader_test.gd` | Manifest lookup, asset name checks, sha256 verification                              |
| `tests/coverage_api_test.gd`               | The `GdUnit4CoverageApi` wrapper and the examples of [API reference](../API.md)      |
| `tests/demo_test.gd`                       | Coverage target for the editor end-to-end test (`examples/demo.gd`)                  |

Scripts the hook tests execute live in `tests/resources/`, which gdstyle does not lint.

## Running the Tests

Run all suites on the gdcov runner, so the hook tests run too:

```bash
set GODOT_BIN=C:\path\to\gdcov-4.7.2-stable.exe
runcoverage.cmd -a res://tests/ -c
```

On a stock Godot binary the suites still run, but the tests that need recorded hits are
skipped and no coverage report is written.

The repository's `project.godot` deliberately differs from the plugin defaults:
the visualization shows gutter and line colors with hit counts, and the gdUnit4 and
gdUnit4 Coverage addons are excluded.

After renaming or adding a `class_name`, refresh the class cache once with
`gdcov-4.7.2-stable.exe --headless --path . --import`, otherwise the test discovery reports
"Identifier not declared" parse errors.

## Editor End-to-End Test

Verifies the plugin inside a real Godot editor: command registration, gdcov spawning,
event streaming and the exported LCOV hit counts.

```bash
set GODOT_EDITOR_BIN=C:\path\to\Godot_v4.7.2-stable_win64_console.exe
rune2e.cmd
```

`rune2e.cmd` starts a stock Godot editor with `GDUNIT4_COVERAGE_E2E=1`, which activates
the otherwise inert `addons/gdunit4_coverage_e2e` plugin. Its driver
(`addons/gdunit4_coverage_e2e/coverage_e2e_driver.gd`) sets the gdcov editor setting,
waits for gdUnit4 and the coverage plugin and discovers the tests. It then runs every
coverage entry point in turn: the tool menu command as an overall run, checking the exact
per-line hit counts of `examples/demo.gd` in the exported LCOV and the report panel tree,
followed by partial runs from the inspector, the script editor and the FileSystem dock
that must merge into the report. Guard checks (a second run while one is running, a
non-suite selection, the inspector stop button) and the line colors after an editor
repaint follow, the clear button of the report panel is checked last. The editor quits
with exit code 0 on pass and 1 on fail.

The driver takes the gdcov binary from `GDUNIT4_COVERAGE_GDCOV_BIN` (set by CI), otherwise
from `bin/gdcov-<major>.<minor>-stable` in the repository. The environment switches the
plugin reads are collected in `src/editor/e2e_flags.h`:

- `GDUNIT4_COVERAGE_E2E=1` — activates the driver plugin; the runner setup prompt is
  skipped.
- `GDUNIT4_COVERAGE_E2E_SCREENSHOT` — a PNG file path: the report panel is brought to
  front after a session, and the driver saves an editor screenshot there before its last
  check.

Notes:

- Requires a display (gdUnit4 declines to load headless) and
  `gdunit4/settings/test/test_lookup_folder = "tests"`.
- Godot's `--script` option requires a MainLoop subclass even with `--editor`, so an
  EditorScript cannot be started from the command line; the env-gated plugin is the only
  scriptable editor entry point.

## Troubleshooting

### The extension does not load

`plugin.gd` warns "native GDExtension is not loaded". Build the extension for the editor's
platform (`scons target=template_debug platform=windows arch=x86_64`) and make sure no
running editor locks the library while building.

### No coverage data

The hook messages in the test output say why:

- "no active debugger" — gdcov was started without `-d`; `runcoverage.cmd` and the editor
  commands pass it.
- "this Godot binary has no coverage support" — the tests ran on a stock Godot binary,
  not on gdcov.
- A script is missing from the report — it is excluded by
  `gdunit4_coverage/filter/*`, lies in a folder with `.gdignore`, or in a nested project.

### gdcov hangs or opens the project manager

Security software may run an unknown gdcov binary in a sandbox. See
[Troubleshooting](../TROUBLESHOOTING.md#coverage-window-opens-then-hangs-forever).

### The LCOV report is rejected by other tools

Check it with `lcov --summary <report>`. Paths in `SF:` records are absolute OS paths, as
LCOV tools expect.
