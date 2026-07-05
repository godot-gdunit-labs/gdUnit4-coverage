# API Reference

## GdUnit4CoverageApi

`GdUnit4CoverageApi` (`addons/gdunit4_coverage/GdUnit4CoverageApi.gd`) is a
stateless, static-style GDScript wrapper around the native `GdUnit4Coverage`
engine singleton provided by the C++ extension. Call it directly, never
instantiate it, e.g. `GdUnit4CoverageApi.get_summary()`.

The extension records coverage by itself during a coverage run; the API
reads the result. Coverage data exists only in the gdcov process of a
coverage run: called there, for example from a test suite, the reading
methods include the lines executed so far. In any other process, such
as the editor or a game, they report nothing measured; read the
exported LCOV report with `load_lcov()` instead. When the native extension isn't loaded, every method is
a safe no-op (dictionaries and strings return empty,
`export_lcov`/`export_lcov_merged` return `ERR_UNAVAILABLE`).

### `is_available() -> bool`

Returns `true` if the native coverage extension is loaded.

```gdscript
if not GdUnit4CoverageApi.is_available():
    print("gdUnit4 Coverage extension is not loaded")
```

### `get_version() -> String`

Returns the version of the native coverage extension, or an empty
string when unavailable.

### `reset() -> void`

Clears all collected coverage data.

### `get_summary() -> Dictionary`

Returns the coverage summary: `lines_found`, `lines_hit`,
`coverage_percent`, and per-script details under `scripts`. Empty when
the extension is unavailable.

```gdscript
var summary := GdUnit4CoverageApi.get_summary()
print("Coverage: %d/%d lines (%.1f%%)" % [
    summary.get("lines_hit", 0),
    summary.get("lines_found", 0),
    summary.get("coverage_percent", 0.0),
])
```

### `get_script_coverage(script_path: String) -> Dictionary`

Returns the per-line coverage of a single script as a mapping of line
number to execution count. Empty when unknown or unavailable.

### `export_lcov(path: String) -> Error`

Exports the collected coverage data as an LCOV tracefile (line,
function, and branch records) to `path` (supports `res://` and
`user://`). Returns `OK` on success.

```gdscript
var err := GdUnit4CoverageApi.export_lcov("user://coverage/coverage.lcov")
```

### `export_lcov_merged(path: String) -> Error`

Merges the collected data of a partial run into the LCOV tracefile at
`path`. Untouched scripts keep the file's existing record verbatim.
Scripts touched this session merge line by line: each line keeps the
higher hit count of both runs, and a branch arm taken earlier stays
taken. A script whose executable lines changed since the file's record
is measured from scratch. Scripts no longer registered are dropped. A
missing file behaves like `export_lcov()`. Returns `OK` on success.

### `load_lcov(path: String) -> Dictionary`

Loads an LCOV tracefile back into per-file coverage keyed by `res://`
script path. Each entry contains:

- `lines` — line number → execution count
- `functions` — function name → `{"line": int, "calls": int}`
- `branches` — branch line → array of per-arm taken counts

Returns the parsed report, empty when unreadable or the extension is
unavailable.

```gdscript
var report := GdUnit4CoverageApi.load_lcov("user://coverage/coverage.lcov")
for script_path: String in report:
    print("%s: %d lines" % [script_path, report[script_path]["lines"].size()])
```

## Integration with gdUnit4

Coverage is triggered from gdUnit4's own test discovery, not
automatically on every test run — see
[Usage Guide](USAGE.md#running-tests-with-coverage) for the four entry
points.

Under the hood, `addons/gdunit4_coverage/GdUnit4CoverageTestSessionHook.gd`
is what makes this possible. gdUnit4 has no other extension point that
runs inside the test process itself, before the first test and after
the last — at session end this hook collects the hits and exports the
report. Tracking itself is armed earlier, when the extension loads in
the gdcov runner, so code that runs before the first test is covered
too. The hook is wired in automatically when you enable the plugin;
nothing to configure. In a plain test run it does nothing. When a
coverage run finishes:

1. The gdcov runner's recorded hits are read
2. The LCOV report is written (`export_lcov` or `export_lcov_merged`
   for a partial run)
3. The editor gutter and Coverage Report panel update

## Settings

The gdcov runner path is an **editor setting** of your machine, under
**Editor Settings → Gdunit4 Coverage → Runner → Gdcov Path**. It is not
stored in the project, because the binary differs per machine and OS.
"Setup Coverage Runner" downloads gdcov into the editor's data folder and
sets it for you. Where it downloads from is the editor setting
`gdunit4_coverage/runner/manifest_url`, the official release unless you
point it at a mirror (an `https://` URL).

All other settings are project settings under **Project Settings →
Gdunit4 Coverage** (enable *Advanced Settings* to see them). Key ones:

| Setting                                          | Default                            | Purpose                                                                                                                  |
| ------------------------------------------------ | ---------------------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| `gdunit4_coverage/export/lcov_path`              | `user://coverage/coverage.lcov`    | LCOV report target                                                                                                       |
| `gdunit4_coverage/filter/include_paths`          | *(empty = everything)*             | `res://` prefixes to track                                                                                               |
| `gdunit4_coverage/filter/exclude_paths`          | `["res://addons/", "res://test/"]` | `res://` prefixes to skip; the default follows gdUnit4's test folder; `res://addons/gdunit4_coverage/` is always skipped |
| `gdunit4_coverage/visualization/view_mode`       | Gutter Only                        | Gutter Only / Gutter And Line Colors / Line Colors Only                                                                  |
| `gdunit4_coverage/visualization/show_hit_counts` | `false`                            | Render per-line hit counts in the gutter                                                                                 |
| `gdunit4_coverage/report/threshold_good_percent` | `75.0`                             | Report panel "good" color threshold                                                                                      |
| `gdunit4_coverage/report/threshold_warn_percent` | `50.0`                             | Report panel "warn" color threshold                                                                                      |

## Performance Considerations

- While coverage records, every executed GDScript line calls the gdcov
  line hook: a table lookup, and for a tracked line an atomic counter
  increment, for real per-line execution counts. The run also needs the
  debugger flag `-d`, which adds the engine's own per-line debugger work
- Coverage only runs via the gdcov runner during explicit coverage
  runs — it has no effect on normal test runs or exported game builds.
  An exported release build contains the coverage core only; exclude
  `addons/gdunit4_coverage/*` in the export filter to ship nothing of
  the plugin

## Limitations

- Requires a gdcov build matching your project's Godot minor version
  exactly — a mismatch is rejected, not silently ignored
- Only GDScript is measured; C# scripts are not tracked
- Branches are detected for `if`/`elif` and `match`; ternary expressions
  (`a if c else b`) and loop conditions are not reported as branches
- An `if` whose body sits on the same line (`if c: x`) is not reported
  as a branch, because its hits cannot be told apart from the condition
- A statement spread over several lines counts on its first line; the
  lines of a multiline lambda body count on their own

See [Troubleshooting](TROUBLESHOOTING.md) for details.

## See Also

- [Usage Guide](USAGE.md) — How to use coverage in your workflow
- [Examples](EXAMPLES.md) — Code examples
- [Troubleshooting](TROUBLESHOOTING.md) — Common issues
