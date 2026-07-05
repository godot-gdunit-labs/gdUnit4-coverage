# Documentation

## User guide

- [Installation](INSTALLATION.md) — requirements and setup, including the gdcov runner
- [Usage](USAGE.md) — running coverage, reading the gutter and the report panel, exporting LCOV
- [API reference](API.md) — the `GdUnit4CoverageApi` GDScript API and the settings
- [Examples](EXAMPLES.md) — common workflows, including CI
- [Troubleshooting](TROUBLESHOOTING.md) — common issues and their solutions
- [How It Works](HOW_IT_WORKS.md) — how it works and what gdcov is

## [contributing/](contributing/) — Contributing

Conventions for branches, commits, pull requests, GDScript and documentation. Start with [CONTRIBUTING](../CONTRIBUTING.md). AI coding agents start from [AGENTS.md](../AGENTS.md).

- [Git workflow](contributing/git-workflow.md), [GDScript style](contributing/gdscript-style.md), [documentation style](contributing/documentation-style.md)

## [development/](development/) — Development

Setting up, building and testing the project.

- [Build and setup](development/BUILD.md) — toolchain, `godot-cpp`, building the extension
- [Development guide](development/DEVELOPMENT.md) — code style and workflow details
- [Testing and troubleshooting](development/TESTING.md) — unit tests, coverage runs, the editor end-to-end test
- [Project structure](development/PROJECT_STRUCTURE.md) — directory layout and external dependencies

## [technical-design/](technical-design/) — Technical design

How the extension is built, at component level.

- [Architecture overview](technical-design/ARCHITECTURE.md) — components, data flow and line analysis
- [gdcov patched-engine coverage](technical-design/PATCHED_ENGINE_COVERAGE.md) — the coverage mechanism
- [gdUnit4 integration](technical-design/INTEGRATION.md) — the connection point and test session lifecycle
- [Native API](technical-design/NATIVE_API.md) — the native singleton, project settings and data structures
- [Editor gutter](technical-design/EDITOR_GUTTER.md) and [coverage report panel](technical-design/COVERAGE_REPORT_PANEL.md) — the editor features
