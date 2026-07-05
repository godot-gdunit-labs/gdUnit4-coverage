# Native API

## Layers

The extension exposes three scripting surfaces:

1. **`GdUnit4CoverageApi`** — the public GDScript API (`addons/gdunit4_coverage/GdUnit4CoverageApi.gd`), documented for users in [API reference](../API.md).
2. **`GdUnit4Coverage`** — the engine singleton registered by the C++ extension (`src/integration/coverage_singleton.*`). `GdUnit4CoverageApi` forwards to it.
3. **`GdUnit4CoverageTestSupport`** — entry points for this project's own test suites (`src/integration/test_support.*`). Not public API.

The plugin is plain GDScript, so using the API never requires a .NET build of Godot. See [Architecture Overview](ARCHITECTURE.md).

## `GdUnit4Coverage` singleton

### Public, wrapped by `GdUnit4CoverageApi`

`get_version`, `reset`, `get_summary`, `get_script_coverage`, `export_lcov`, `export_lcov_merged`, `load_lcov`

While tracking is armed, `get_summary`, `get_script_coverage` and the exports read the hits recorded so far; elsewhere the collector holds no hits.

### Session lifecycle, called by `GdUnit4CoverageTestSessionHook.gd`

Not part of `GdUnit4CoverageApi`; the hook calls the singleton directly.

- `hook_startup() -> Dictionary` — outside a coverage run returns at once (`active` false, empty `message`).
  In a coverage run it consumes the session mode and reports the tracking armed when the extension loaded (or applies the filters and arms now,
  when not armed yet). Returns `{"active": bool, "partial": bool, "message": String}`.
- `was_started_for_coverage() -> bool` (static) — whether a coverage command started this process (user argument `-- --gdunit4-coverage`).
- `hook_shutdown() -> Dictionary` — reads the recorded hits, disarms tracking, exports or merges the LCOV report.
  Returns `{"success": bool, "partial": bool, "message": String, "error": String}`.
- `is_armed() -> bool` — whether in-process tracking is armed.
- `is_armed_at_engine_start() -> bool` — whether the current tracking was armed when the extension loaded,
  before any script ran (only in a run started with `-- --gdunit4-coverage`).
- `has_gdcov_line_hook() -> bool` — whether this Godot binary can record coverage: an active `EngineDebugger` and the gdcov line hook available.

Arming, collecting and disarming are private to the singleton.

## `GdUnit4CoverageTestSupport`

Internal, for this project's own test suites; built into the debug library only.
A `RefCounted` with a private collector, so tests never touch the singleton that records the running session.

- Collector: `set_include_filters`, `set_exclude_filters`, `register_script`, `record_line`, `reset`, `get_summary`, `export_lcov`, `export_lcov_merged`
- `register_source(script_path, source)` — registers a script from its source the way a session does (candidate lines, functions, branches)
- `find_tracked_scripts(dir)` — the scripts below `dir` that the filters track (skips `.gdignore` directories, nested projects,
  and follows each linked directory once)
- Static: `analyze_candidate_lines`, `analyze_continuation_starts`, `analyze_functions`,
  `analyze_branches` — the `GdScriptLineAnalyzer` results for a source string
- Static: `analyze_report_matches(source, report_lines)` — whether the report's `{ line: hits }` still fit the source (the gutter's outdated-report check)
- Static: `get_recorded_line_hits(script_path)` — `{ line: count }` recorded so far by the running session
- Static: `replay_line_hits(lines, events)` — replays `[[path, line], ...]` through the line recorder on a private table of the tracked `lines` (`{ path:
  PackedInt32Array }`)
- Static: `report_percent(covered, total)` — the report panel's percentage of a metric, negative for 0 of 0
- Static: `report_delta(before, after)` — the report panel's change text between two percentages
- Static: `default_exclude_paths()` — the default of `gdunit4_coverage/filter/exclude_paths`
- Static: `consume_session_mode()` — reads and deletes the one-shot session-mode file

## Project Settings

Registered by the editor plugin (defaults are always passed from C++ since defaults aren't persisted between sessions).
All settings live under **Project Settings → Gdunit4 Coverage** (enable *Advanced Settings* to see them), except the gdcov path and the manifest URL,
which are editor settings.

### Export

- `gdunit4_coverage/export/lcov_path` (String, default `user://coverage/coverage.lcov`) — LCOV report location; written by the session hook,
  read by the editor display

### Editor

- `gdunit4_coverage/editor/show_coverage_gutter` (bool, default `true`) — automatically display coverage after a test session

### Runner

Used by the editor coverage run commands — **Tools → "GdUnit4 Coverage:
Run Tests with Coverage"** (all tests) and the **"Run Tests with Coverage"** entries of the gdUnit4 inspector,
script editor and FileSystem dock context menus (Command Palette:
`GdUnit4/Run Inspector Tests with Coverage`, `GdUnit4/Run ScriptEditor Tests with Coverage`, `GdUnit4/Run FileSystem Tests with Coverage`).
All of them execute via the native `GdUnit4CoverageRunner`, which reproduces gdUnit4's editor test run on the gdcov runner out of process (the editor itself
cannot be a gdcov build) and streams events back over gdUnit4's TCP server.
Tests are discovered with gdUnit4's own `GdUnitTestDiscoverer` (using `gdunit4/settings/test/test_lookup_folder`), so there is no separate test-path setting.

- `gdunit4_coverage/runner/gdcov_path` (**editor setting**, String, file path, default empty) — the gdcov runner binary for the project's Godot minor.
  Required before the commands can run. "Setup Coverage Runner" installs gdcov into `<editor data folder>/gdunit4_coverage/gdcov/` and sets it.
  A value left in `project.godot` by an older version is moved here on the first editor start.
- `gdunit4_coverage/runner/manifest_url` (**editor setting**, String,
  default the `manifest.json` of the official gdUnit4-coverage release) — where "Setup Coverage Runner" looks up the gdcov download; must be an `https://` URL.
  A value left in `project.godot` by an older version is removed without being used.

### Filter

- `gdunit4_coverage/filter/include_paths` (PackedStringArray, default `[]`) — `res://` path prefixes to track; empty tracks everything not excluded.
  A prefix matches whole path segments: `res://src` matches `res://src/a.gd`, not `res://src_old/a.gd`
- `gdunit4_coverage/filter/exclude_paths` (PackedStringArray, default `["res://addons/",
  "res://<test lookup folder>/"]`) — `res://` path prefixes excluded from tracking, matched the same way.
  The second default entry is the gdUnit4 test folder (`gdunit4/settings/test/test_lookup_folder`,
  `test` unless changed); it is left out when that setting is empty

### Visualization

- `gdunit4_coverage/visualization/view_mode` (int enum, default `0` *Gutter Only*) — how coverage is displayed in the script editor:
  - `0` *Gutter Only* — colored stripe gutter left of the code
  - `1` *Gutter And Line Colors* — gutter plus full-line background tint (colors dimmed to 35% alpha)
  - `2` *Line Colors Only* — background tint only, no gutter
- `gdunit4_coverage/visualization/color_covered` (Color, default green `(0.36, 0.78, 0.36, 0.85)`) — fully covered lines
- `gdunit4_coverage/visualization/color_uncovered` (Color, default red `(0.86, 0.31, 0.31, 0.85)`) — never covered lines
- `gdunit4_coverage/visualization/color_partial` (Color, default yellow `(0.87, 0.69, 0.23, 0.85)`) — branch lines with at least one untaken arm
- `gdunit4_coverage/visualization/show_hit_counts` (bool, default `false`) — render per-line hit counts as text inside the gutter; the gutter widens to fit the
  largest count of the displayed script

Changing any visualization setting re-applies the display immediately (the plugin listens to `ProjectSettings.settings_changed`) — no editor restart or test
re-run needed. Tracking and filter settings take effect on the next test run.

## Data Structures

### `get_summary()` return shape

```text
{
    "lines_found": int,
    "lines_hit": int,
    "coverage_percent": float,
    "scripts": {
        "res://path/to/script.gd": { "lines_found": int, "lines_hit": int, "coverage_percent": float }
    }
}
```

### `get_script_coverage(path)` return shape

```text
{
    line_number: execution_count
}
```

### `load_lcov(path)` return shape (per script)

```text
{
    "lines":     { line_number: execution_count },
    "functions": { name: { "line": declaration_line, "calls": call_count } },
    "branches":  { branch_line: [taken_per_arm, ...] }
}
```
Execution counts are real per-line execution counts (see [gdcov Patched-Engine Coverage](../technical-design/PATCHED_ENGINE_COVERAGE.md)).

### LCOV Line Entry

```text
DA:line_number,execution_count
```
Function records (`FN`/`FNDA`/`FNF`/`FNH`) and branch records (`BRDA`/`BRF`/`BRH`) are emitted with counts derived from line hits: a function's call count is
its first body line, a branch arm's taken count is its arm target line (if/elif/else and match patterns; ternaries and loop conditions are not detected).

## Error Handling

- `export_lcov`/`export_lcov_merged` return a Godot `Error` value (`OK` on success,
  `ERR_UNAVAILABLE` when the extension isn't loaded); check it rather than assuming success.
- `load_lcov` returns an empty `Dictionary` when the file can't be read or the extension isn't loaded.
- All other `GdUnit4CoverageApi` methods are safe no-ops when the extension is unavailable — no exceptions are thrown.
- The test-session hook (`GdUnit4CoverageTestSessionHook.gd`) reports failures via `session.send_message(...)`, visible in gdUnit4's test output.

## Threading Considerations

All APIs are designed for use from the main thread. The gdcov runner counts hits in-process with atomic counters (GDScript may execute on worker threads); the
extension reads them once at session shutdown. Do not call the `GdUnit4CoverageApi` methods from worker threads.

## Memory Management

Coverage data is held in memory by the gdcov runner process of a coverage run and freed when that process ends; every run starts empty.
Memory usage grows with the number of tracked scripts and their lines.
`GdUnit4CoverageApi.reset()` clears the collected data of the running session, so calling it from a test discards the coverage recorded so far.
