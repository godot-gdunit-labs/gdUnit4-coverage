# GDScript Style

All GDScript, including tests and documentation examples, follows the official [Godot GDScript style
guide](https://docs.godotengine.org/en/stable/tutorials/scripting/gdscript/gdscript_styleguide.html).
The style guide wins over local consistency: never copy legacy formatting from surrounding code.

## Variable declarations

Use inferred typing by default. Write an explicit type only when the right side does not make the type clear:

```gd
var instance := Node.new()
var report_path := ProjectSettings.globalize_path(path)
var settings: Dictionary = JSON.parse_string(text)
```

- Default: `var x := expr` when the type is clear from the right side, for example a constructor, a literal, or a function with a declared return type.
- Explicit: `var x: Type = expr` only when the right side gives no concrete type or a wider type than needed, for example `Variant` results (`Dictionary.get()`,
  `JSON.parse_string()`, untyped arrays and functions), `load()` or `get_node()`.
- Never type a declaration with a cast (`var x := expr as Type`), use `var x: Type = expr`.
- Never use an untyped `var x = expr`.
- No space before the colon, one space after it.

## Functions

- Always declare the return type: `func test_spy() -> void:`.
- Always type function parameters: `func set_value(value: int) -> void:`.

## Limits

- Maximum line length: 180.
- Maximum function arguments: 11.
- Maximum file length: 1000 lines.
- Maximum public methods per class: 40.

## Verification

All GDScript must pass [`gdstyle`](https://github.com/atelico/gdstyle) 0.5.0 without warnings and be formatted by it, configured by `gdstyle.toml`.
When formatting shifts lines, update the tests that assert source line numbers:

```bash
cargo install gdstyle --version 0.5.0 --locked
gdstyle check --max-warnings 0 $(git ls-files '*.gd')
gdstyle fmt --check $(git ls-files '*.gd')
```

Suppress a finding only when it cannot be fixed, with `# gdstyle:ignore=<rule>` on the reported line.
Never insert extra lines for a suppression, tests assert source line numbers.
