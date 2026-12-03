# Usage Examples

## Example 1: Basic Coverage Run

```gdscript
# tests/calculator_test.gd
extends GdUnitTestSuite


func test_calculator_add() -> void:
    var calc := Calculator.new()
    assert_that(calc.add(2, 3)).is_equal(5)


func test_calculator_subtract() -> void:
    var calc := Calculator.new()
    assert_that(calc.subtract(5, 3)).is_equal(2)
```

**What happens:**

1. Trigger a coverage run — e.g. **Project → Tools → GdUnit4 Coverage:
   Run Tests with Coverage**
2. gdcov spawns, runs the suite, and records which lines in
   `Calculator` executed
3. When the session closes, the gutter shows green (executed) / red
   (not executed) lines, and the LCOV report is written automatically

## Example 2: Reading a Coverage Summary

Coverage data lives in the gdcov process of a coverage run, so read the
summary from a test suite while the run is in progress. It includes the
lines executed so far:

```gdscript
func after() -> void:
    var summary := GdUnit4CoverageApi.get_summary()
    print("Coverage so far: %d/%d lines (%.1f%%)" % [
        summary.get("lines_hit", 0),
        summary.get("lines_found", 0),
        summary.get("coverage_percent", 0.0),
    ])
```

Outside a coverage run, for example in the editor, the summary is
empty: read the exported report with `GdUnit4CoverageApi.load_lcov()`.

## Example 3: Manual LCOV Export

The report is written automatically at the end of a coverage run. To
write an extra copy of the session's data, e.g. from a test suite:

```gdscript
func after() -> void:
    var err := GdUnit4CoverageApi.export_lcov("user://coverage/extra.lcov")
    if err != OK:
        push_error("LCOV export failed: %s" % error_string(err))
```

Merging into an existing report instead of overwriting it:

```gdscript
GdUnit4CoverageApi.export_lcov_merged("user://coverage/extra.lcov")
```

## Example 4: Filter Coverage by Path

Only track coverage for specific directories, in **Project Settings →
Gdunit4 Coverage → Filter** or directly in `project.godot`:

```ini
[gdunit4_coverage]

filter/include_paths=PackedStringArray("res://src/")
filter/exclude_paths=PackedStringArray("res://addons/gdUnit4/", "res://addons/third_party_addon/", "res://examples/")
```

Useful for focusing reports on core logic you actually maintain.

## Example 5: GitHub Actions CI/CD Integration

There's no dedicated GitHub Marketplace action for gdUnit4-coverage
yet — set it up as its own workflow steps, the way the example below
does. A dedicated action to simplify this is planned for the future.

Coverage needs the **gdcov** runner, not stock Godot — a plain Godot
binary records no coverage at all. gdcov also imports the project, so no
stock Godot editor is needed. Test runs can't take `--headless` (gdUnit4
refuses it); on Linux CI they run under `xvfb` instead. End the
command with `-- --gdunit4-coverage`: it marks the run as a coverage
run, without it gdcov records no coverage.

A complete, working workflow is right here in this repo:
[`.github/workflows/coverage.yml`](../.github/workflows/coverage.yml).
It runs the published plugin against this repo's own `demo/` project, so
it's kept in sync automatically instead of drifting like a copy pasted
into this doc would. Copy it into your project's `.github/workflows/` and
adjust:

- The triggers: drop the `paths` filter and add `pull_request:` so every
  change to your project is measured
- `--path demo` → `--path .` (or wherever your project lives) in the
  import and test-run steps
- The `Locate LCOV tracefile` step's `gdUnit4-coverage-demo` path
  segment → your own project's `config/name` (from `project.godot`);
  see [Troubleshooting](TROUBLESHOOTING.md#cant-find-the-lcov-file) for
  the platform-specific `user://` paths

## Example 6: Generate an HTML Report

External tools can turn the LCOV tracefile into a browsable report:

```bash
genhtml coverage.lcov -o htmlcov/
```

## Common Patterns

### Track Only Game Logic

```ini
[gdunit4_coverage]

filter/include_paths=PackedStringArray("res://src/game/")
filter/exclude_paths=PackedStringArray("res://src/ui/", "res://src/audio/")
```

## Tips & Tricks

✅ **Best Practices:**

- Use the filter project settings to keep coverage scoped to code you
  actually maintain
- Set a minimum coverage threshold for CI/CD

❌ **Avoid:**

- Chasing 100% coverage (diminishing returns)
- Testing internal implementation details
- Using coverage as the only quality metric

See [Troubleshooting](TROUBLESHOOTING.md) for common issues and solutions.
