# gdcov — Patched-Engine Coverage Runner

Coverage line hits are recorded **in-process** by a patched Godot engine, the **gdcov**
runner, which the extension detects at session start.

## Why an engine patch

An earlier prototype tracked coverage from *outside* the engine: it made the debugger stop
on every candidate line and let a debugger-peer server record each stop over the TCP
debugger protocol. On a reference project with 68 gdUnit4 tests (Godot 4.7, Windows) the
test execution took about 46 times as long as without coverage.

**Root cause:** every first execution of a line triggered a full debugger break: thread
suspension, `debug_enter` → `get_stack_dump` → `stack_dump` → `continue` over TCP, while
Godot's pause loop polled with 10 ms sleeps (`OS::delay_usec(10000)`). **This latency
floor is engine-imposed and cannot be fixed from a GDExtension**, because:

- `ScriptDebugger` is a concrete, non-virtual core class instantiated by
  `EngineDebugger::initialize()`, not substitutable.
- `ScriptDebugger::is_breakpoint()` is `_ALWAYS_INLINE_`, compiled into the GDScript VM
  (`modules/gdscript/gdscript_vm.cpp`), so there is no symbol to intercept.
- GDExtension only sees the ClassDB-bound `EngineDebugger` wrapper, nothing on the
  line-event path.

The only way below that floor is an in-engine hook. That is what gdcov is.

## Approach

Patch Godot at the existing line-event site so every executed GDScript line is handed
to a native hook of the extension, and ship the patched engine as a dedicated test-runner
binary — **gdcov**. The patch only adds that hook; recording, counting and reading the
hits all live in the extension.

### Engine patch

The GDScript VM already calls `ScriptDebugger::is_breakpoint()` for every executed line
while the debugger is active. The patch adds one atomic function pointer that this call
checks first:

```cpp
// core/debugger/script_debugger.h
typedef void (*CoverageLineHook)(const void *p_source, int32_t p_line);

_ALWAYS_INLINE_ bool is_breakpoint(int p_line, const StringName &p_source) const {
    const CoverageLineHook hook = coverage_line_hook.load(std::memory_order_acquire);
    if (unlikely(hook != nullptr)) {
        hook(p_source.data_unique_pointer(), p_line);   // record, never break
        return false;
    }
    // unchanged stock code
}
```

The hook is set through one GDExtension interface function,
`gdcov_set_coverage_line_hook`, registered next to the stock interface functions in
`core/extension/gdextension_interface.cpp`. Interface functions are only reachable from
native code through `get_proc_address`, so no script can install or replace the hook.
The patch also renames the Windows file description of the binary to gdcov. The complete
patch is `engine-patch/<major>.<minor>/gdcov-coverage-mode.patch` (published for trust and as the
artifact for a possible upstream PR).

Key properties:

- Without a hook the only added work per line is one relaxed atomic load.
- The extension marks no lines in the engine, so no engine state changes while scripts
  run.
- No TCP debugger protocol, no break round trips anywhere on the hot path.

### How the extension drives it

`LineHitRecorder` (`src/integration/line_hit_recorder.*`) probes
`gdcov_set_coverage_line_hook` once per process. On a stock Godot binary the function does
not exist, so `GdUnit4Coverage::has_gdcov_line_hook()` is false and coverage **cleanly
no-ops**.

The recorder keeps one table per session: per tracked script a line-indexed array of
atomic counters plus a mask of the tracked lines, keyed by the interned `StringName` data
of the script path. The table is immutable once published, so script threads read it
without locking and only touch the atomic counters. A thread-local cache remembers the
last looked-up script, so consecutive lines of the same script cost two pointer compares
instead of a hash lookup. Tables are only freed when the extension unloads, after the hook
is removed, so a thread that is still inside the hook never reads freed memory.

Every execution of a tracked line increments the line's counter atomically: real
per-line execution counts.

Session lifecycle (extension load, then `GdUnit4CoverageTestSessionHook.gd` → native
`hook_startup` / `hook_shutdown`):

1. **extension load / `arm_at_engine_start`** (only with `-- --gdunit4-coverage`) —
   collect tracked scripts (include/exclude filters), register their executable lines and
   start the recorder with them, which installs the hook. This happens before any script
   runs; `hook_startup` then only reports the armed session. Without the marker
   `hook_startup` returns at once and nothing is recorded.
2. **run** — tests execute; every executed line of a tracked script is counted
   in-process.
3. **shutdown / `hook_shutdown`** — read the recorded hits into the collector,
   stop the recorder (removes the hook) and export the LCOV report to the configured
   path.

### Activation

The VM line-event block is gated on `EngineDebugger::is_active()`, so the runner must
start with a debugger active. The activation — verified end-to-end with gdUnit4 — is two
**stock Godot flags**, no extra engine change needed:

```bash
gdcov --path . -s -d --ignore-error-breaks res://addons/gdUnit4/bin/GdUnitCmdTool.gd <args> -- --gdunit4-coverage
```

- **`-d`** initializes the debugger as `local://`, which creates the `ScriptDebugger` and
  makes `is_active()` true, so the VM calls the line hook. The hook never breaks, so the
  local debugger never prompts.
- **`--ignore-error-breaks`** keeps script errors from stopping the run. Any error the
  tests provoke would otherwise raise an *error* break, and `LocalDebugger::debug()`
  drops into an interactive `debug>` stdin prompt, so the run hangs. With this flag
  `LocalDebugger::debug()` returns immediately for error breaks (the errors still
  print). See `LocalDebugger::debug()` (`core/debugger/local_debugger.cpp`).
- **Not headless.** gdUnit4 refuses `--headless` ("Headless mode is not supported"), so
  the runner opens normally; `-d --ignore-error-breaks` still applies.
- **`-- --gdunit4-coverage`** marks the process as a coverage run. Coverage code runs only
  in a run started explicitly for coverage: with the marker, the extension arms tracking
  when it loads, before any script runs, so code gdUnit4 executes before its session hooks
  start is recorded too. Without the marker nothing of the coverage code runs: the
  extension checks for the marker at load and the session hook checks it again at session
  start, and both return at once. So plain and debug test runs ("Run Tests", "Debug
  Tests") are untouched, also on gdcov. The editor commands and `runcoverage.cmd` pass the
  marker; a CI command line must add it. Godot keeps arguments after `--` out of `OS.get_cmdline_args()`, so gdUnit4's
  argument parser never sees it.

`--remote-debug tcp://127.0.0.1:<port>` is **not** a working alternative: port `0` is
rejected outright, and a valid closed port tears the RemoteDebugger down on connect-refused,
leaving `is_active()` false (this is why gdUnit4's own refused-port trick runs tests but
records no coverage).

The CLI entry point is `runcoverage.cmd` (sets these flags); the editor integration
(`GdUnit4CoverageRunner::build_arguments()`, `src/integration/coverage_runner.cpp`) spawns its
own standalone gdcov process for editor-triggered runs and sets the same `-d
--ignore-error-breaks` flags directly, independent of gdUnit4's own test-session spawn. A
dedicated `--coverage` flag that activates the debugger with no frontend at all remains a
possible future cleanup, but is not required.

**Build target is `editor`.** The line-event path lives inside `#ifdef DEBUG_ENABLED`,
which editor builds have (release templates do not). The editor build is required
because gdUnit4 and test suites reference editor classes (`EditorInterface`,
`EditorSettings`, …): a `template_debug` build does not know them, those scripts fail
to compile and gdUnit4 aborts the whole run with exit code 105. gdcov still runs the
tests as a game process (`-s`, no `-e`), and editor builds always accept `--path` and
`-s`, so no `disable_path_overrides` flag is needed.

### Distribution model

- One runner build per supported Godot version and per platform (Windows / Linux /
  macOS). Supported are the latest stable release of every minor since **4.7** and the
  latest release candidate of a minor without a stable release yet (currently
  `4.7.2-stable` and `4.8-rc1`); beta and dev snapshots are not built. The runner
  minor **must** match the project's Godot minor (import cache and feature
  compatibility). The in-editor download picks the exact version of the running
  editor, else the newest stable build of its minor, else its newest release candidate.
- One engine patch per Godot minor in `engine-patch/<major>.<minor>/`, so a minor whose
  engine code moved gets its own patch without touching the others. A new minor starts
  as a copy of the previous patch, regenerated against its source.
- Release candidates are not tagged in `godotengine/godot`. The build looks up the
  source commit in the `godotengine/godot-builds` release of the same name and sets
  `GODOT_VERSION_STATUS` (e.g. `rc1`), so the runner reports the same version as the
  official build.
- Download on demand (like gdUnit4-action does for stock Godot); do not bundle binaries.
- Built via `.github/workflows/build-coverage-runner.yml`; the patch is applied to a
  clean `godotengine/godot` checkout of that version. See
  [`engine-patch/RUNNER_BUILD_TEST_WORKFLOW.md`](../../engine-patch/RUNNER_BUILD_TEST_WORKFLOW.md)
  for the build-and-verify loop.
- Godot's MIT license and copyright notice ship with every runner binary.

### Known limitations / risks

- **C# projects:** a non-Mono runner cannot load `.cs` scripts — mixed projects are
  unsupported initially; Mono runner builds are a possible later addition.
- **GDScript-only:** the hook site is the GDScript VM; C# coverage is a separate story.
- **macOS:** the runner (arm64, and x86_64 cross-compiled on the Apple Silicon CI
  runner and not run in CI) and the extension lib (universal) ship as release assets, but neither is code-signed or notarized (no
  Apple Developer account) - Gatekeeper may warn or refuse to run a binary
  downloaded outside the in-editor downloader flow.
- **Patch maintenance:** about 30 lines of code at two stable code sites, rebuilt on every
  upstream patch release.

## Cost per executed line

While the hook is installed, every executed GDScript line of the test process, tracked or
not, makes one indirect call into the extension: two pointer compares against the
thread-local cache (a hash lookup when the script changes), an array index and one relaxed
atomic increment for a tracked line. The line lookup a stock debug session
pays is skipped. `-d` adds the stock debugger work: a `line_poll()` per line, and the
compiler emits local variable tracking while a debugger is active. So the cost grows with the number of
executed lines.

## Possible upstream path

A coverage line callback in stock Godot would make the custom runner unnecessary. The
patch in `engine-patch/` is kept small so it can serve as the basis of such a proposal.
