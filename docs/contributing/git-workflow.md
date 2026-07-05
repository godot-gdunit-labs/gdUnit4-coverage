# Git Workflow, Commits and Pull Requests

## Issues and branches

Every change starts from an issue. Issue titles carry an ID prefix such as `GD-118`, `TASK-7` or `DOC-42`.

- The branch name is the issue ID alone, for example `TASK-7`. No slugs or extra words.
- Branch from the latest `main` of the remote, never from a stale local ref:

  ```bash
  git fetch origin main
  git checkout -b TASK-7 FETCH_HEAD
  git push -u origin TASK-7      # first push, after committing
  ```

- A branch must never track `origin/main`, otherwise a plain `git push` sends commits straight to `main` and bypasses the pull request.
  Do not create branches with `origin/main` as the start point, and never push with an explicit target on `main`.
  Check with `git config --get-regexp '^branch\.TASK-7\.'`: the `merge` entry must be `refs/heads/TASK-7` or absent.

## Titles

These rules apply to issue titles, commit subjects and pull request titles.

- Start with the issue ID, then a short title: `TASK-7: Adding the coverage report panel`.
- Under 72 characters, action-oriented ("Adding", "Fixing", "Removing", not "Added", "Fixed").
- Wrap class, function and method names, package and library names, and build or CI tools in backticks, for example `` `scons` `` or `` `is_valid()` ``.
- No AI attribution markers.

## Commit messages

```markdown
TASK-7: Short meaningful title

# Why
<the motivation or problem being solved>

# What
<the changes made>
```

## Pull requests

The title follows the title rules. The description has two sections and ends with the issue link:

```markdown
## Why
<the motivation or problem being solved>

## What
<the changes made>

Closes #7
```

A pull request that delivers only part of an issue ends with `Part of #7` instead, so the merge does not close the issue.
Tick the acceptance criteria in the issue that the pull request delivers and that are verified.

## Writing the Why and What sections

- Do not hard-wrap prose: each paragraph is one unbroken line. Bullet points are fine as individual lines.
- **Why:** complete, flowing sentences, clauses separated by commas rather than semicolons, no numbered lists of problems.
- **What:** a technical description of behavior and mechanism, not a change log.
  Name specific classes, functions, files or tests only when it matters, for example a rename that affects callers or a public API change.
  Describe only what the diff contains.
- Never add AI attribution lines, such as generated-by footers or co-author trailers for AI tools.
