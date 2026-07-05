# Architecture Overview

This page describes the components of gdUnit4-Coverage for contributors. The user-level
picture (what runs where, what gdcov is) is in [How It Works](../HOW_IT_WORKS.md).

## Components

gdUnit4-Coverage has two parts:

- **The C++ GDExtension** (`src/`) holds all logic: line analysis, hit recording, LCOV
  export and parsing, and the editor features.
- **A thin GDScript plugin** (`addons/gdunit4_coverage/`) enables the extension in the
  editor, registers the gdUnit4 session hook and wraps the public API. It is plain
  GDScript, so the plugin never needs a .NET build of Godot.

| Layer            | Files                                                                                                | Role                                                                                                                           |
| ---------------- | ---------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| Line analysis    | `src/coverage/line_analyzer.*`                                                                       | Finds the executable lines, functions and branches of a script                                                                 |
| Recording        | `src/integration/line_hit_recorder.*`                                                                | Counts executed lines through the gdcov line hook                                                                              |
| Session          | `src/integration/coverage_singleton.*`, `script_scanner.*`                                           | The `GdUnit4Coverage` singleton: arms tracking when the extension loads in a coverage run, collects and exports at session end |
| Data and reports | `src/coverage/collector.*`, `reporter.*`, `lcov_parser.*`                                            | Per-script line data, LCOV export, merge of partial runs, LCOV parsing                                                         |
| Editor runs      | `src/integration/coverage_runner.*`, `src/editor/coverage_commands.*`                                | Spawns gdcov for a test selection and drives the commands and menus                                                            |
| Editor display   | `src/editor/coverage_editor_integration.*`, `coverage_script_decorator.*`, `coverage_report_panel.*` | Loads the report after a session, draws gutter and line colors, shows the report panel                                         |
| Runner setup     | `src/editor/coverage_runner_downloader.*`, `gdcov_runner_setting.*`                                  | Downloads gdcov into the editor data folder and stores its path as an editor setting                                           |
| Plugin           | `addons/gdunit4_coverage/*.gd`                                                                       | `plugin.gd`, `GdUnit4CoverageTestSessionHook.gd`, the `GdUnit4CoverageApi` wrapper                                             |
| Test support     | `src/integration/test_support.*`                                                                     | `GdUnit4CoverageTestSupport`: entry points for this project's own tests, not public API                                        |

## Data Flow

Two Godot processes take part in a coverage run: the **editor**, where the plugin shows
the results, and the **gdcov runner**, which the editor spawns to execute the tests. Both
load the same extension library. Only a runner started by a coverage command (user
argument `-- --gdunit4-coverage`) arms tracking; every other process, including plain and
debug test runs, runs no coverage code. The session hook is registered with gdUnit4 for
every session, but returns at once without the argument. The runner arms when the
extension loads: Godot activates the debugger before it initializes the extensions, and
scripts only start after that. So the code gdUnit4 runs before its session hooks start
(member initializers of its runner objects, static variable initializers of scripts loaded
early) is recorded too.

```mermaid
sequenceDiagram
    participant Editor as Godot Editor<br/>(plugin.gd + GdUnit4CoverageEditorIntegration)
    participant Runner as gdcov runner process
    participant GdUnit4 as gdUnit4 test session
    participant Hook as GdUnit4CoverageTestSessionHook.gd
    participant Ext as GdUnit4Coverage singleton<br/>(GDExtension)
    participant Engine as Patched engine<br/>(coverage line hook)
    participant LCOV as LCOV tracefile<br/>(user://coverage/coverage.lcov)

    Editor->>Editor: discover tests (GdUnitTestDiscoverer),<br/>save runner config + session mode file
    Editor->>Runner: spawn (--no-window --log-file ... -d --ignore-error-breaks ... -- --gdunit4-coverage)
    Runner->>Ext: load extension, arm_at_engine_start()
    Ext->>Engine: install the line hook
    Runner->>GdUnit4: run the tests of the runner config
    GdUnit4->>Hook: startup(session)
    Hook->>Ext: hook_startup() (consumes the session mode file)
    Note over Engine: each executed line<br/>calls the hook in-process
    Runner-->>Editor: test events (gdUnit4 TCP server):<br/>inspector, report panel run banner
    GdUnit4->>Hook: shutdown(session)
    Hook->>Ext: hook_shutdown()
    Ext->>Engine: collect hits, remove the hook
    Ext->>LCOV: write or merge report (touched-scripts list before, export stamp after)
    Runner-->>Editor: SESSION_CLOSE (gdUnit4 TCP server)
    Editor->>Runner: terminate after a 0.5 s grace period
    Editor->>LCOV: read report once the runner has exited
    Editor->>Editor: gutter, line colors, report panel
```

Live test results stream from the runner to the gdUnit4 inspector over the same TCP
server for the whole run, independent of coverage. The runner does not quit by itself:
like gdUnit4's own session command, the editor terminates it shortly after
`SESSION_CLOSE`. For a session the editor did not spawn (a plain gdUnit4 run with the
session hook), the editor detects a new report by the export stamp
(`user://coverage/last_export.stamp`) instead.

The recording mechanism, its activation and its performance are described in
[gdcov Patched-Engine Coverage](PATCHED_ENGINE_COVERAGE.md).

## Line Analysis

The VM reports executed lines, but not which lines could have run. That set comes from
`GdScriptLineAnalyzer`, a text heuristic over the script source. A GDExtension has no
access to Godot's GDScript parser, so the analyzer reads the source line by line, with LF
and CRLF line endings alike. Every
rule is checked against what gdcov really reports in `tests/line_hit_recorder_test.gd`;
the text heuristic stays the weak spot, a construct it misjudges shows up as a wrong `DA` record.

**Candidate lines** (the LCOV `DA` records) are all statement lines, except:

- continuation lines of a multiline statement (open brackets, trailing backslash,
  triple-quoted strings): the VM reports a statement on its first line only. The body
  of a multiline lambda inside brackets (`button.pressed.connect(func():` with the body
  on the next lines) is the exception: the VM reports each body statement on its own
  line, so those lines are candidates,
- `func` signatures (also those spread over several lines), `else:` and property accessor
  headers (`get:`, `set(value):`), which never fire. With a body on the same line
  (`func f(): return 1`, `else: return 0`, `get: return x`) the line does fire and is a
  candidate,
- declarations resolved at compile time: `extends`, `class_name`, `class`, `signal`,
  `enum`, `const`, and standalone annotations.

Local variables are candidates also without a value. Member variables without a value are
candidates only with a type other than `Variant`: the compiler then emits the default value
on that line, while `var x` and `var x: Variant` produce no code and never fire. Leading annotations are
skipped before a line is judged, so `@export var x` is a candidate and
`@abstract func f()` is not.

**Functions** (`FN`/`FNDA`): every `func` and `static func` with a body. The call count is
the hit count of the first body line, or of the declaration line for an inline body.
Abstract functions are left out. Functions of inner classes are qualified with the class
names (`Inner.run`, `Outer.Inner.run`); a name that still repeats gets its declaration
line appended (`run@12`).

**Branches** (`BRDA`) are derived from line hits:

- `if`/`elif`: the true arm is the first body line; the false arm is the next `elif`, the
  `else` body, or an implicit fall-through (target 0, counted as branch hits minus true
  hits).
- `match`: one arm per pattern, counted by the pattern's first body line.
- An `if` with its body on the condition line, and a `match` pattern with its body on the
  pattern line, cannot be measured from line hits: the line fires whether the arm is
  taken or not. Such an `if` is not reported, such a pattern arm is left out; the other arms
  keep their pattern number as `BRDA` arm number. Measuring them would need jump events
  from the engine.

## Editor Side

`GdUnit4CoverageEditorIntegration` is hosted by `plugin.gd`. It registers the project
settings, wires up the commands, the gdcov setup prompt and the report panel, and listens
for gdUnit4's `SESSION_CLOSE` to reload the report. Drawing is delegated to
`GdUnit4CoverageScriptDecorator`. Details: [Editor gutter](EDITOR_GUTTER.md) and
[Coverage report panel](COVERAGE_REPORT_PANEL.md).

The gdcov path is an editor setting (`gdunit4_coverage/runner/gdcov_path`), not a project
setting, because the binary depends on the machine and its OS. "Setup Coverage Runner"
installs gdcov into `<editor data folder>/gdunit4_coverage/gdcov/`, shared by all
projects. A path left in `project.godot` by an older version is moved to the editor
settings on the first start. The download source (`gdunit4_coverage/runner/manifest_url`)
is an editor setting for the same reason: it decides which program the editor installs
and runs, so a project file must not set it. A value left in `project.godot` is removed
without being used.

The report addresses lines by number. Before the gutter colors a script,
`GdScriptLineAnalyzer::matches_report_lines` compares the script's current candidate
lines with the report's `DA` lines; when they differ, the script changed since the run and
its coverage is not shown.

## Known Constraints

- Coverage covers GDScript only.
- Coverage runs need the gdcov runner that matches the project's Godot minor. Every minor
  since Godot 4.7 is supported, including its release candidates.
- Branch arms with a body on the same line are not measured (see above).
