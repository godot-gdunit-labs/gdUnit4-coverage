# Contributing to gdUnit4 Coverage

Thank you for considering a contribution! Bug reports, fixes, features, documentation and feedback are all welcome.

## Reporting bugs and requesting features

Use GitHub's issue tracker: [open a new issue](https://github.com/godot-gdunit-labs/gdUnit4-coverage/issues/new/choose) and pick the matching template.
For bugs, include the steps to reproduce, your environment (Godot, gdUnit4 and plugin versions, operating system) and sample code if possible.
Questions and ideas are welcome in [Discussions](https://github.com/godot-gdunit-labs/gdUnit4-coverage/discussions).

## Making a change

All changes go through pull requests, following [GitHub Flow](https://docs.github.com/en/get-started/quickstart/github-flow).

1. Pick an open issue, or open one first so the change can be discussed.
2. Fork the repository and create a branch from `main`, named after the issue ID (for example `GD-42`).
3. Make the change, with tests (see below).
4. Update the documentation under `docs/` if behavior changes.
5. Open a pull request with `## Why` and `## What` sections that links the issue, and make sure CI passes.

The full conventions for branches, titles, commit messages and pull request descriptions are in [Git workflow](docs/contributing/git-workflow.md).

## Project overview

| Path                       | Content                                                                                   |
| -------------------------- | ----------------------------------------------------------------------------------------- |
| `src/`                     | The native GDExtension in C++: coverage core, `gdcov` runner integration, editor features |
| `addons/gdunit4_coverage/` | The GDScript plugin                                                                       |
| `engine-patch/`            | The `gdcov` engine patch and its build scripts                                            |
| `tests/`                   | gdUnit4 test suites of the plugin and extension                                           |
| `demo/`                    | A minimal standalone project, used by the example CI workflow                             |
| `docs/`                    | User, contributor and design documentation                                                |

Start with the [architecture](docs/technical-design/ARCHITECTURE.md) and the [gdcov coverage design](docs/technical-design/PATCHED_ENGINE_COVERAGE.md).

## Building and testing

- **Build:** the extension is built with `scons` against `godot-cpp`. The [build guide](docs/development/BUILD.md) covers the toolchain for each platform.
  Every Godot minor since 4.7 is supported, including release candidates; a standard (non-.NET) build is enough.
- **Test:** every change needs tests. C++ changes get GDScript tests in `tests/`, and plugin changes must keep the existing tests passing.
  The [testing guide](docs/development/TESTING.md) explains the unit tests, the coverage run on the `gdcov` runner and the editor end-to-end test.
- **The `gdcov` runner:** only needed to run tests with coverage. Download it with the "Setup Coverage Runner" command in the editor,
  or build it yourself from `engine-patch/`.

## Coding style

- **GDScript:** [GDScript style](docs/contributing/gdscript-style.md), checked with [`gdstyle` 0.5.0](https://github.com/atelico/gdstyle/releases/tag/v0.5.0),
  configured by `gdstyle.toml`.
- **C++:** formatted with `clang-format` using the repository's `.clang-format`, using the GDExtension API through `godot-cpp`.
- **Documentation:** [documentation style](docs/contributing/documentation-style.md).

CI enforces the linters, `gdstyle` through the organization formatting checks on every pull request:

```bash
gdstyle check --max-warnings 0 $(git ls-files '*.gd' ':!:**/resources/**')
gdstyle fmt --check $(git ls-files '*.gd' ':!:**/resources/**')
find src -name '*.cpp' -o -name '*.h' | xargs clang-format --dry-run --Werror
```

## AI usage

The use of AI tools is permitted, but you remain fully responsible for your contributions. Never submit code you do not understand yourself.
Instructions for AI coding agents are in [AGENTS.md](AGENTS.md).

## License

By contributing, you agree that your contributions are licensed under the [MIT License](LICENSE) that covers the project.
