# Documentation Style

## Examples

- Every documented feature includes a short, meaningful code example that a user can copy into their project and run.
- Examples must be valid for every Godot version the project supports. Never use removed or renamed APIs.
- Examples describe the actual behavior of the implementation. Never document a behavior, such as an expected failure,
  without proving the implementation really behaves that way.
- GDScript examples follow the [GDScript style](gdscript-style.md).

## Example verification

Documentation examples are proven correct by tests:

- Add every documented example to the related test suite, inside a dedicated region:

  ```gd
  #region documented examples
  # The following tests verify the examples of <documentation page path>
  ...
  #endregion
  ```

- Keep the test code as close to the published example as possible, so a reader can match them line by line.
- Wrap example lines that intentionally demonstrate a failure in `assert_failure(...)`, so the suite passes while the documented failure is proven to happen.
- The example tests must succeed with no failures, script errors, warnings or orphan nodes.
- When an example changes, update its test in the same change. When the implementation behavior changes,
  update the documentation and its example tests together.
