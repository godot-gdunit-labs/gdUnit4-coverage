# Integration with gdUnit4

## Connection Point

The coverage plugin integrates with gdUnit4 through the **test session hook** system:

```text
addons/gdunit4_coverage/GdUnit4CoverageTestSessionHook.gd
```

**Why a session hook:** gdUnit4 has no other extension point that fires
inside the test runner process itself, before the first test and after
the last. Coverage needs exactly that - arm in-process line tracking
before anything runs, then collect the recorded hits and export the
LCOV report after everything has (see [Session Flow](#session-flow)
below). Without this hook, nothing would ever call `hook_shutdown()`:
the hits would be recorded but never collected or exported. Not a
leftover - deleting it silently stops coverage reports, editor and CI
runs alike.

The hook is registered once by the addon (`plugin.gd`) into the `gdunit4/hooks/session_hooks` project setting and is instantiated by gdUnit4's
`GdUnitTestSessionHookService` **inside the test runner process** for every session (CLI and editor runs alike).

The hook is a thin GDScript shim (gdUnit4 requires session hooks to be GDScript classes inheriting `GdUnitTestSessionHook`); the implementation lives in the
native extension:

- `GdUnit4Coverage.has_gdcov_line_hook()` — can this binary record coverage?
- `GdUnit4Coverage.hook_startup()`
- `GdUnit4Coverage.hook_shutdown()`

Coverage records **in-process** inside the gdcov runner (a patched Godot — see [gdcov Patched-Engine Coverage](../technical-design/PATCHED_ENGINE_COVERAGE.md)).
There is no coverage server and no debugger round trips.

## Session Flow

```text
Runner process starts with -- --gdunit4-coverage
        ↓
Extension load (arm_at_engine_start) — gdcov line hook available?
        ↓ yes: apply filters, determine the tracked lines, install the line hook,
               before any project script runs
        ↓
Test session startup
        ↓
hook_startup() — started for coverage? (no → returns at once, normal test run)
                 gdcov line hook available? (no → "coverage inactive" message)
                 already armed → reports the tracked scripts and lines,
                 else arms now
        ↓
Tests execute — every executed line calls the hook, the extension counts it
        ↓
Test session shutdown
        ↓
hook_shutdown() — read the recorded hits into the collector,
                  remove the line hook,
                  export LCOV to gdunit4_coverage/export/lcov_path
                  (a partial run merges into the existing report)
        ↓
SESSION_CLOSE event → editor terminates the runner, then loads the LCOV report
                      and shows the coverage gutter and report panel
```

Arming at extension load also records the code that runs before the session hooks start,
such as member initializers of gdUnit4's runner objects and static initializers of scripts
loaded early. `hook_startup` arms only when tracking is not armed yet, for example in a
second session of the same process.

Capability detection is the safety guard: on a stock Godot binary the gdcov line hook is absent,
so nothing is armed — `hook_startup` reports coverage as inactive, `hook_shutdown` exports no recorded hits, and normal tests are unaffected.

## Editor Coverage Runs

The editor you work in is a stock Godot editor, not gdcov: gdcov is only ever started
as a separate test process. And gdUnit4's own **Run Tests** spawns its runner as
`OS.get_executable_path()` — the editor's *own* (stock) binary — so a normal editor run
can never record coverage.

The coverage commands therefore reproduce gdUnit4's editor test-run flow exactly, but
launch the gdcov binary instead. The commands live in the **native
extension** (`GdUnit4CoverageCommands`, owned by `GdUnit4CoverageEditorIntegration`) — they
deliberately do **not** touch `GdUnitCommandHandler`/`GdUnitBaseCommand` (the handler's
registry is a typed `Dictionary[String, GdUnitBaseCommand]` that cannot hold native
objects); instead they register their own **Command Palette** entries under the unchanged
`GdUnit4/<ID>` keys and track the session state via gdUnit4's `SESSION_START`/
`SESSION_CLOSE` events. All remaining gdUnit4 access goes through one validated
reflection layer `GdUnit4Reflection` (`src/editor/gdunit4_reflection.*`). The shared executor is the native
`GdUnit4CoverageRunner` (`src/integration/coverage_runner.*`) — the coverage counterpart of gdUnit4's
`GdUnitCommandTestSession`:

- **Tools → "GdUnit4 Coverage: Run Tests with Coverage"** — discovers **all** tests
  (`GdUnitTestDiscoverer.run()`, which also fills the inspector tree) and runs them
  (overall run).
- **"Run Tests with Coverage"** in the gdUnit4 inspector tree's context menu (Command
  Palette `GdUnit4/Run Inspector Tests with Coverage`) — runs the tests **selected in the
  inspector tree** (partial run).
- **"Run Tests with Coverage"** in the script editor and FileSystem dock context menus
  (native `EditorContextMenuPlugin`s; Command Palette
  `GdUnit4/Run ScriptEditor Tests with Coverage` / `GdUnit4/Run FileSystem Tests with Coverage`)
  — partial runs of the current test script or the selected files and folders.

The run mechanism (`GdUnit4CoverageRunner::execute`, mirroring `GdUnitCommandTestSession`'s
non-debug branch):

1. Saves a `GdUnitRunnerConfig` containing the test list (GDScript tests only, C# tests
   are skipped with a warning) **and the editor's TCP test-server port**
   (`Engine.get_meta("gdunit_server_port")`), writes the one-shot session-mode file
   (`user://coverage/session_mode.cfg`, partial or overall) and saves the open scripts.
2. Spawns the configured gdcov runner (editor setting `gdunit4_coverage/runner/gdcov_path`) on
   `GdUnitTestRunner.tscn` — the *same* runner scene gdUnit4 uses — with
   `--no-window --path <res://> --log-file <user://coverage/gdcov.log> -d --ignore-error-breaks
   ... -- --gdunit4-coverage`. The log file keeps the runner's own engine output, the only
   place to look when it fails before streaming any events. The
   extra flags activate in-process coverage (`-d`), keep gdUnit4's editor-only scripts from
   breaking on the local debugger (`--ignore-error-breaks`), and mark the process as a
   coverage run (`--gdunit4-coverage`, see
   [Activation](PATCHED_ENGINE_COVERAGE.md#activation)).
3. The spawned runner reads the config, **connects back to the editor's GdUnitServer over
   TCP, and streams its test events** — so the gdUnit4 inspector and console update live,
   exactly like a normal run. Coverage is recorded in-process by gdcov and the session hook
   exports the LCOV on shutdown.
4. The `SESSION_CLOSE` event, delivered over that same TCP channel, makes
   `GdUnit4CoverageRunner` terminate the spawned runner process — the runner does not quit
   by itself; in stock gdUnit4 the editor-side session command kills it, and the coverage
   run replicates that (`OS.kill` after the same 0.5 s grace period).
   `GdUnit4CoverageEditorIntegration` waits until the runner has exited, so the export is
   final, then loads the LCOV, shows the coverage gutter (see
   [EDITOR_GUTTER.md](EDITOR_GUTTER.md)) and refreshes the report panel.
5. **Tools → "GdUnit4 Coverage: Show Last Report"** re-displays the last LCOV at any time; normal gdUnit4 test
   runs (on the stock editor binary) are left untouched and simply record no coverage.

So the only difference from a stock gdUnit4 editor run is the runner binary and the two
activation flags — the TCP event channel, inspector, and console all work unchanged.

The whole pipeline is covered end to end by `tests/coverage_runner_test.gd`
(`test_execute_end_to_end`): it spawns the real gdcov runner against a real gdUnit4 TCP
server, verifies the streamed events, the exported LCOV and the runner termination.

## Configuration (Project Settings)

- `gdunit4_coverage/export/lcov_path` — LCOV target path (default `user://coverage/coverage.lcov`)
- `gdunit4_coverage/filter/include_paths` — `res://` prefixes to include (empty = all)
- `gdunit4_coverage/filter/exclude_paths` — `res://` prefixes to exclude (default `res://addons/` and the gdUnit4 test folder,
  `res://test/` unless `gdunit4/settings/test/test_lookup_folder` is changed)
- `gdunit4_coverage/editor/show_coverage_gutter` — auto display after session (default `true`)

## Error Handling

- gdUnit4 not installed → addon warns, editor integration stays dormant
- native extension not loaded → hook reports an error, tests still run
- not the gdcov runner (stock binary / no active debugger) → hook reports "coverage inactive", tests still run
- not started for coverage (no `--gdunit4-coverage` argument, e.g. gdUnit4's own **Run Tests**) → the hook does nothing

## Testing Integration

1. Run gdUnit4 tests with the gdcov binary as `GODOT_BIN` (`runcoverage.cmd` passes `-d` and `-- --gdunit4-coverage`) → LCOV in `user://coverage/coverage.lcov`
2. Editor: **Run Tests with Coverage** (with gdcov configured) → coverage summary in the console, gutter appears after the session
3. Against a stock binary → "Coverage tracking inactive: this Godot binary has no coverage support.
   Run the tests with the gdcov runner, an outdated gdcov is updated by "Setup Coverage Runner"."

## Related Files

- `docs/technical-design/ARCHITECTURE.md` — Overall system design
- `docs/technical-design/PATCHED_ENGINE_COVERAGE.md` — How line hits are recorded (gdcov)
- `docs/technical-design/EDITOR_GUTTER.md` — Display layer
- `docs/technical-design/NATIVE_API.md` — Public API methods
