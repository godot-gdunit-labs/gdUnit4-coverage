@tool
extends Node
## Drives the "Run Inspector Tests with Coverage" end-to-end test inside a
## running Godot editor. Added to the editor tree by the env-gated E2E plugin
## (addons/gdunit4_coverage_e2e) when GDUNIT4_COVERAGE_E2E=1; launch via
## rune2e.cmd.
##
## Steps: wait for gdUnit4 and the coverage plugin to finish their setup,
## discover the project tests, then drive one coverage session per command
## entry point:
##  1. tool menu command - all tests as an OVERALL run: verifies the exported
##     LCOV hit counts exactly, the report panel (no auto scope, filter) and
##     becomes the merge baseline,
##  2. inspector command on only the demo suite - verifies the partial run
##     MERGES into the running total (untouched suites' records survive
##     byte-for-byte, demo.gd merges per line) and the panel offers the
##     last-run scope on its scope button,
##  3. script editor command on the open demo suite (partial),
##  4. FileSystem dock command on the tests directory (partial),
##  5. guard checks: re-triggers during a running session are
##     rejected (exactly one SESSION_START), and commands on non-suite
##     targets start no session and leave the report untouched,
##  6. the gdUnit4 inspector stop button stops a coverage run and ends its
##     session.
## Quits the editor with exit code 0 (pass) or 1 (fail).

# Project setting registered by the native plugin (settings::LCOV_PATH).
const LCOV_PATH_SETTING := "gdunit4_coverage/export/lcov_path"
const DEFAULT_LCOV_PATH := "user://coverage/coverage.lcov"
# One-shot touched-scripts list of a partial run (settings::TOUCHED_SCRIPTS_FILE).
const TOUCHED_SCRIPTS_FILE := "user://coverage/last_run_touched.cfg"
# Context menu item id injected by the native coverage plugin.
const CONTEXT_MENU_COVERAGE_ID := 100
# The script the demo test suite exercises; the LCOV report must contain
# executed lines for it.
const COVERED_SCRIPT_SUFFIX := "examples/demo.gd"
# Expected per-line hit counts in demo.gd when the whole demo suite ran:
# add() and classify() execute once, the loop_it()
# body (line 21) and do_stuff() (line 27) execute 100 times, the dead
# branches (12, 15) never. Line 20 (the for statement itself) is left out -
# how often the VM reports the loop line is an engine implementation detail.
const EXPECTED_HITS := {
	7: 1, 11: 1, 12: 0, 14: 1, 15: 0, 16: 1, 21: 100, 27: 100,
	31: 1, 33: 0, 35: 1, 37: 0, 44: 1, 45: 1, 47: 0,
}
# Expected FNDA function call counts (derived from first-body-line hits):
# add/classify/loop_it/describe/sign_text are called once by their tests,
# do_stuff 100 times by the loop_it() loop.
const EXPECTED_FUNCTION_HITS := {
	"add": 1, "classify": 1, "loop_it": 1, "do_stuff": 100, "describe": 1, "sign_text": 1,
}
# Expected BRDA taken counts as "branch_line:arm" (arm 0 = condition true /
# first match pattern). classify(42) skips both negative/zero arms,
# describe(1) takes the middle match arm, sign_text(5) takes the if arm.
const EXPECTED_BRANCH_TAKEN := {
	"11:0": 0, "11:1": 1,
	"14:0": 0, "14:1": 1,
	"31:0": 0, "31:1": 1, "31:2": 0,
	"44:0": 1, "44:1": 0,
}
# Suites the partial (demo-only) second run must NOT touch: their records in
# the running total must survive the merge byte-for-byte.
const UNTOUCHED_SCRIPT_SUFFIXES: Array[String] = [
	"tests/line_analyzer_test.gd",
	"tests/coverage_runner_test.gd",
]
const DEMO_SCRIPT := "res://examples/demo.gd"
const VIEW_MODE_SETTING := "gdunit4_coverage/visualization/view_mode"
const GDCOV_PATH_SETTING := "gdunit4_coverage/runner/gdcov_path"
const VIEW_MODE_GUTTER_AND_LINES := 1
# 0-based lines of examples/demo.gd: 'return a + b' is covered, the
# 'class_name' line carries no coverage record.
const COLORED_LINE := 6
const EDITOR_COLORED_LINE := 0
const GDUNIT4_INSPECTOR_META := "GdUnit4Inspector"
const GDUNIT4_SERVER_PORT_META := "gdunit_server_port"
# Two coverage sessions - the whole E2E run must finish well within 4 minutes.
const SETUP_TIMEOUT := 30.0
const SESSION_TIMEOUT := 120.0
const CoverageE2eLcov := preload("res://addons/gdunit4_coverage_e2e/coverage_e2e_lcov.gd")
const CoverageE2eTree := preload("res://addons/gdunit4_coverage_e2e/coverage_e2e_tree.gd")

var _session_closed := false
var _saved_gdcov_path: Variant = null
var _session_start_count := 0
# Report panel run banner right after the partial merge run started.
var _banner_state_at_start := ""
var _banner_text_at_start := ""


func _ready() -> void:
	# The gdcov path is a machine-local editor setting: CI provides the
	# downloaded binary via env, a local run falls back to the project's bin/.
	var gdcov_path := OS.get_environment("GDUNIT4_COVERAGE_GDCOV_BIN")
	if gdcov_path.is_empty():
		gdcov_path = _local_gdcov_binary()
	# Restored before quitting: the editor settings are shared by all projects.
	var editor_settings := EditorInterface.get_editor_settings()
	_saved_gdcov_path = editor_settings.get_setting(GDCOV_PATH_SETTING) if editor_settings.has_setting(GDCOV_PATH_SETTING) else null
	editor_settings.set_setting(GDCOV_PATH_SETTING, gdcov_path)
	print("gdUnit4 Coverage E2E: gdcov path set to '%s'." % gdcov_path)
	GDExtensionManager.extensions_reloaded.connect(_on_extensions_reloaded)
	_execute()


## The newest gdcov binary in res://bin for the running Godot minor, named
## like a release ("gdcov-4.7.2-stable", "gdcov-4.8-rc1.exe").
func _local_gdcov_binary() -> String:
	var version_info := Engine.get_version_info()
	var extension := "\\.exe" if OS.get_name() == "Windows" else ""
	var regex := RegEx.create_from_string("^gdcov-%d\\.%d(\\.\\d+)?-[a-z0-9]+%s$" % [version_info["major"], version_info["minor"], extension])
	var newest := ""
	if DirAccess.dir_exists_absolute("res://bin"):
		for file_name in DirAccess.get_files_at("res://bin"):
			if regex.search(file_name) != null and (newest.is_empty() or file_name.naturalnocasecmp_to(newest) > 0):
				newest = file_name
	return ProjectSettings.globalize_path("res://bin/" + newest)


func _execute() -> void:
	var failure := await _run_test()
	if failure.is_empty():
		print("gdUnit4 Coverage E2E: PASSED - coverage command executed and LCOV report verified.")
	else:
		push_error("gdUnit4 Coverage E2E: FAILED - %s" % failure)
	_stop_coverage_runner()
	_restore_gdcov_path()
	get_tree().quit(0 if failure.is_empty() else 1)


func _restore_gdcov_path() -> void:
	var editor_settings := EditorInterface.get_editor_settings()
	if _saved_gdcov_path == null:
		editor_settings.erase(GDCOV_PATH_SETTING)
	else:
		editor_settings.set_setting(GDCOV_PATH_SETTING, _saved_gdcov_path)


## Terminates a still-running gdcov runner before the editor quits: the
## editor teardown would otherwise skip GdUnit4CoverageRunner's own delayed kill
## (0.5 s after SESSION_CLOSE) and leave a zombie gdcov process behind.
func _stop_coverage_runner() -> void:
	var plugin := _coverage_plugin()
	if plugin != null:
		plugin.terminate_coverage_run()


func _run_test() -> String:
	var failure := await _await_plugins_ready()
	if not failure.is_empty():
		return failure
	failure = await _verify_context_menu_entry()
	if not failure.is_empty():
		return failure
	failure = _verify_dialogs_not_exclusive()
	if not failure.is_empty():
		return failure

	# Remove stale state so the verification cannot pass on old data.
	var lcov_file := _lcov_file()
	if FileAccess.file_exists(lcov_file):
		DirAccess.remove_absolute(lcov_file)
	if FileAccess.file_exists(TOUCHED_SCRIPTS_FILE):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(TOUCHED_SCRIPTS_FILE))

	if _coverage_plugin() == null:
		return "the coverage EditorPlugin was not found in the editor tree"
	failure = await _discover_tests()
	if failure.is_empty():
		GdUnitSignals.instance().gdunit_event.connect(_on_gdunit_event)
		# Session 1 - tool menu command: every test as an OVERALL run, the
		# full baseline the partial sessions merge into.
		failure = await _execute_and_await_session(_execute_tool_menu_command, lcov_file)
	if failure.is_empty():
		failure = await _verify_results(lcov_file)
	if failure.is_empty():
		# Nested directory grouping + column sort.
		failure = _verify_tree_sort_and_grouping()
	if failure.is_empty():
		# Session 2 - inspector command on only the demo suite: must merge,
		# not replace, and auto-scope the panel again.
		failure = await _verify_partial_merge_run(lcov_file)
	if failure.is_empty():
		failure = await _verify_auto_filter_after_partial_run()
	if failure.is_empty():
		# Sessions 3 + 4 - script editor and FileSystem dock commands.
		failure = await _verify_script_editor_command(lcov_file)
	if failure.is_empty():
		failure = await _verify_filesystem_command(lcov_file)
	if failure.is_empty():
		# Guard checks on the native command layer.
		failure = await _verify_running_guard(lcov_file)
	if failure.is_empty():
		failure = await _verify_non_suite_no_op(lcov_file)
	if failure.is_empty():
		failure = await _verify_inspector_stop_button(lcov_file)
	if failure.is_empty():
		failure = await _verify_line_colors_survive_editor_repaint()
	if not failure.is_empty():
		return failure
	await _capture_screenshot()
	# Last check - clearing wipes the panel and the on-disk report.
	return _verify_clear_deletes_report(lcov_file)


## Waits for gdUnit4 and the coverage plugin to be fully initialized.
func _await_plugins_ready() -> String:
	var failure := await _wait_until(
		func() -> bool: return EditorInterface.get_base_control().has_meta(GDUNIT4_INSPECTOR_META),
		"the gdUnit4 inspector", SETUP_TIMEOUT)
	if failure.is_empty():
		failure = await _wait_until(
			func() -> bool: return Engine.has_meta(GDUNIT4_SERVER_PORT_META),
			"the gdUnit4 test server", SETUP_TIMEOUT)
	if failure.is_empty():
		failure = await _wait_until(
			_is_coverage_command_registered,
			"the native coverage command registration", SETUP_TIMEOUT)
	return failure


## The coverage plugin injects a "Run Tests with Coverage" entry
## (item id 100) into gdUnit4's inspector tree context menu - present, wired
## to the plugin, iconed and enabled while no run is active.
func _verify_context_menu_entry() -> String:
	var inspector: Control = EditorInterface.get_base_control().get_meta(GDUNIT4_INSPECTOR_META)
	var menu := inspector.find_child("contextMenu", true, false) as PopupMenu
	if menu == null:
		return "the inspector context menu was not found"
	# The entry is registered via call_deferred on plugin load.
	var failure := await _wait_until(
		func() -> bool: return menu.get_item_index(CONTEXT_MENU_COVERAGE_ID) >= 0,
		"the coverage context menu entry", 10.0)
	if not failure.is_empty():
		return failure
	var index := menu.get_item_index(CONTEXT_MENU_COVERAGE_ID)
	var checks := {
		"text": menu.get_item_text(index) == "Run Tests with Coverage",
		"enabled": not menu.is_item_disabled(index),
		"icon": menu.get_item_icon(index) != null,
		"wired": not menu.index_pressed.get_connections().is_empty(),
	}
	for check: String in checks:
		if not checks[check]:
			return "coverage context menu entry check failed: %s" % check
	print("gdUnit4 Coverage E2E: context menu entry verified.")
	return ""


## The editor parents its own ProgressDialog and load error dialog
## under the last exclusive window. An exclusive extension dialog would adopt
## them and free them on plugin teardown, crashing the editor at exit.
func _verify_dialogs_not_exclusive() -> String:
	var root := Engine.get_main_loop().root as Window
	for dialog_class: String in ["GdUnit4CoverageRunnerSetupPrompt", "GdUnit4CoverageSettingsDialog"]:
		var dialogs := root.find_children("*", dialog_class, true, false)
		if dialogs.is_empty():
			return "the %s was not found in the editor tree" % dialog_class
		for dialog: Window in dialogs:
			if dialog.exclusive:
				return "the %s must not be exclusive" % dialog_class
			# The E2E provides its own gdcov, the download prompt must stay closed.
			if dialog_class == "GdUnit4CoverageRunnerSetupPrompt" and dialog.visible:
				return "the runner setup prompt must not pop up in E2E mode"
	print("gdUnit4 Coverage E2E: extension dialogs verified as non-exclusive, setup prompt closed.")
	return ""


## Discovers the tests; the discovery events populate the inspector tree.
func _discover_tests() -> String:
	await GdUnitTestDiscoverer.run()
	var tree := _inspector_tree()
	return await _wait_until(
		func() -> bool: return tree.get_root() != null and tree.get_root().get_child_count() > 0,
		"discovered tests in the inspector tree", SETUP_TIMEOUT)


## Triggers a coverage session via the given executor and waits for the
## previous runner to fully stop, the streamed SESSION_CLOSE and the report
## to be (re)written.
func _execute_and_await_session(executor: Callable, lcov_file: String) -> String:
	# The previous session's runner is terminated 0.5 s after SESSION_CLOSE -
	# the commands decline to start while it still runs.
	var failure := await _wait_until(
		func() -> bool: return not _coverage_plugin().is_coverage_running(),
		"the previous coverage session to fully stop", 15.0)
	if not failure.is_empty():
		return failure
	_session_closed = false
	await executor.call()
	failure = await _wait_until(
		func() -> bool: return _session_closed,
		"the SESSION_CLOSE event from the gdcov runner", SESSION_TIMEOUT)
	if not failure.is_empty():
		return failure
	# Deterministic export signal: the runner is terminated shortly after
	# SESSION_CLOSE - once it fully stopped, the exported report is final on
	# disk. (mtime/md5 heuristics fail here: back-to-back sessions can
	# rewrite within the same second, and re-measuring the same suite
	# rewrites byte-identical content.)
	# The report panel then reloads and ends its run banner.
	var panel := _report_panel()
	return await _wait_until(
		func() -> bool: return not _coverage_plugin().is_coverage_running() and FileAccess.file_exists(lcov_file) and not panel.is_run_in_progress(),
		"the coverage report at '%s' to be written and shown" % lcov_file, 15.0)


## Session executor: the tool menu command - all discovered tests, overall.
## The native command handles the discovery continuation itself (void).
func _execute_tool_menu_command() -> void:
	_coverage_plugin().run_tests_with_coverage()


## Session executor: the inspector command on the given suite selection
## (empty = the hidden tree root = every discovered suite).
func _execute_inspector_command(suite_name: String) -> void:
	var tree := _inspector_tree()
	var item := tree.get_root() if suite_name.is_empty() else await _await_suite_item(suite_name)
	tree.set_selected(item, 0)
	_coverage_plugin().run_inspector_tests_with_coverage()


## Session 3: the script editor command runs the suite opened in
## the script editor with coverage (partial - merges into the running total).
func _verify_script_editor_command(lcov_file: String) -> String:
	EditorInterface.edit_script(load("res://tests/demo_test.gd"))
	var failure := await _execute_and_await_session(
		func() -> void: _coverage_plugin().run_script_editor_tests_with_coverage(),
		lcov_file)
	if not failure.is_empty():
		return "script editor command: %s" % failure
	failure = _verify_lcov_report(lcov_file)
	if not failure.is_empty():
		return "after the script editor command run: %s" % failure
	print("gdUnit4 Coverage E2E: script editor command verified.")
	return ""


## Session 4: the FileSystem dock command runs the selected
## directory's suites with coverage (partial - merges into the running total).
func _verify_filesystem_command(lcov_file: String) -> String:
	var failure := await _execute_and_await_session(
		func() -> void: _coverage_plugin().run_filesystem_tests_with_coverage(PackedStringArray(["res://tests"])),
		lcov_file)
	if not failure.is_empty():
		return "filesystem command: %s" % failure
	failure = _verify_lcov_report(lcov_file)
	if not failure.is_empty():
		return "after the filesystem command run: %s" % failure
	print("gdUnit4 Coverage E2E: filesystem command verified.")
	return ""


## While a coverage session runs, re-triggering the inspector
## command and the overall command must be rejected by the is_running()
## guard - exactly one SESSION_START is observed and the session's report
## survives with the exact expected counts.
func _verify_running_guard(lcov_file: String) -> String:
	var plugin := _coverage_plugin()
	var failure := await _wait_until(
		func() -> bool: return not plugin.is_coverage_running(),
		"the previous coverage session to fully stop", 15.0)
	if not failure.is_empty():
		return failure
	var item := await _await_suite_item("demo_test")
	if item == null:
		return "no inspector tree item found for suite 'demo_test'"
	_inspector_tree().set_selected(item, 0)

	_session_closed = false
	_session_start_count = 0
	plugin.run_inspector_tests_with_coverage()
	if not plugin.is_coverage_running():
		return "the guarded session did not start"
	# Both re-triggers must be rejected while the session runs (each pushes
	# a warning); a wrongly accepted overall run would replace the report.
	plugin.run_inspector_tests_with_coverage()
	plugin.run_tests_with_coverage()

	failure = await _wait_until(
		func() -> bool: return _session_closed,
		"the SESSION_CLOSE event of the guarded run", SESSION_TIMEOUT)
	if failure.is_empty():
		# Grace period: a wrongly accepted re-trigger would spawn its
		# session right after the first one finished.
		await get_tree().create_timer(3.0).timeout
		if _session_start_count != 1:
			failure = "running guard failed: expected exactly 1 session, observed %d" % _session_start_count
	if failure.is_empty():
		var report_failure := _verify_lcov_report(lcov_file)
		if not report_failure.is_empty():
			failure = "after the guarded run: %s" % report_failure
	if failure.is_empty():
		print("gdUnit4 Coverage E2E: running guard verified - re-triggers rejected, single session.")
	return failure


## The script editor command on a non-suite script and the
## FileSystem command on a non-suite path discover zero tests - no session
## starts and the report file stays untouched.
func _verify_non_suite_no_op(lcov_file: String) -> String:
	var plugin := _coverage_plugin()
	var failure := await _wait_until(
		func() -> bool: return not plugin.is_coverage_running(),
		"the previous coverage session to fully stop", 15.0)
	if not failure.is_empty():
		return failure
	var old_mtime := FileAccess.get_modified_time(lcov_file)
	_session_start_count = 0

	EditorInterface.edit_script(load(DEMO_SCRIPT))
	plugin.run_script_editor_tests_with_coverage()
	plugin.run_filesystem_tests_with_coverage(PackedStringArray(["res://examples/demo.gd"]))

	await get_tree().create_timer(3.0).timeout
	if plugin.is_coverage_running() or _session_start_count != 0:
		return "a non-suite command started a coverage session"
	if FileAccess.get_modified_time(lcov_file) != old_mtime:
		return "a non-suite command rewrote the coverage report"
	print("gdUnit4 Coverage E2E: non-suite no-op verified - no session started, report untouched.")
	return ""


## The stop button of the gdUnit4 inspector toolbar stops a coverage run:
## the runner is terminated, the session is closed (the toolbar leaves its
## running state) and the report stays untouched.
func _verify_inspector_stop_button(lcov_file: String) -> String:
	var plugin := _coverage_plugin()
	var failure := await _wait_until(
		func() -> bool: return not plugin.is_coverage_running(),
		"the previous coverage session to fully stop", 15.0)
	if failure.is_empty():
		# The non-suite step's empty discovery cleared the inspector tree.
		failure = await _discover_tests()
	var stop_button := _inspector_stop_button()
	if failure.is_empty() and stop_button == null:
		failure = "the gdUnit4 inspector stop button was not found"
	var item := await _await_suite_item("demo_test") if failure.is_empty() else null
	if failure.is_empty() and item == null:
		failure = "no inspector tree item found for suite 'demo_test'"
	if not failure.is_empty():
		return failure
	_inspector_tree().set_selected(item, 0)
	var old_mtime := FileAccess.get_modified_time(lcov_file)

	_session_closed = false
	plugin.run_inspector_tests_with_coverage()
	if not plugin.is_coverage_running():
		return "the coverage run to stop did not start"
	stop_button.pressed.emit()

	failure = await _wait_until(
		func() -> bool: return _session_closed and not plugin.is_coverage_running(),
		"the stopped coverage run to close its session", 15.0)
	if failure.is_empty() and not stop_button.disabled:
		failure = "the inspector stop button is still enabled after the stop"
	if failure.is_empty() and FileAccess.get_modified_time(lcov_file) != old_mtime:
		failure = "the stopped coverage run rewrote the coverage report"
	if failure.is_empty() and _report_panel().get_run_state() != "stopped":
		failure = "the run banner does not show the stopped run: '%s'" % _report_panel().get_run_state()
	if failure.is_empty():
		print("gdUnit4 Coverage E2E: inspector stop button verified - run stopped, session closed, report untouched.")
	return failure


func _inspector_stop_button() -> Button:
	var panel: Node = EditorInterface.get_base_control().get_meta("GdUnit4Inspector", null)
	if panel == null or panel.owner == null:
		return null
	for node in panel.owner.find_children("*", "Button", true, false):
		if node.get_meta("GdUnitCommand", "") == "Stop Test Session":
			return node
	return null


## The source tree nests directories under a single
## "res://" node (real hierarchy, segment names) and clicking a column
## title sorts by that column (metric columns: first click descending).
func _verify_tree_sort_and_grouping() -> String:
	var tree := _panel_source_tree()
	if tree == null:
		return "the panel source tree was not found"
	var project_root := tree.get_root().get_first_child()
	if project_root == null or project_root.get_text(0) != "res://":
		return "the source tree has no 'res://' top-level node"
	if not CoverageE2eTree.has_directory_child(project_root):
		return "the source tree shows no nested directory hierarchy under 'res://'"

	# Click "Line %" (column 2): first click sorts ascending, a second click
	# toggles to descending; directories must stay on top at every level in
	# both directions. A Source click restores the default for later checks.
	tree.emit_signal("column_title_clicked", 2, MOUSE_BUTTON_LEFT)
	var failure := CoverageE2eTree.verify_children_sorted(project_root, 2, true)
	if failure.is_empty():
		failure = CoverageE2eTree.verify_folders_first(project_root)
	if failure.is_empty():
		tree.emit_signal("column_title_clicked", 2, MOUSE_BUTTON_LEFT)
		failure = CoverageE2eTree.verify_children_sorted(project_root, 2, false)
	if failure.is_empty():
		failure = CoverageE2eTree.verify_folders_first(project_root)
	tree.emit_signal("column_title_clicked", 0, MOUSE_BUTTON_LEFT)
	if failure.is_empty():
		print("gdUnit4 Coverage E2E: tree grouping and column sort verified.")
	return failure


## The panel's source tree (5 columns - the settings dialog owns no such tree).
func _panel_source_tree() -> Tree:
	var panel := EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)
	if panel == null:
		return null
	for candidate: Node in panel.find_children("*", "Tree", true, false):
		if (candidate as Tree).columns == 5:
			return candidate
	return null


## The native coverage editor integration (owns the command layer).
func _coverage_plugin() -> Node:
	for plugin: Node in Engine.get_main_loop().root.find_children("*", "GdUnit4CoverageEditorIntegration", true, false):
		return plugin
	return null


## Session-1 verifications: exact LCOV content and the report panel behaviors
## of an overall run (no auto scope, filter works on the whole report).
func _verify_results(lcov_file: String) -> String:
	var failure := _verify_lcov_report(lcov_file)
	if not failure.is_empty():
		return failure
	failure = await _verify_report_panel()
	if not failure.is_empty():
		return failure
	failure = _verify_no_auto_scope()
	if not failure.is_empty():
		return failure
	failure = await _verify_summary_filter()
	if not failure.is_empty():
		return failure
	return _verify_column_layout()


## After a load every fixed column is wide enough for its widest cell
## (no overlap), a click selects the whole row, and dragging a column's
## header grip resizes that column.
func _verify_column_layout() -> String:
	var tree := _panel_source_tree()
	if tree == null:
		return "the panel source tree was not found"
	if tree.select_mode != Tree.SELECT_ROW:
		return "the panel source tree selects single cells (select_mode %d), expected whole rows" % tree.select_mode
	var failure := CoverageE2eTree.verify_columns_fit(tree)
	if failure.is_empty():
		failure = CoverageE2eTree.verify_grip_drag(tree)
	if failure.is_empty():
		print("gdUnit4 Coverage E2E: column layout verified - auto-fit widths, row selection, grip drag resizes.")
	return failure


## An overall run must not leave an auto scope behind: the touched-scripts
## sidecar is deleted and the summary shows the whole report.
func _verify_no_auto_scope() -> String:
	if FileAccess.file_exists(TOUCHED_SCRIPTS_FILE):
		return "an overall run left the touched-scripts list behind"
	var panel := EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)
	var labels := _summary_card_labels(panel, "OVERALL COVERAGE") if panel != null else []
	if labels.is_empty():
		return "could not locate the Overall Coverage summary card"
	var detail: Label = labels[1]
	if detail.text.contains("last partial run"):
		return "an overall run must not auto-scope the panel: '%s'" % detail.text
	var scope_button := _scope_button(panel)
	if scope_button == null or not scope_button.disabled:
		return "after an overall run the scope button must show all tracked scripts, disabled"
	print("gdUnit4 Coverage E2E: overall run verified - no auto scope, scope button disabled, touched list absent.")
	return ""


## A second run on only the demo suite must MERGE into the running
## total - the untouched suites' records survive byte-for-byte and demo.gd,
## run by the same tests again, keeps the exact expected counts (each line
## keeps the higher count of both runs).
func _verify_partial_merge_run(lcov_file: String) -> String:
	var content := FileAccess.get_file_as_string(lcov_file)
	var untouched_blocks := {}
	for suffix: String in UNTOUCHED_SCRIPT_SUFFIXES:
		untouched_blocks[suffix] = CoverageE2eLcov.script_block(content, suffix)
		if String(untouched_blocks[suffix]).is_empty():
			return "baseline record for '%s' missing in the overall report" % suffix
	if await _await_suite_item("demo_test") == null:
		return "no inspector tree item found for suite 'demo_test'"

	var failure := await _execute_and_await_session(_execute_and_note_run_banner.bind(_execute_inspector_command.bind("demo_test")), lcov_file)
	if failure.is_empty():
		failure = await _verify_finished_run_banner()
	if not failure.is_empty():
		return failure

	content = FileAccess.get_file_as_string(lcov_file)
	for suffix: String in UNTOUCHED_SCRIPT_SUFFIXES:
		if CoverageE2eLcov.script_block(content, suffix) != untouched_blocks[suffix]:
			return "untouched record '%s' was changed by the partial merge" % suffix
	failure = _verify_lcov_report(lcov_file)
	if not failure.is_empty():
		return "after the partial merge: %s" % failure
	print("gdUnit4 Coverage E2E: partial merge verified - untouched records kept verbatim, demo.gd merged per line.")
	return ""


## Session executor wrapper: notes the report panel's run banner right after
## the run started.
func _execute_and_note_run_banner(executor: Callable) -> void:
	await executor.call()
	var panel := _report_panel()
	_banner_state_at_start = panel.get_run_state() if panel != null else ""
	_banner_text_at_start = panel.get_run_banner_text() if panel != null else ""


## The run banner showed the running run with its test count, and after the
## run the updated report with the change of each metric.
func _verify_finished_run_banner() -> String:
	var panel := _report_panel()
	if panel == null:
		return "the coverage report panel was not found"
	if _banner_state_at_start != "running" or not _banner_text_at_start.contains("Coverage run in progress"):
		return "the run banner did not show the running run: state '%s', text '%s'" % [_banner_state_at_start, _banner_text_at_start]
	var failure := await _wait_until(
		func() -> bool: return panel.get_run_state() == "finished",
		"the run banner to show the finished run", 15.0)
	if not failure.is_empty():
		return failure
	var text: String = panel.get_run_banner_text()
	if not text.contains("Coverage report updated") or not text.contains("Lines") or not text.contains("(") or panel.get_run_test_count() == 0:
		return "the run banner does not show the updated report with its changes: '%s'" % text
	if panel.get_run_tests_done() != panel.get_run_test_count():
		return "the run banner counted %d of %d tests" % [panel.get_run_tests_done(), panel.get_run_test_count()]
	print("gdUnit4 Coverage E2E: run banner verified - running state, %d tests counted, result: %s" % [panel.get_run_test_count(), text.replace("\n", " | ")])
	return ""


func _report_panel() -> Node:
	return EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)


## The globalized path of the configured LCOV report.
func _lcov_file() -> String:
	return ProjectSettings.globalize_path(String(ProjectSettings.get_setting(LCOV_PATH_SETTING, DEFAULT_LCOV_PATH)))


func _inspector_tree() -> Tree:
	var inspector: Control = EditorInterface.get_base_control().get_meta(GDUNIT4_INSPECTOR_META)
	return inspector._tree


## Every discovery event rebuilds the inspector tree, so a suite's item can be
## briefly absent after a run. Waits for it instead of looking it up once;
## null when it never appears.
func _await_suite_item(suite_name: String) -> TreeItem:
	var tree := _inspector_tree()
	var found := func() -> bool: return tree.get_root() != null and _find_tree_item(tree.get_root(), suite_name) != null
	if not (await _wait_until(found, "the inspector tree item of suite '%s'" % suite_name, SETUP_TIMEOUT)).is_empty():
		return null
	return _find_tree_item(tree.get_root(), suite_name)


## Depth-first search for a tree item whose label contains the given text.
func _find_tree_item(item: TreeItem, text: String) -> TreeItem:
	if item.get_text(0).contains(text):
		return item
	var child := item.get_first_child()
	while child != null:
		var found := _find_tree_item(child, text)
		if found != null:
			return found
		child = child.get_next()
	return null


## Saves an editor screenshot to the path in GDUNIT4_COVERAGE_E2E_SCREENSHOT
## (no-op when unset). The native plugin already brought the Coverage panel to
## the front for this run.
func _capture_screenshot() -> void:
	var screenshot_path := OS.get_environment("GDUNIT4_COVERAGE_E2E_SCREENSHOT")
	if screenshot_path.is_empty():
		return
	# Give the panel a few frames to lay out and redraw.
	for frame in 10:
		await get_tree().process_frame
	var image := EditorInterface.get_base_control().get_viewport().get_texture().get_image()
	var error := image.save_png(screenshot_path)
	print("gdUnit4 Coverage E2E: screenshot saved to '%s' (%s)." % [screenshot_path, error_string(error)])


## Verifies the Coverage bottom-dock panel exists and has loaded the report
## (its stamp label shows the report path after SESSION_CLOSE auto-refresh).
func _verify_report_panel() -> String:
	var panel := EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)
	if panel == null:
		return "the Coverage report panel was not found in the editor"
	var failure := await _wait_until(
		func() -> bool: return _panel_stamp_text(panel).contains("coverage.lcov"),
		"the Coverage panel to load the report", 10.0)
	if not failure.is_empty():
		return failure
	print("gdUnit4 Coverage E2E: report panel verified: '%s'" % _panel_stamp_text(panel))
	return ""


## This run went through the inspector coverage command (a partial
## run), so the panel's SESSION_CLOSE refresh must consume the one-shot
## touched-scripts list and auto-scope the summary to it; a manual filter
## edit dismisses the auto scope again.
func _verify_auto_filter_after_partial_run() -> String:
	var panel := EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)
	var labels := _summary_card_labels(panel, "OVERALL COVERAGE") if panel != null else []
	if labels.is_empty():
		return "could not locate the Overall Coverage summary card"
	var detail: Label = labels[1]
	# The panel refreshes asynchronously after SESSION_CLOSE (it polls for
	# the runner's report export to land) - wait for the last-run scope offer.
	var scope_button := _scope_button(panel)
	if scope_button == null:
		return "the scope button was not found"
	var failure := await _wait_until(
		func() -> bool: return not scope_button.disabled,
		"the panel to offer the partial run's scope", 10.0)
	if not failure.is_empty():
		return "%s | detail='%s' stamp='%s' sidecar exists=%s" % [failure, detail.text,
			_panel_stamp_text(panel), FileAccess.file_exists(TOUCHED_SCRIPTS_FILE)]
	if FileAccess.file_exists(TOUCHED_SCRIPTS_FILE):
		return "the touched-scripts list was not consumed by the panel refresh"
	return await _verify_scope_button(panel, scope_button, detail)


## After a partial run: the tree shows all tracked scripts, the scope button
## switches to the last run and back, the text filter narrows within the scope.
func _verify_scope_button(panel: Node, scope_button: Button, detail: Label) -> String:
	if panel.call("is_showing_last_run") or detail.text.contains("last partial run"):
		return "the tree must show all tracked scripts by default: '%s'" % detail.text
	scope_button.pressed.emit()
	await get_tree().process_frame
	if not panel.call("is_showing_last_run") or not detail.text.contains("last partial run"):
		return "the scope button did not switch to the last run: '%s'" % detail.text
	panel.call("_on_filter_changed", "demo")
	await get_tree().process_frame
	if not detail.text.contains("last partial run") or not detail.text.contains("filtered"):
		return "a filter edit left the last-run scope: '%s'" % detail.text
	panel.call("_on_filter_changed", "")
	scope_button.pressed.emit()
	await get_tree().process_frame
	if panel.call("is_showing_last_run") or detail.text.contains("last partial run"):
		return "the scope button did not switch back to all tracked scripts: '%s'" % detail.text
	print("gdUnit4 Coverage E2E: scope verified - all tracked by default, button toggles last run/all, filter within scope.")
	return ""


## The toolbar button that toggles the tree scope (last run / all tracked).
func _scope_button(panel: Node) -> Button:
	for candidate: Node in panel.find_children("*", "Button", true, false):
		if (candidate as Button).tooltip_text.contains("tracked scripts"):
			return candidate
	return null


## The panel's Clear must delete the on-disk running-total LCOV,
## not only reset the view - otherwise the next reload or partial-run merge
## resurrects the cleared data. It must also remove the coverage gutter and
## line colors from the script editors (regression: the gutter used to stay).
func _verify_clear_deletes_report(lcov_file: String) -> String:
	var panel := EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)
	if panel == null:
		return "the Coverage report panel was not found in the editor"
	if _editors_with_coverage_gutter() == 0:
		return "precondition failed: no coverage gutter present before Clear"
	panel.call("clear_report")
	if FileAccess.file_exists(lcov_file):
		return "Clear did not delete the on-disk report '%s'" % lcov_file
	if not _panel_stamp_text(panel).contains("no coverage report"):
		return "Clear did not reset the panel stamp: '%s'" % _panel_stamp_text(panel)
	if _editors_with_coverage_gutter() != 0:
		return "Clear left the coverage gutter in %d open script editor(s)" % _editors_with_coverage_gutter()
	print("gdUnit4 Coverage E2E: Clear verified - report file deleted, panel reset, editor display cleared.")
	return ""


## The script editor repaints every line background after validating a
## script (idle_parse_delay after opening or editing it) and on theme
## changes. The coverage line colors must come back afterwards, and colors
## the script editor set itself (warnings, errors) must stay.
func _verify_line_colors_survive_editor_repaint() -> String:
	var previous_view_mode: int = ProjectSettings.get_setting(VIEW_MODE_SETTING, 0)
	ProjectSettings.set_setting(VIEW_MODE_SETTING, VIEW_MODE_GUTTER_AND_LINES)
	var failure := await _check_line_colors_survive_editor_repaint()
	ProjectSettings.set_setting(VIEW_MODE_SETTING, previous_view_mode)
	if failure.is_empty():
		print("gdUnit4 Coverage E2E: line colors verified - restored after the script editor repaint, editor colors kept.")
	return failure


func _check_line_colors_survive_editor_repaint() -> String:
	EditorInterface.edit_script(load(DEMO_SCRIPT))
	# A hidden code editor never draws, so it never repaints: show the script
	# screen, edit_script() does not switch to it on every platform.
	EditorInterface.set_main_screen_editor("Script")
	await get_tree().process_frame
	var code_edit := EditorInterface.get_script_editor().get_current_editor().get_base_editor() as CodeEdit
	if code_edit == null:
		return "no code editor for examples/demo.gd"
	var failure := await _wait_until(
		func() -> bool: return code_edit.get_line_background_color(COLORED_LINE).a > 0.0,
		"the coverage line colors in examples/demo.gd", 5.0)
	if not failure.is_empty():
		return failure
	# Longer than the script editor's idle_parse_delay (1.5 s by default).
	await get_tree().create_timer(3.0).timeout
	if code_edit.get_line_background_color(COLORED_LINE).a == 0.0:
		return "the coverage line colors vanished after the script editor validated examples/demo.gd"

	# The same repaint ScriptTextEditor._update_background_color() does, with
	# an editor-owned color on one uncovered line.
	var editor_color := Color(0.9, 0.1, 0.9, 0.2)
	for line in code_edit.get_line_count():
		code_edit.set_line_background_color(line, Color(0, 0, 0, 0))
	code_edit.set_line_background_color(EDITOR_COLORED_LINE, editor_color)
	# The colors come back from the code editor's 'draw' signal: on a timeout
	# the counts tell whether the editor drew at all.
	var draws := [0]
	var count_draw := func() -> void: draws[0] += 1
	code_edit.draw.connect(count_draw)
	var frames_before := Engine.get_frames_drawn()
	code_edit.queue_redraw()
	failure = await _wait_until(
		func() -> bool: return code_edit.get_line_background_color(COLORED_LINE).a > 0.0,
		"the coverage line colors to come back after a repaint", 5.0)
	code_edit.draw.disconnect(count_draw)
	if not failure.is_empty():
		return "%s (code editor draws: %d, visible in tree: %s, frames drawn: %d)" % [
			failure, draws[0], code_edit.is_visible_in_tree(), Engine.get_frames_drawn() - frames_before,
		]
	if code_edit.get_line_background_color(EDITOR_COLORED_LINE) != editor_color:
		return "re-applying the coverage line colors replaced the script editor's own line color"
	code_edit.set_line_background_color(EDITOR_COLORED_LINE, Color(0, 0, 0, 0))
	return ""


## Counts the open script editors that still show the coverage gutter
## (gutter name from the native plugin: "gdunit4_coverage").
func _editors_with_coverage_gutter() -> int:
	var count := 0
	for editor: ScriptEditorBase in EditorInterface.get_script_editor().get_open_script_editors():
		var code_edit := editor.get_base_editor() as CodeEdit
		if code_edit == null:
			continue
		for gutter in code_edit.get_gutter_count():
			if code_edit.get_gutter_name(gutter) == "gdunit4_coverage":
				count += 1
				break
	return count


## The panel's report stamp is the only right-aligned label in its toolbar row.
func _panel_stamp_text(panel: Node) -> String:
	for label: Node in panel.find_children("*", "Label", true, false):
		if (label as Label).horizontal_alignment == HORIZONTAL_ALIGNMENT_RIGHT:
			return (label as Label).text
	return ""


## Regression test for the summary cards ignoring the report panel's filter
## box: filtering to examples/demo.gd (a heavily-covered single script) must
## move the Overall Coverage card away from the whole-project baseline
## (this run's project-wide coverage is a small fraction of that), and
## clearing the filter must restore the exact baseline value.
func _verify_summary_filter() -> String:
	var panel := EditorInterface.get_base_control().find_child("GdUnit4CoverageReportPanel", true, false)
	var labels := _summary_card_labels(panel, "OVERALL COVERAGE") if panel != null else []
	if labels.is_empty():
		return "could not locate the Overall Coverage summary card in the editor"
	var value: Label = labels[0]
	var detail: Label = labels[1]

	var baseline_percent := value.text
	if detail.text.contains("filtered"):
		return "overall card shows a filter before one was applied: '%s'" % detail.text

	panel.call("_on_filter_changed", COVERED_SCRIPT_SUFFIX)
	await get_tree().process_frame
	if not detail.text.contains("filtered") or value.text == baseline_percent:
		return "overall card did not scope to filter '%s' (value=%s, detail=%s)" % [
			COVERED_SCRIPT_SUFFIX, value.text, detail.text]
	var filtered_percent := value.text

	# The filter box's clear button (x) empties it; LineEdit.clear() is what it calls.
	var filter_edit: LineEdit = panel.find_children("*", "LineEdit", true, false).filter(
		func(edit: LineEdit) -> bool: return edit.placeholder_text == "Filter sources...").front()
	if not filter_edit.clear_button_enabled:
		return "the filter box has no clear button"
	filter_edit.text = COVERED_SCRIPT_SUFFIX
	filter_edit.clear()
	await get_tree().process_frame
	if value.text != baseline_percent:
		return "overall card did not restore baseline %s after clearing filter, got %s" % [baseline_percent, value.text]

	print("gdUnit4 Coverage E2E: summary filter verified: baseline=%s filtered(%s)=%s" % [
		baseline_percent, COVERED_SCRIPT_SUFFIX, filtered_percent])
	return ""


## Finds the summary card's value and detail Labels by its (uppercased)
## title, e.g. "OVERALL COVERAGE". Cards are built as title/value/detail/bar
## siblings inside one VBoxContainer - returns [] if the title is not found.
func _summary_card_labels(panel: Node, title: String) -> Array:
	for label: Node in panel.find_children("*", "Label", true, false):
		if (label as Label).text == title:
			var box := label.get_parent()
			return [box.get_child(1) as Label, box.get_child(2) as Label]
	return []


func _is_coverage_command_registered() -> bool:
	var plugin := _coverage_plugin()
	return plugin != null and plugin.are_commands_registered()


func _on_extensions_reloaded() -> void:
	push_warning("gdUnit4 Coverage E2E: the editor reloaded the GDExtensions at %d ms." % Time.get_ticks_msec())


func _on_gdunit_event(event: GdUnitEvent) -> void:
	if event.type() == GdUnitEvent.SESSION_START:
		_session_start_count += 1
	elif event.type() == GdUnitEvent.SESSION_CLOSE:
		_session_closed = true


## Polls the given predicate until it returns true. Returns an empty string on
## success or a failure description when the timeout elapsed.
func _wait_until(predicate: Callable, description: String, timeout: float) -> String:
	var deadline := Time.get_ticks_msec() + int(timeout * 1000.0)
	while Time.get_ticks_msec() < deadline:
		if predicate.call():
			return ""
		await get_tree().create_timer(0.25).timeout
	return "timed out after %ds waiting for %s" % [int(timeout), description]


## Verifies the LCOV report contains the covered demo script with exactly the
## expected per-line hit counts (EXPECTED_HITS).
## Returns an empty string on success.
func _verify_lcov_report(lcov_file: String) -> String:
	var content := FileAccess.get_file_as_string(lcov_file)
	if content.is_empty():
		return "the LCOV report '%s' is empty or unreadable" % lcov_file
	var recorded_hits := CoverageE2eLcov.script_hits(content, COVERED_SCRIPT_SUFFIX)
	if recorded_hits.is_empty():
		return "the LCOV report contains no record for '%s'" % COVERED_SCRIPT_SUFFIX
	var failures := PackedStringArray()
	for line: int in EXPECTED_HITS:
		var expected: int = EXPECTED_HITS[line]
		var recorded: int = recorded_hits.get(line, -1)
		if recorded != expected:
			failures.append("line %d: expected %d hits, recorded %s"
					% [line, expected, "none" if recorded == -1 else str(recorded)])
	var function_hits := CoverageE2eLcov.script_records(content, COVERED_SCRIPT_SUFFIX, "FNDA:")
	for function: String in EXPECTED_FUNCTION_HITS:
		var expected_calls: int = EXPECTED_FUNCTION_HITS[function]
		var recorded_calls: int = function_hits.get(function, -1)
		if recorded_calls != expected_calls:
			failures.append("function %s: expected %d calls, recorded %s"
					% [function, expected_calls, "none" if recorded_calls == -1 else str(recorded_calls)])
	var branch_taken := CoverageE2eLcov.script_branches(content, COVERED_SCRIPT_SUFFIX)
	for arm: String in EXPECTED_BRANCH_TAKEN:
		var expected_taken: int = EXPECTED_BRANCH_TAKEN[arm]
		var recorded_taken: int = branch_taken.get(arm, -1)
		if recorded_taken != expected_taken:
			failures.append("branch %s: expected taken %d, recorded %s"
					% [arm, expected_taken, "none" if recorded_taken == -1 else str(recorded_taken)])
	if not failures.is_empty():
		return "wrong hit counts in '%s': %s" % [COVERED_SCRIPT_SUFFIX, "; ".join(failures)]
	var verified := [COVERED_SCRIPT_SUFFIX, recorded_hits, function_hits, branch_taken]
	print("gdUnit4 Coverage E2E: LCOV verified for '%s': lines %s, functions %s, branches %s" % verified)
	return ""
