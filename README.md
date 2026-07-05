# GdUnit4 Coverage

## Code Coverage for GDScript

**GdUnit4 Coverage** tracks exactly what your
[gdUnit4](https://github.com/godot-gdunit-labs/gdUnit4) tests execute in your
**GDScript** code. Use it to verify your tests actually exercise the logic
they claim to, before untested paths ship as bugs.

<p align="center">
  <img
    src="assets/coverage-run.gif"
    alt="A coverage run in the Godot editor: the gdUnit4 inspector fills
      with passing tests while the Coverage Report panel shows the run
      progress, then the script editor gutter colors each line by its
      coverage and the panel shows the new overall, line, branch and
      function coverage"
    width="100%"
  />
</p>

## Features

- Line, function, and branch coverage, with real execution counts
- Coverage gutter and line coloring right in the script editor
- Coverage report panel with a summary and per-file breakdown
- LCOV export for CI integration
- Filters to exclude tests and addon code from your coverage
- Partial runs merge into the existing report line by line
- Fully configurable — thresholds, filters, and runner behavior all
  adjustable in project settings
- Recorded in-process by **gdcov**, a patched Godot engine build — no
  bytecode instrumentation, no debugger round trips
- gdcov runner downloads automatically for your Godot version

## Requirements

- **Godot Engine:** 4.7 or later, including release candidates — the gdcov
  runner must match your project's Godot **minor** version exactly
- **gdUnit4:** v6.2.3 or later, installed in your project

### Supported Godot versions

gdcov is published for the latest stable release of every Godot minor since
4.7, and for the latest release candidate of a minor without a stable release
yet. **Setup Coverage Runner** downloads the build of your exact version, or
else the newest build of the same minor.

| Godot minor | gdcov build    | Used for                               |
| ----------- | -------------- | -------------------------------------- |
| 4.7         | `4.7.2-stable` | Godot 4.7, 4.7.1, 4.7.2                |
| 4.8         | `4.8-rc1`      | Godot 4.8 betas and release candidates |

### Supported platforms

| Platform                    | Extension | gdcov runner |
| --------------------------- | --------- | ------------ |
| Linux arm64                 | no        | no           |
| Linux x86_64                | yes       | yes          |
| macOS Apple Silicon (arm64) | yes       | yes          |
| macOS Intel (x86_64)        | yes       | yes          |
| Windows arm64               | no        | no           |
| Windows x86_64              | yes       | yes          |

## Documentation

- **[Installation & Setup](docs/INSTALLATION.md)** — Step-by-step guide
- **[Usage Guide](docs/USAGE.md)** — Running coverage, reading the gutter
  and report panel
- **[API Reference](docs/API.md)** — `GdUnit4CoverageApi` GDScript API
- **[Examples](docs/EXAMPLES.md)** — Common workflows, including CI/CD
- **[Troubleshooting](docs/TROUBLESHOOTING.md)** — Common issues &
  solutions
- **[How It Works](docs/HOW_IT_WORKS.md)** — Editor vs. gdcov runner,
  what gdcov is

Building from source, the technical design, and contribution guidelines
are listed in the [documentation index](docs/README.md) and in
[CONTRIBUTING](CONTRIBUTING.md).

## Support

<p align="center">
  <a href="https://www.patreon.com/cw/GodotGdUnitLabs">
    <img
      src="assets/patreon-banner.svg"
      alt="Stay Connected &amp; Updated — Follow on Patreon"
      width="100%"
    />
  </a>
</p>
<p align="center">
  <a href="https://discord.gg/rdq36JwuaJ">
    <img
      src="assets/discord-banner.svg"
      alt="Join the Discord — Chat with the team and other users, get help,
        and follow along live. Join Discord"
      width="100%"
    />
  </a>
</p>

- **Report Bugs:**
  [Issues](https://github.com/godot-gdunit-labs/gdUnit4-coverage/issues)
- **Ask Questions:**
  [Discussions](https://github.com/godot-gdunit-labs/gdUnit4-coverage/discussions)
- **Learn More:** See [docs/](docs/)

## License

gdUnit4 Coverage — the GDScript plugin, the native GDExtension and the
gdcov engine patch — is licensed under the [MIT License](LICENSE).

The gdcov runner is a patched build of
[Godot Engine](https://godotengine.org/), © Godot Engine contributors,
MIT-licensed. See [THIRD_PARTY_NOTICES](THIRD_PARTY_NOTICES.md) for all
third-party components.

## Status

**Version:** 1.0.0
