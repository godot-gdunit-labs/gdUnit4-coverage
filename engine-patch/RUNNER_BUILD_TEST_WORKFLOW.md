# gdcov: Build & Test Workflow

Repeatable loop for patching Godot, building **gdcov** (godot-coverage — the
patched Godot editor build that records GDScript line hits in-process), and
verifying the binary works before any performance testing.

> Why a runbook: local MSVC on the dev box throws non-deterministic `C1001`
> internal-compiler crashes, so **CI is the build authority**. We patch, build on
> GitHub Actions, download the artifact, and test locally. This document is the
> loop to rerun whenever the patch changes.

## Scope (current iteration)

- **Platform:** Windows only.
- **Godot version:** `4.7.2-stable`.
- **Target:** `editor` (the line-event hook lives under `DEBUG_ENABLED`, and gdUnit4 and
  test suites need the editor classes, see `docs/technical-design/PATCHED_ENGINE_COVERAGE.md`).

The workflow is parameterized for the other platforms and every supported Godot
version (`-f platforms=...`, `-f godot_version=...`). Besides stable tags it takes
release candidates such as `4.8-rc1`: their source commit comes from the
`godotengine/godot-builds` release of the same name, and the build sets
`GODOT_VERSION_STATUS` to the candidate status. Locally,
`build_gdcov_local.ps1 -Source <checkout> -VersionStatus rc1` does the same for a
checkout of that commit. The patch comes from `engine-patch/<major>.<minor>/`, one per
Godot minor.

## Prerequisites

- Work on a dedicated branch (e.g. `feat/gdcov-runner-build-test`).
- `build-coverage-runner.yml` already exists on the **default branch** (`main`),
  so `workflow_dispatch` can be triggered against *any* branch with `--ref`, and
  it will use that branch's copy of both the workflow and the patch.
- `gh` authenticated; run all `gh` commands from the repo root.
- Local builds: Visual Studio 2026 (or its Build Tools) with the C++ workload,
  SCons 4.10.1+, and for Godot 4.8+ the Python module `zstandard`. The build scripts pick its newest MSVC toolset, like the CI
  image does, and print the toolset they use.
- Artifacts are downloaded to `./bin/` (git-ignored).

## The loop

### 1. Build via the GitHub workflow

Dispatch `build-coverage-runner.yml` for Windows / Godot 4.7 against the working
branch:

```bash
BR=$(git branch --show-current)
gh workflow run build-coverage-runner.yml --ref "$BR" \
  -f godot_version=4.7.2-stable -f platforms=windows
```

### 2. Windows-only, Godot 4.7

Enforced by the dispatch inputs above (`platforms=windows`,
`godot_version=4.7.2-stable`).

### 3. Apply the patch and build

The workflow checks out `godotengine/godot@4.7.2-stable`, applies
`engine-patch/4.7/gdcov-coverage-mode.patch`, and builds `target=editor`. Required
build flags live in the workflow (see **Known issues** for why each is needed).

### 4. Watch the run; on failure fix the patch, on success download

```bash
RID=$(gh run list --workflow=build-coverage-runner.yml --limit 1 --json databaseId -q '.[0].databaseId')
gh run watch "$RID" --exit-status --interval 30
```

- **Compile fails** → read the failing step, fix `engine-patch/…patch` (or the
  build flags), commit, push, and **go to step 1**.
- **Success** → download gdcov into `./bin/` (artifact contains `gdcov.exe`):

```bash
gh run download "$RID" -n gdcov-4.7.2-stable-windows-x86_64 -D ./bin
```

### 5. Smoke test — does the binary run at all on this Windows box?

```bash
./bin/gdcov-4.7.2-stable.exe --headless --version
```
Expect `4.7.2.stable.custom_build.<sha>`. If it crashes/DLL-errors, the binary is
bad for this environment → investigate before continuing.

### 6. Build the extension

`scons target=template_debug platform=windows arch=x86_64` in the repository root.
The patch only provides the line hook; recording lives in the extension, so the
binary is verified together with it.

### 7. Test that the patch works — run the test suite *with coverage*

```bash
./runcoverage.cmd --godot_binary <gdcov> -a res://tests/ -c
```
Expect `Coverage tracking armed: ...` and all tests passing. In particular
`tests/line_hit_recorder_test.gd` runs a tracked script on several threads
through the real hook and asserts that every executed line is counted exactly
and that never executed lines are not recorded. On a binary without the hook
that test is skipped and the run reports `Coverage tracking inactive`.

### 8. On execution failure, check Godot logs and fix

Godot writes to stdout/stderr and to the user log dir. Redirect to a file and
inspect:
```bash
./bin/gdcov-4.7.2-stable.exe --headless <args> > run.log 2>&1; cat run.log
```
Diagnose (activation, path override, threading, mutex, etc.), fix the patch,
commit.

### 9. New patch → start from step 1

Any change to `engine-patch/…patch` (or build flags) means a fresh build; return
to step 1.

## Verify the build cache is speeding up compiles

The whole point of the SCons `cache_path` + rolling `actions/cache` setup is to
avoid a full cold recompile on every run. **Don't assume it works — verify it**
from the CI run history (this is an agent/manual check, deliberately *not* baked
into the workflow). Do this whenever the build config changes, and spot-check
periodically.

A build is only meaningfully cached from the **second** run of a given
version+platform onward (the first seeds the cache). Compare a warm run to the
cold one:

```bash
# 1. Build-job durations across recent runs (cold vs warm).
gh run list --workflow=build-coverage-runner.yml --limit 5 \
  --json databaseId,conclusion,createdAt -q '.[] | "\(.databaseId) \(.conclusion) \(.createdAt)"'
gh run view <RID> --json jobs \
  -q '.jobs[] | "\(.name): \(.startedAt) -> \(.completedAt)"'

# 2. In the WARM run's log, confirm a cache was restored and objects reused.
JOB=$(gh run view <RID> --json jobs -q '.jobs[] | select(.name|contains("windows")) | .databaseId')
gh run view --log --job="$JOB" \
  | grep -iE "Cache restored from key|Cache Size|Retrieved .* from cache" | head
```

**Pass criteria:**

- The warm run logs `Cache restored from key: scons-windows-4.7.2-stable-…`
  (a restore-key hit), **and**
- the warm build job is **substantially faster** than the cold ~75 min (a warm
  build should be a small fraction of that; most objects come from cache).

**If a warm run is still ~full length:** caching regressed — check that
`cache_path` is honored (no deprecation fallback), `redirect_build_objects=no` is
present, the cache key/`restore-keys` still match, and `cache_limit` isn't
evicting the working set. Fix before relying on the loop for fast iteration.

## Loop limits & stop conditions

This loop **must be bounded** — a patch that never compiles, or a binary that
never passes the coverage tests, must not spin forever (CI minutes, wall
time). Enforce these limits:

- **Iteration budget: max 5 build attempts** per patch approach. Track the count
  (e.g. in the task list). On the 5th consecutive failure, **STOP** and reassess
  the approach rather than dispatching again — the hook site or activation model
  is probably wrong, not a typo.
- **No-progress guard.** If two consecutive iterations fail at the **same step
  with the same error**, STOP — re-dispatching won't help; change the approach.
- **Per-run timeouts (a hang counts as a failure, not a wait):**
  - CI build job: `timeout-minutes: 120` (in the workflow).
  - Any local/CI invocation of `gdcov` in tests: wrap in `timeout 60` so a
    non-terminating binary is killed and reported as failed. A run killed by
    `timeout` (exit 124) is a **FAIL**, never a pass.
- **On hitting any limit:** write the failing step + last error to the task list
  / a short note, and hand back to a human. Do not silently keep looping.

Rationale: the coverage mechanism deliberately never breaks, so a *correct*
build exits promptly. Anything that hangs or loops is a defect to fix, not to
retry.

### Agent execution policy

An AI agent driving this loop is itself bounded — each iteration costs ~1h of
wall time and billable CI minutes, so it must not run autonomously without
check-ins:

- **Check in after every iteration.** Report build result and, on failure, the
  exact step + error. Never chain a second dispatch silently.
- **Autonomous budget: 2 iterations.** The agent may dispatch → watch → test → fix
  → dispatch **once** without asking. Before a **3rd** dispatch it must **pause
  and get explicit human approval**, because repeated failure means the approach
  needs a human decision, not another build.
- **One build in flight at a time.** Do not dispatch a new run while a build for
  this workflow is still running.
- **Always confirm before dispatch** if the working tree has an un-reviewed
  patch change, or if the last run hit a `timeout`/limit.
- **Hard ceiling still applies:** never exceed the 5-attempt iteration budget
  above, even with approvals — reassess the design instead.

## Known issues to fold into the patch / build flags

Discovered while first bringing up the 4.7 Windows runner:

1. **Path overrides disabled in template builds** (RESOLVED by the editor target).
   Template builds default to `disable_path_overrides=yes`, which blocks **both**
   `--path` and CWD project loading. The `template_debug` runner needed
   `disable_path_overrides=no`; editor builds always allow path overrides.
2. **Activation via `-d` works** (RESOLVED). The coverage line-event path is
   gated on `EngineDebugger::is_active()`; launching with `-d` (LocalDebugger)
   activates it. The earlier "hang" was actually issue #1 (path overrides) — once
   the binary loads the project via `--path`, coverage runs record and exit
   cleanly (the line hook never breaks, so the LocalDebugger never prompts on
   stdin). A dedicated `--coverage` flag remains a *nice-to-have* (avoids
   pulling in the debugger frontend) but is **not required**.
3. **Headless stdout is buffered.** Output is lost when a run is killed. → Redirect
   the output to a file and read the gdUnit4 report.
4. **Local builds are no performance reference.** A local build with MSVC 14.44
   ran plain GDScript loops about 6x slower than the CI build (linker 14.51), with
   and without the patch; native engine calls were equally fast. Built with
   Visual Studio 2026 (MSVC 14.51 as in the CI image, and 14.52) the local build
   matches the CI build. → Build locally with Visual Studio 2026, and compare
   timings only between binaries from the same toolset.

## Reference

- Patch: `engine-patch/<major>.<minor>/gdcov-coverage-mode.patch`
- Workflow: `.github/workflows/build-coverage-runner.yml`
- Design: `docs/technical-design/PATCHED_ENGINE_COVERAGE.md`
- Runner verification (steps 5-7): `tests/line_hit_recorder_test.gd`, run through
  `runcoverage.cmd` as shown in step 7.
- gdUnit4 on gdcov: `GODOT_BIN=./bin/gdcov-4.7.2-stable.exe addons/gdUnit4/runtest.cmd -a res://tests/`
  runs the test pipeline headlessly (3/3 pass). On the former `template_debug`
  runner, gdUnit4 scripts using `EditorInterface` failed to compile, which broke the
  `GdUnitCopyLog.gd` post-step and aborted runs of such suites with exit code 105; the
  editor target fixes both.
