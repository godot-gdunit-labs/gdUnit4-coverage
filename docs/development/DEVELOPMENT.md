# Development Guide

## Code Style

### C++ Code (GDExtension)

Follow Godot Engine conventions:

- `snake_case` for functions and variables
- `PascalCase` for classes
- Clear naming that documents intent
- Minimal comments; explain WHY, not WHAT
- Formatted with `clang-format` 22.1.5 and the repository's `.clang-format`

### GDScript Code (Plugin)

The plugin (`addons/gdunit4_coverage/`) is plain GDScript, no C#. The full rules are in
[GDScript style](../contributing/gdscript-style.md), checked with `gdstyle` 0.5.0:

- `snake_case` for functions and variables
- `PascalCase` for class names (`class_name`)
- `UPPER_SNAKE_CASE` for constants
- Static typing, with `:=` where the type is inferred
- Self-documenting code preferred

> Never add C# to the plugin. Logic belongs in the C++ extension; `GdUnit4CoverageApi.gd`
> is the public GDScript API surface, extend it in place.

### General

- Prefer readable code over clever code
- Avoid premature abstractions (three similar lines is okay)
- No comments for temporary workarounds unless necessary
- Keep methods focused on a single responsibility

## Testing Strategy

### Unit Tests

- **GDScript Plugin:** write unit tests in GDScript using gdUnit4 itself
- **C++ Extension:** write gdUnit4 tests in `tests/`, exercised through the API the
  extension exposes. Internals without a public API are reached through
  `GdUnit4CoverageTestSupport` (`src/integration/test_support.*`, debug library only).
  Tests that record coverage data use a private `GdUnit4CoverageTestSupport.new()`
  collector, never the `GdUnit4Coverage` singleton: the singleton collects the test
  session's own coverage
- Test individual components in isolation

### Integration Tests

- The coverage run on the `gdcov` runner exercises the whole recording and LCOV export
  path
- The editor end-to-end test (`rune2e.cmd`) runs the editor commands, the gutter and the
  report panel against a real `gdcov` run

The [testing guide](TESTING.md) explains how to run both.

### Test Organization

- One test suite per component in `tests/`, named `<component>_test.gd`
- Test functions are named `test_<behavior>`, for example
  `test_if_without_else_has_implicit_false_arm`

## Build & Compilation

### Development Environment

**Godot Installation:**

- Version: 4.7 stable, standard (non-.NET) build
- No C# support needed — the plugin is plain GDScript; a .NET build works too but isn't
  required
- The coverage runs need the `gdcov` runner, see [Build and setup](BUILD.md)

**Required Tools:**

- SCons: For GDExtension build system
- C++ Compiler: MSVC (Windows), GCC/Clang (Linux/macOS)

### Build System

- **GDExtension:** SCons, from the root `SConstruct`
- **Plugin:** Plain GDScript — nothing to compile, just reload the project
- **Target:** Godot 4.7
- **Platforms:** Windows, Linux, macOS

### Compilation Steps

#### 1. C++ GDExtension Build

```bash
# From the project root, for the host platform (here Windows)
scons target=template_debug platform=windows arch=x86_64
```

#### 2. Testing

```bash
# Run the test suites with coverage on the gdcov runner (GODOT_BIN = gdcov binary)
./runcoverage.cmd -a res://tests/ -c
```

#### 3. Output

- C++ Extension: `addons/gdunit4_coverage/bin/libgdunit4_coverage.<platform>.<target>.<arch>.[dll|so]`,
  on macOS `libgdunit4_coverage.macos.<target>.framework`
- LCOV Report: `user://coverage/coverage.lcov`

## Git Workflow

Branches, titles, commit messages and pull requests follow the
[Git workflow](../contributing/git-workflow.md): a branch is named after its issue ID and
created from `main`, and every change goes through a pull request.

## Project Structure Guidelines

### When Adding New Features

1. Create a branch from main, named after the issue
2. Add documentation before or alongside code
3. Write tests as you code, not after
4. Request review before merging
5. Update relevant documentation files

### When Fixing Bugs

1. Write test that reproduces the bug first
2. Fix the underlying issue
3. Verify test now passes
4. Add comment if fix is non-obvious

### When Refactoring

1. No functional changes; only improve structure
2. All tests must pass before and after
3. Keep refactors focused on one area
4. Don't mix refactoring with feature work

## Documentation

Documentation follows the [documentation style](../contributing/documentation-style.md).

### What to Document

- Architectural decisions and trade-offs
- Integration points with external systems
- API contracts and expected behavior
- Known limitations and constraints

### What NOT to Document

- How to read code (self-documenting code shows this)
- Implementation details that might change
- Workarounds or temporary fixes (unless truly unavoidable)

## Performance Considerations

### Coverage Overhead

- The gdcov runner records line hits in-process (no instrumentation, no debugger round trips)
- Every executed GDScript line calls the line hook, tracked or not; keep the hook path (`LineHitRecorder::record`) free of locks and allocations
- Profile before and after changes to the engine patch or the recording/collection path

### Editor Plugin Performance

- Cache coverage data to avoid re-parsing LCOV repeatedly
- Use efficient data structures for fast lookups

## Godot Compatibility

- Every Godot minor since 4.7 is supported, including release candidates; the extension is built against the 4.7 API
- The `gdcov` runner must match the project's Godot minor version exactly
- Document any version-specific behavior
- Adopting a new Godot version is described in
  [Build and setup](BUILD.md#adopting-a-new-godot-version-gdcov)

## External Dependencies

Keep external dependencies minimal:

- Godot Engine itself, and `godot-cpp` for the extension
- Standard C++ library (STL)
- gdUnit4 for the tests
- No third-party package managers or build tools beyond SCons

## Release Process

1. Update the version in `addons/gdunit4_coverage/plugin.cfg`, the single source of the
   extension version
2. Push a `v<version>` tag: `.github/workflows/release.yml` verifies the tagged commit,
   builds the addon zip for all platforms and the `gdcov` download manifest, and creates a
   draft GitHub release with notes generated from the merged pull requests, grouped by their
   labels as configured in `.github/release.yml`
3. Review the draft release and publish it
