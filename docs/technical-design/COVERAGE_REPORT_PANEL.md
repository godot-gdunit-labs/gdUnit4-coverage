# Coverage Report Panel

The **GdUnit Coverage** tab in the editor's bottom dock (next to the GdUnit Console)
shows a graphical coverage report, fed entirely by the exported LCOV tracefile
(`gdunit4_coverage/export/lcov_path`). Implemented in the native extension
(`src/editor/coverage_report_panel.cpp`, `GdUnit4CoverageReportPanel`),
hosted in an `EditorDock` (default slot `DOCK_SLOT_BOTTOM`) that
`GdUnit4CoverageEditorIntegration` registers with `add_dock`. A metric without anything to
measure (0 of 0, for example branches of a script without branches) shows `–`, not 100%.
The layout follows ReportGenerator-style reports, without a Risk Hotspots section.

## Content

- **Toolbar** — icon buttons using the editor theme's original icons: Reload
  (`Reload`), Clear (`Clear`), the scope button (`History` /
  `Filesystem`), a source filter box (`Search` icon, clear button), the report stamp (report
  path, file timestamp, script count), and Settings (`Tools`) opening the
  coverage settings dialog.
- **Settings dialog** (`GdUnit4CoverageSettingsDialog`,
  `src/editor/coverage_settings_dialog.cpp`) — edits all `gdunit4_coverage/*`
  project settings (report path/thresholds, runner binary, filter
  include/exclude paths, visualization mode/colors/gutter/hit counts). Changes
  apply immediately via ProjectSettings `settings_changed` (live gutter
  refresh); the project file is saved when the dialog closes.
- **Run banner** — between toolbar and summary cards, hidden while no
  coverage run happened. States:
  - *running* — editor spinner icons `Progress1`..`Progress8`, overall/partial
    run, a progress bar over the run's tests (`n / total tests`, counted from
    gdUnit4's `TESTCASE_AFTER` events, in the editor accent color: it only shows
    how far the run is, test results stay in the gdUnit4 inspector) and a Stop button (`stop_requested`,
    same stop as the Tools menu entry). The cards show the previous report,
    dimmed and titled *(PREVIOUS)*; the tree stays fully usable.
  - *finished* — the new totals with their change since the run started
    (`CoverageAggregate::format_delta`, one decimal from the shown values,
    increase/decrease in the covered/uncovered colors); without a new export
    a warning that the report is unchanged.
  - *stopped* — the report is unchanged.
  A finished or stopped banner hides after 20 s or with its close button.
  `GdUnit4CoverageEditorIntegration` drives the states: the commands' `coverage_run_started`
  (test count, partial) and `coverage_run_stopped` signals, `TESTCASE_AFTER`
  events, the close-poll that refreshes the report (finished, updated when the
  export stamp changed) and a 1 s watch that ends the run when the runner
  exits without closing its session.
- **Summary cards** — Overall coverage (covered lines + taken branch arms over
  totals), Line coverage, Branch coverage, Functions called; each with a
  percentage, covered/total detail and a progress bar.
- **Source tree** — directory → script → function rows with columns
  Lines (covered/total), Line %, Branches (taken/total), Branch %.
  Scripts nest under their real directory hierarchy with `res://` as the single
  top-level node. The percent cells are custom-drawn: the colored percentage
  and a small progress bar.
  Function rows show the FNDA call count; their line/branch slice is the range
  from the function's declaration line to the next declaration.

## Behavior

- Auto-refreshes on gdUnit4's `SESSION_CLOSE` (same trigger as the gutter) and
  loads the last report at editor start.
- Double-click on a script or function row opens the script in the editor at
  the row's line (with the coverage gutter visible).
- Two tree scopes, toggled by the scope button: the scripts the last partial
  run covered (read from the one-shot `user://coverage/last_run_touched.cfg`
  at `SESSION_CLOSE`, icon `History`), and all tracked scripts of
  the report (icon `Filesystem`). All tracked scripts is the default; the
  chosen scope stays across runs. After an overall run, an editor restart or
  Clear there is no last-run list, the tree shows all tracked scripts and the
  button is disabled. The tooltip names the active scope.
- The filter box narrows the tree by script path (case-insensitive substring)
  within the active scope.
- A click on a column title sorts by that column, ascending first; a repeated
  click toggles the direction. Directories stay on top. Source sorts by name
  (functions by declaration line), Lines/Branches by their total and the percent
  columns by the percentage. The sort survives reloads and filter edits.
- The count and percent columns fit their content after every report load. The
  grips on the column borders of the header row resize a column by dragging;
  the Source column takes the remaining width.
- Percentages are colored by threshold using the configured coverage colors:
  - `gdunit4_coverage/report/threshold_good_percent` (default 75) and above →
    `color_covered`
  - `gdunit4_coverage/report/threshold_warn_percent` (default 50) and above →
    `color_partial`
  - below → `color_uncovered`

## Verified by

The editor E2E test (`rune2e.cmd`) asserts the panel exists and has loaded the
report after the coverage run (stamp shows the report path), and that the run
banner shows the running partial run, counts all its tests and ends with the
updated values and their change, or with the stopped state after a stop.
