# How It Works

## How It Works

A coverage run involves two Godot processes: the **editor**, where the
plugin lives and results get displayed, and the **gdcov runner**, a
separate process the editor spawns to actually execute your tests.
gdcov is a purpose-built Godot build that can record which lines your
tests execute as they run — a stock Godot binary can't do this, which
is why the runner needs to be [set up
separately](INSTALLATION.md#step-4-set-up-the-gdcov-runner).

```mermaid
sequenceDiagram
    participant Editor as Godot Editor<br/>(plugin + native extension loaded)
    participant Runner as gdcov runner
    participant GdUnit4 as gdUnit4 test session
    participant Hook as Coverage session hook
    participant Ext as Native coverage extension
    participant LCOV as LCOV report

    Note over Editor: Plugin loads once,<br/>when you enable it

    Editor->>Editor: "Run Tests with Coverage" triggered,<br/>gdUnit4 finds the tests to run
    Editor->>Runner: spawn with the selected tests
    Runner->>Ext: extension loads, starts recording
    Runner->>GdUnit4: run tests
    GdUnit4->>Hook: session start
    Hook->>Ext: report tracking state
    Note over Ext: Tests execute -<br/>each covered line gets recorded
    Runner-->>Editor: live test results
    GdUnit4->>Hook: session end
    Hook->>Ext: stop recording
    Ext->>LCOV: write report<br/>(a partial run merges into it)

    Runner-->>Editor: session closed
    Editor->>Runner: stop the runner
    Editor->>LCOV: read report
    Editor->>Editor: update script editor gutter +<br/>Coverage Report panel
```

- **Editor** — where you enable the plugin, trigger a coverage run, and
  view results (gutter coloring, the Coverage Report panel).
- **gdcov runner** — spawned per run, executes your gdUnit4 test suite
  and records coverage as it goes.
- **Coverage session hook** —
  `addons/gdunit4_coverage/GdUnit4CoverageTestSessionHook.gd`. gdUnit4
  calls it automatically at the start and end of every test session;
  at the end it tells the extension to stop recording and write the
  report. Recording itself starts earlier, when the extension loads in
  the runner, so code that runs before the first test is measured too.
  Registered automatically when you enable the plugin — nothing to
  configure.
- **Native coverage extension** — the GDExtension behind
  `GdUnit4CoverageApi`. It is loaded by the editor and by the runner:
  inside the runner it counts the executed lines and writes the LCOV
  report, in the editor it starts the runner and shows the results.
- **LCOV report** — the single artifact that connects the two
  processes. The editor reads it back once the session closes to
  render the gutter and report panel.

See [Usage Guide](USAGE.md) for how to trigger a run, and
[Troubleshooting](TROUBLESHOOTING.md) if a run isn't producing data.
Contributors find the components in the
[architecture overview](technical-design/ARCHITECTURE.md).

## What Is gdcov?

gdcov is Godot Engine itself, built from the official Godot source, with
one small change: it extends Godot's own built-in debugger to record which
line of your code just ran. That's the entire modification.

> **Disclaimer:** gdcov collects no information about you or your project,
> and makes no network connection to anywhere outside your own machine. The
> one network connection it does open is local-only (`127.0.0.1`), between
> gdcov and the Godot editor — that's gdUnit4's own existing
> test-communication channel, not something this plugin added.

gdcov isn't currently code-signed, and as a small, purpose-built tool it
will never be as widely recognized to a security vendor as Godot's own
official download — the first time it runs on a machine, antivirus or
internet-security software may treat it as unrecognized and react to it.
See [Coverage Window Opens, Then Hangs
Forever](TROUBLESHOOTING.md#coverage-window-opens-then-hangs-forever) if
that happens to you.
