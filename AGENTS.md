# gdUnit4 Coverage

Code coverage for GDScript tests run with [gdUnit4](https://github.com/godot-gdunit-labs/gdUnit4).
This file is the entry point for AI coding agents and a quick reference for human contributors.

## What the project is

- A GDExtension written in C++ (`src/`) plus a thin GDScript plugin (`addons/gdunit4_coverage/`).
- Coverage is recorded in-process by **`gdcov`**, a Godot build with a small engine patch (`engine-patch/`). There is no bytecode instrumentation.
- The extension reads the recorded line hits when the test session ends and produces LCOV reports (line, function and branch records), a coverage report panel,
  and colored gutters in the script editor.
- Supported are the latest stable release of every Godot minor since 4.7 and the latest release candidate of a minor without a stable release yet (currently
  4.7.2 and 4.8-rc1); the extension is built against the 4.7 API. No C# and no .NET/Mono build of Godot are needed.
- Licensed under the MIT License, see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Repository layout

| Path                           | Content                                                                                            |
| ------------------------------ | -------------------------------------------------------------------------------------------------- |
| `src/`                         | C++ extension: coverage core, `gdcov` runner integration, editor features                          |
| `addons/gdunit4_coverage/`     | GDScript plugin and `.gdextension` manifest                                                        |
| `addons/gdunit4_coverage_e2e/` | Editor end-to-end test driver, only active in the E2E run                                          |
| `engine-patch/`                | The `gdcov` engine patch per Godot minor (`engine-patch/<major>.<minor>/`) and local build scripts |
| `tests/`                       | gdUnit4 test suites                                                                                |
| `scripts/`                     | Build, setup and install helpers                                                                   |
| `docs/`                        | Architecture, technical design, contributor and user documentation                                 |
| `.github/workflows/`           | CI, `gdcov` builds and the release pipeline                                                        |
| `.github/actions/`             | Composite actions shared by the workflows                                                          |
| `.github/ci-config.json`       | Supported Godot versions, the pinned godot-cpp release and the runners, read by every workflow     |

## Documentation

- [Architecture overview](docs/technical-design/ARCHITECTURE.md) and [project structure](docs/development/PROJECT_STRUCTURE.md)
- [gdcov patched-engine coverage](docs/technical-design/PATCHED_ENGINE_COVERAGE.md), the coverage mechanism
- [Build and setup](docs/development/BUILD.md)
- [Testing and troubleshooting](docs/development/TESTING.md)

## Commands

```bash
# Build the extension (godot-cpp checked out in .external/godot-cpp, see the build guide)
scons target=template_debug platform=windows arch=x86_64

# Run all tests with coverage; GODOT_BIN points at a gdcov runner binary
./runcoverage.cmd -a res://tests/ -c

# Editor end-to-end test; GODOT_EDITOR_BIN points at a stock Godot editor binary
./rune2e.cmd

# Lint: gdstyle runs in the organization formatting checks (check and format),
# clang-format in the CI lint job
gdstyle check --max-warnings 0 $(git ls-files '*.gd' ':!:**/resources/**')
gdstyle fmt --check $(git ls-files '*.gd' ':!:**/resources/**')
find src -name '*.cpp' -o -name '*.h' | xargs clang-format --dry-run --Werror
```

A running Godot editor locks the extension library, so close it before rebuilding.

## Ground rules

- **`gdcov` API is not in stock `godot-cpp`.** The extension looks it up at runtime; see [How the extension drives
  it](docs/technical-design/PATCHED_ENGINE_COVERAGE.md#how-the-extension-drives-it).
- **In-process `gdcov` recording only.** Never inject code into or modify compiled GDScript to measure coverage.
- **No C# in the plugin.** Logic belongs in the C++ extension; what must stay in the plugin is plain GDScript.
- **Verify with a real run.** Before calling a change done, run the tests, a `gdcov` coverage run, or the editor E2E test, and point at the result.
- **Every change is tested.** C++ changes get GDScript tests in `tests/`; plugin changes must keep the existing tests passing.
- **Stay in scope.** No unrequested refactors of adjacent code.

## Shared AI Harness Rules

The following rules are defined centrally in the AI harness and apply to all agent work in this repo:

- Security: `~/.agents/shared-rules/security.md`
- Bot conventions: `~/.agents/shared-rules/bot-conventions.md`
- Git branching: `~/.agents/shared-rules/git-branching.md`
- Commit style: `~/.agents/shared-rules/commit-style.md`
- PR style: `~/.agents/shared-rules/pr-style.md`
- Title style: `~/.agents/shared-rules/title-style.md`
- Body style: `~/.agents/shared-rules/body-style.md`
- GDScript style: `~/.agents/shared-rules/gdscript-style.md`
- Documentation style: `~/.agents/shared-rules/documentation-style.md`
- C++ style: `~/.agents/shared-rules/cpp-style.md`
- Godot API verification: `~/.agents/shared-rules/godot-api.md`
- Agent memory: `~/.agents/shared-rules/agent-memory-conventions.md`

## Project-specific conventions

- GDScript lint: [gdstyle](https://github.com/atelico/gdstyle) 0.5.0, configured by `gdstyle.toml` (the same configuration as gdUnit4).
  Key limits: line length 180, at most 11 function arguments, 1000 lines per file, 40 public methods per class.
  Install it with `cargo install gdstyle --version 0.5.0 --locked` or from the [release binaries](https://github.com/atelico/gdstyle/releases/tag/v0.5.0); if it
  is missing, stop and tell the user. Lint every changed GDScript file before calling the task done.
- C++ format check: `clang-format` 22.1.5 (`pip install clang-format==22.1.5`), the version CI pins.
- Human contributors without the harness find the same conventions in [CONTRIBUTING.md](CONTRIBUTING.md) and [docs/contributing/](docs/contributing/).
