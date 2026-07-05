extends GdUnitTestSuite
## Tests of the [GdUnit4CoverageApi] GDScript wrapper around the native
## [i]GdUnit4Coverage[/i] singleton. Read-only calls only: the singleton
## collects this very test session's coverage when it runs on gdcov.


func test_extension_is_available() -> void:
	assert_bool(GdUnit4CoverageApi.is_available()).is_true()


func test_version_matches_plugin_cfg() -> void:
	var plugin_cfg := ConfigFile.new()
	assert_int(plugin_cfg.load("res://addons/gdunit4_coverage/plugin.cfg")).is_equal(OK)

	assert_str(GdUnit4CoverageApi.get_version()).is_equal(plugin_cfg.get_value("plugin", "version"))


func test_summary_has_all_keys() -> void:
	assert_dict(GdUnit4CoverageApi.get_summary()).contains_keys(["lines_found", "lines_hit", "coverage_percent", "scripts"])


func test_script_coverage_of_unknown_script_is_empty() -> void:
	assert_dict(GdUnit4CoverageApi.get_script_coverage("res://does_not_exist.gd")).is_empty()


func test_export_to_empty_path_fails() -> void:
	assert_int(GdUnit4CoverageApi.export_lcov("")).is_equal(ERR_INVALID_PARAMETER)
	assert_int(GdUnit4CoverageApi.export_lcov_merged("")).is_equal(ERR_INVALID_PARAMETER)


func test_load_lcov_of_missing_file_is_empty() -> void:
	assert_dict(GdUnit4CoverageApi.load_lcov("res://does_not_exist.lcov")).is_empty()


func test_summary_includes_the_lines_executed_so_far(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	# The coverage of this very session is readable while it runs, not only
	# after the session hook exported it.
	var summary := GdUnit4CoverageApi.get_summary()

	assert_int(summary.get("lines_hit", 0)).is_greater(0)


func test_legacy_recording_api_is_gone() -> void:
	var coverage := Engine.get_singleton(GdUnit4CoverageApi.SINGLETON_NAME)

	for method: String in ["enable", "disable", "is_enabled", "register_script", "record_line", "analyze_branches"]:
		assert_bool(coverage.has_method(method)).override_failure_message("'%s' still bound" % method).is_false()


#region documented examples
# The following tests verify the examples of docs/API.md
func test_doc_is_available() -> void:
	if not GdUnit4CoverageApi.is_available():
		print("gdUnit4 Coverage extension is not loaded")

	assert_bool(GdUnit4CoverageApi.is_available()).is_true()


func test_doc_get_summary() -> void:
	var summary := GdUnit4CoverageApi.get_summary()
	var line := "Coverage: %d/%d lines (%.1f%%)" % [
		summary.get("lines_hit", 0),
		summary.get("lines_found", 0),
		summary.get("coverage_percent", 0.0),
	]

	assert_str(line).starts_with("Coverage: ")


func test_doc_load_lcov() -> void:
	var path := "user://coverage/api_doc_example.lcov"
	var support := GdUnit4CoverageTestSupport.new()
	support.register_script("res://src/a.gd", PackedInt32Array([1, 2]))
	support.record_line("res://src/a.gd", 1)
	assert_int(support.export_lcov(path)).is_equal(OK)

	var report := GdUnit4CoverageApi.load_lcov(path)
	var lines: Array[String] = []
	for script_path: String in report:
		lines.append("%s: %d lines" % [script_path, report[script_path]["lines"].size()])

	assert_array(lines).contains_exactly(["res://src/a.gd: 2 lines"])
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
#endregion


func _is_coverage_session() -> bool:
	return Engine.get_singleton(GdUnit4CoverageApi.SINGLETON_NAME).call("is_armed")


#region documented examples
# The following tests verify the examples of docs/EXAMPLES.md and docs/USAGE.md
func test_doc_summary_from_a_test_suite() -> void:
	var summary := GdUnit4CoverageApi.get_summary()
	var line := "Coverage so far: %d/%d lines (%.1f%%)" % [
		summary.get("lines_hit", 0),
		summary.get("lines_found", 0),
		summary.get("coverage_percent", 0.0),
	]

	assert_str(line).starts_with("Coverage so far: ")


func test_doc_extra_export_and_merge() -> void:
	var err := GdUnit4CoverageApi.export_lcov("user://coverage/extra.lcov")
	if err != OK:
		push_error("LCOV export failed: %s" % error_string(err))
	GdUnit4CoverageApi.export_lcov_merged("user://coverage/extra.lcov")

	assert_int(err).is_equal(OK)
	assert_bool(FileAccess.file_exists("user://coverage/extra.lcov")).is_true()
	DirAccess.remove_absolute(ProjectSettings.globalize_path("user://coverage/extra.lcov"))
#endregion
