# Troubleshooting

## Installation Issues

### Plugin Not Appearing in Plugin List

**Problem:** After extracting the plugin, it doesn't show up in
**Project Settings → Plugins**.

**Solutions:**

1. Verify the plugin is in the correct location:
   `your-project/addons/gdunit4_coverage/plugin.cfg`
2. Restart Godot completely (close and reopen)
3. Check the Output panel for errors

### Missing gdUnit4 Dependency

**Problem:** Errors referencing `res://addons/gdUnit4/...` scripts that
can't be found.

**Solution:**

- Install gdUnit4 first:
  [gdUnit4 Installation](https://github.com/godot-gdunit-labs/gdUnit4)
- Ensure it's in `addons/gdUnit4/` (uppercase `U`), enabled in
  **Project Settings → Plugins**

### Godot / gdUnit4 Version Too Old

**Problem:** The plugin loads but coverage commands fail or behave
unexpectedly.

**Solution:** This build requires Godot 4.7 or later (stable or release
candidate) and gdUnit4 v6.2.3 or later. Check **Help → About** for your Godot version and
`addons/gdUnit4/plugin.cfg` for your gdUnit4 version.

---

## gdcov Runner Issues

> **First time running coverage?** If the run seems stuck with no
> progress, your security software may be holding gdcov back — see
> [Coverage Window Opens, Then Hangs
> Forever](#coverage-window-opens-then-hangs-forever) below. This is
> common on the very first run of a newly downloaded or rebuilt gdcov
> binary and is not specific to this plugin.

### "failed to start the gdcov runner"

**Problem:** Running a coverage command reports this instead of running.

**Likely causes, in order of likelihood:**

1. **Gdcov Path setting is empty or wrong.** Check **Editor Settings →
   Gdunit4 Coverage → Runner → Gdcov Path** points at an actual gdcov
   binary. Use **Project → Tools → GdUnit4 Coverage: Setup Coverage
   Runner** to set it up automatically.
2. **Windows Mark-of-the-Web block.** If you downloaded the gdcov
   binary through a browser (rather than the in-editor downloader),
   Windows tags it as downloaded-from-the-internet, and the editor
   spawning it as a child process can get silently blocked. Fix:
   right-click the `.exe` → **Properties** → check **Unblock**, or run
   `Unblock-File path\to\gdcov.exe` in PowerShell.
3. **Third-party antivirus / security software.** See [Coverage Window
   Opens, Then Hangs Forever](#coverage-window-opens-then-hangs-forever)
   below — the same security-software behavior more often shows up as a
   silent hang than as this error, but can cause either.
4. **gdcov/Godot version mismatch.** The runner must match your
   project's Godot minor version exactly; a mismatch produces a clear
   version-mismatch error instead, not this one — but worth
   double-checking if you're unsure which build you downloaded.

### "gdcov must match the project's Godot minor exactly"

**Problem:** The runner starts, but the version guard rejects it.

**Solution:** Download the gdcov build for your exact Godot minor (e.g.
a 4.8 project needs a 4.8 gdcov build, not 4.7). **Setup Coverage
Runner** always fetches the matching build automatically.

### "the gdUnit4 test server is not active"

**Problem:** A coverage command reports this instead of running.

**Solution:** Restart the Godot editor, then retry.

### Coverage Window Opens, Then Hangs Forever

**Problem:** The gdcov runner window appears (sometimes with a colored
border around it) and your tests never start, or start and never finish —
no output, no error, just a frozen window you have to close manually.

**Cause:** Security software (antivirus / internet security suites) can
silently trap gdcov the first time it runs and never let it continue.
Confirmed with **Comodo Internet Security**; other security suites with a
similar "run unknown programs in a protected sandbox" feature can likely
do the same thing. Skip straight to **Solution** below if you just want
the fix — the rest of this section explains why it happens, for anyone
who wants that context before changing a security setting.

**Why your security software reacts to gdcov, in plain terms:** most
antivirus/internet-security products keep a trust list of programs they
recognize, built from how widely-installed and how long-known a program
is, and from whether it carries a code-signing certificate that vouches
for its publisher. gdcov doesn't have either yet — see [What Is
gdcov?](HOW_IT_WORKS.md#what-is-gdcov) for what it actually does, so you
can judge that trust decision yourself. Some security software reacts to
an unrecognized program by watching it closely or running it in a
restricted sandbox until you (or the vendor's cloud service) vouch for it
— and that restriction can block something gdcov needs to start
rendering, which is what causes the freeze.

Comodo's dashboard shows this kind of block happening under **Blocked
Intrusions**:

![Comodo dashboard, Blocked Intrusions counter highlighted][img-blocking]

Its **View Logs** screen shows what specifically got stopped — here, gdcov
being denied a normal keyboard-input hook that any Godot game or editor
sets up on startup:

![Comodo HIPS log: gdcov blocked from Install Hook and keyboard access][img-log]

In Comodo, this is **HIPS → File Rating → File List** — find the gdcov
binary (or add it manually) and mark it **Trusted**:

![Comodo File List, gdcov entry with Rating set to Trusted][img-trusted]

Press **OK** to accept the change, then rerun the coverage command.

If your security software doesn't use the same terms, look for anything
described as a program's trust, reputation, or rating — as opposed to a
firewall/network rule or a simple allow/block rule.

**Note:** this fix is tied to the exact file, so it must be repeated every
time gdcov is rebuilt or re-downloaded (for example, after **Setup
Coverage Runner** fetches an update) — the new file looks unrecognized
again to your security software.

A folder exception from **Containment** for the gdcov folder is not
enough in Comodo: gdcov was still sandboxed with one in place. Mark the
file itself **Trusted** as shown above.

### Run Finishes, But the Report Is Missing

**Problem:** A coverage run seems to finish normally, but the LCOV report
is not where it should be, is older than the run, or the editor shows
the coverage of an earlier run.

**Cause:** The same sandbox as in [Coverage Window Opens, Then Hangs
Forever](#coverage-window-opens-then-hangs-forever). Some security
software lets a sandboxed program run, but redirects everything it writes
into a separate virtual copy of your drive. gdcov writes the report, but
only into that copy, so the real report file stays untouched. Comodo
keeps this copy below `C:\VTRoot\`: if you find a fresh `coverage.lcov`
in there, the sandbox is the cause.

**Solution:** Trust the gdcov binary as described in [Coverage Window
Opens, Then Hangs Forever](#coverage-window-opens-then-hangs-forever).
Then remove the old sandbox copy of your project below `C:\VTRoot\`
(or reset the container in your security software), so later runs don't
pick up stale files from it, and rerun the coverage command.

---

## Runtime Issues

### No Coverage Data After a Run

**Problem:** A coverage run completes, but no colors appear in the
gutter.

**Possible causes:**

1. The file you're viewing wasn't covered by the tests that ran (check
   your include/exclude filters)
2. `gdunit4_coverage/editor/show_coverage_gutter` is disabled
3. Security software redirected the report into a sandbox, see [Run
   Finishes, But the Report Is
   Missing](#run-finishes-but-the-report-is-missing)

**Solutions:**

1. Check the Output panel for the coverage summary line printed at
   session close
2. Check `include_paths`/`exclude_paths`: only scripts the filters
   track appear in the report
3. Open the [Coverage Report panel](USAGE.md#coverage-report-panel) to
   confirm what was actually tracked

### Coverage Report Is Empty

**Problem:** The coverage run finishes, but the report lists no script. The run banner says
"Coverage run finished with an empty report" and the Output panel shows "No script was tracked".

**Cause:** The include and exclude filters leave no script to track. By default the gdUnit4
addon `res://addons/gdUnit4/` is excluded, so a project whose code lives there, such as the
gdUnit4 project itself, tracks nothing.

**Solution:** Change the filters in **Project Settings → Gdunit4 Coverage → Filter**. To
measure an addon, remove its folder from `exclude_paths` and exclude only its tests:

```ini
[gdunit4_coverage]

filter/exclude_paths=PackedStringArray("res://addons/gdUnit4/test/")
```

### Coverage Looks Inaccurate

**Possible causes:**

1. Stale data from earlier partial runs — partial runs merge into the
   report; clear it with the **Clear** button of the GdUnit Coverage
   panel
2. Multiline statements — a statement spanning several lines is
   attributed to its first line
3. Branch arms are derived from line hits: ternaries and loop
   conditions are not counted as branches

**Solution:** clear the report between unrelated runs.

---

## Export & Report Issues

### LCOV File Not Created

**Problem:** no report appears after a coverage run, or
`GdUnit4CoverageApi.export_lcov()` returns an error.

**Solutions:**

1. Verify coverage was actually tracked first:

   ```gdscript
   var summary := GdUnit4CoverageApi.get_summary()
   print(summary)  # should show non-zero lines_found
   ```

2. Check the returned `Error` — a non-`OK` result means the write
   failed (bad path, no write permission)
3. Confirm the extension is loaded: `GdUnit4CoverageApi.is_available()`

### Can't Find the LCOV File

**Problem:** Export reports success, but you can't locate the file.

**Default location:** `user://coverage/coverage.lcov` (configurable
via `gdunit4_coverage/export/lcov_path`).

To find the absolute path:

```gdscript
print(ProjectSettings.globalize_path("user://coverage/coverage.lcov"))
```

Typical `user://` locations:

- **Windows:** `%APPDATA%\Godot\app_userdata\<project-name>\`
- **macOS:**
  `~/Library/Application Support/Godot/app_userdata/<project-name>/`
- **Linux:** `~/.local/share/godot/app_userdata/<project-name>/`

### CI/CD Can't Find the LCOV File

**Solutions:**

1. Use an absolute path, or resolve `user://` explicitly in your test
   setup before uploading
2. Verify the file exists before the upload step (`ls` it in your CI
   script)
3. Confirm the CI runner actually ran a coverage command, not just a
   plain test run

---

## Performance Issues

### Coverage Run Feels Slow

Every executed GDScript line calls the coverage line hook, and the run
uses the debugger flag `-d`, so a coverage run takes longer than a plain
test run.

---

## Editor Issues

### Gutter Colors Missing for an Edited Script

**Expected behavior:** the report addresses lines by number. When the
executable lines of a script changed since the coverage run (lines
added, removed or moved), its colors would land on the wrong code, so
the gutter is not shown for that script and the Output panel says so
once.

**Solution:** re-run a coverage command that covers the script.

---

## FAQ

**Q: Does coverage tracking affect my exported game's performance?**
A: No. Coverage only runs via the gdcov runner during explicit coverage
runs in the editor/CI — exported game builds are unaffected.

**Q: Can I use this with C# projects?**
A: Not currently — GDScript only.

**Q: Can I disable coverage for specific files?**
A: Yes, with the exclude filter in `project.godot`:

```ini
[gdunit4_coverage]

filter/exclude_paths=PackedStringArray("res://addons/", "res://generated/", "res://third_party/")
```

**Q: Does this work in CI?**
A: Yes, but not with `--headless` — gdcov refuses that flag the same
way gdUnit4 itself does. On Linux CI it runs under `xvfb` with a
software renderer instead; see
[Examples](EXAMPLES.md#example-5-github-actions-cicd-integration).

---

## Getting Help

**Still stuck?**

1. **Check Documentation:** [Usage Guide](USAGE.md),
   [API Reference](API.md)
2. **Search Issues:**
   [GitHub Issues](https://github.com/godot-gdunit-labs/gdUnit4-coverage/issues)
3. **Ask Community:**
   [GitHub Discussions](https://github.com/godot-gdunit-labs/gdUnit4-coverage/discussions)
4. **Report Bug:** Create a new issue with:
   - Godot version
   - gdUnit4 version
   - Plugin version
   - Steps to reproduce
   - Error message/screenshot

---

[img-blocking]: ../assets/troubleshooting/commodo-blocking.png
[img-log]: ../assets/troubleshooting/commodo-protocol.png
[img-trusted]: ../assets/troubleshooting/comodo-file-rating-trusted.png

**Last Updated:** 2026-08-09
