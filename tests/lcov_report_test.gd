extends GdUnitTestSuite
## Tests of the LCOV export, the merge of partial runs and the
## LCOV parser (src/coverage/reporter.*, src/coverage/lcov_parser.*), reached
## through [i]GdUnit4CoverageTestSupport[/i] and the read-only
## [i]GdUnit4CoverageApi.load_lcov[/i].
##
## The test support owns a private collector, away from the engine singleton
## that collects this very test session's coverage when it runs on gdcov.

const REPORT_DIR := "res://coverage-reports/lcov_report_test"
const LCOV_PATH := REPORT_DIR + "/report.lcov"
const SCRIPT_A := "res://src/a.gd"
const SCRIPT_B := "res://src/b.gd"
const SCRIPT_C := "res://src/c.gd"
const CLAMP_SOURCE := "func clamp_value(value: int) -> int:\n\tif value > 10:\n\t\tvalue = 10\n\treturn value\n"

var _coverage: GdUnit4CoverageTestSupport


func before_test() -> void:
	_coverage = GdUnit4CoverageTestSupport.new()
	_coverage.set_exclude_filters(PackedStringArray(["res://addons/"]))
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(REPORT_DIR))


func after_test() -> void:
	for file in DirAccess.get_files_at(REPORT_DIR):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(REPORT_DIR.path_join(file)))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(REPORT_DIR))


func test_export_writes_line_records() -> void:
	_register(SCRIPT_A, [1, 2, 3])
	_record(SCRIPT_A, [1, 2, 2])

	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:1,1\n").contains("DA:2,2\n").contains("DA:3,0\n")
	assert_str(block).contains("LF:3\n").contains("LH:2\n").ends_with("end_of_record\n")


func test_export_replaces_the_report_without_leftovers() -> void:
	_register(SCRIPT_A, [1])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)
	_record(SCRIPT_A, [1])

	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	assert_str(FileAccess.get_file_as_string(LCOV_PATH)).contains("DA:1,1\n")
	assert_bool(FileAccess.file_exists(LCOV_PATH + ".tmp")).is_false()


func test_export_creates_missing_directories() -> void:
	var nested_path := REPORT_DIR + "/nested/report.lcov"
	_register(SCRIPT_A, [1])

	assert_int(_coverage.export_lcov(nested_path)).is_equal(OK)

	assert_bool(FileAccess.file_exists(nested_path)).is_true()
	DirAccess.remove_absolute(ProjectSettings.globalize_path(nested_path))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(REPORT_DIR + "/nested"))


func test_export_to_empty_path_fails() -> void:
	assert_int(_coverage.export_lcov("")).is_equal(ERR_INVALID_PARAMETER)


func test_excluded_scripts_are_not_recorded() -> void:
	_register(SCRIPT_A, [1])
	_register("res://addons/x/plugin.gd", [1])
	_record("res://addons/x/plugin.gd", [1])

	var summary: Dictionary = _coverage.get_summary()

	assert_dict(summary["scripts"]).contains_keys([SCRIPT_A]).not_contains_keys(["res://addons/x/plugin.gd"])


func test_merge_keeps_untouched_records_verbatim() -> void:
	_register(SCRIPT_A, [1, 2, 3])
	_register(SCRIPT_B, [1, 2])
	_record(SCRIPT_A, [1, 2])
	_record(SCRIPT_B, [1])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)
	var baseline_a := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")

	_new_session()
	_register(SCRIPT_A, [1, 2, 3])
	_register(SCRIPT_B, [1, 2])
	_record(SCRIPT_B, [2])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var content := FileAccess.get_file_as_string(LCOV_PATH)
	assert_str(_script_block(content, "src/a.gd")).is_equal(baseline_a)
	# b.gd was touched again: the earlier hit of line 1 survives the merge.
	assert_str(_script_block(content, "src/b.gd")).contains("DA:1,1\n").contains("DA:2,1\n").contains("LH:2\n")


func test_merge_keeps_the_higher_count_per_line() -> void:
	_register(SCRIPT_A, [1, 2, 3])
	_record(SCRIPT_A, [1, 1, 1, 2])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	_new_session()
	_register(SCRIPT_A, [1, 2, 3])
	_record(SCRIPT_A, [1, 3, 3])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:1,3\n").contains("DA:2,1\n").contains("DA:3,2\n").contains("LH:3\n")


func test_merge_remeasures_a_script_whose_lines_changed() -> void:
	_register(SCRIPT_A, [1, 2, 3])
	_record(SCRIPT_A, [1, 2])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	_new_session()
	_register(SCRIPT_A, [1, 2, 4])
	_record(SCRIPT_A, [4])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:1,0\n").contains("DA:2,0\n").contains("DA:4,1\n").not_contains("DA:3,")


func test_merge_remeasures_an_untouched_script_whose_lines_changed() -> void:
	_register(SCRIPT_A, [1, 2, 3])
	_record(SCRIPT_A, [1, 2])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	_new_session()
	_register(SCRIPT_A, [1, 2, 4])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:1,0\n").contains("DA:4,0\n").contains("LH:0\n").not_contains("DA:3,")


func test_match_arms_keep_their_pattern_number() -> void:
	_coverage.register_source(SCRIPT_A, "\n".join([
		"func name_of(x: int) -> String:",
		"	match x:",
		"		0:",
		"			return \"zero\"",
		"		1: return \"one\"",
		"		_:",
		"			return \"many\"",
	]))
	_record(SCRIPT_A, [2, 4])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("BRDA:2,0,0,1\n").contains("BRDA:2,0,2,0\n").not_contains("BRDA:2,0,1,").contains("BRF:2\n")


## LCOV consumers such as genhtml expect the FN line of a function to be a
## line record: the 'func' line is reported with the function's call count.
func test_function_declaration_line_reports_its_call_count() -> void:
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 4, 2, 4])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("FN:1,clamp_value\n").contains("FNDA:2,clamp_value\n").contains("DA:1,2\n").contains("LF:4\n").contains("LH:3\n")
	var summary: Dictionary = _coverage.get_summary()
	assert_int(summary["lines_found"]).is_equal(4)
	assert_int(summary["lines_hit"]).is_equal(3)


func test_function_declaration_line_of_an_uncalled_function_is_not_hit() -> void:
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:1,0\n").contains("LF:4\n").contains("LH:0\n")


## The reported declaration lines must not make an unchanged script look
## changed, or a partial run would drop the earlier hits.
func test_merge_keeps_earlier_hits_of_a_script_with_functions() -> void:
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 3, 4])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	_new_session()
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 4])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:1,1\n").contains("DA:3,1\n").contains("LH:4\n")


func test_merge_keeps_branch_arms_taken_earlier() -> void:
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 3, 4])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	_new_session()
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 4])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("BRDA:2,0,0,1\n").contains("BRDA:2,0,1,1\n").contains("BRH:2\n")


func test_implicit_false_arm_is_branch_hits_minus_true_arm_hits() -> void:
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 2, 2, 3, 4, 4, 4])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("DA:2,3\n").contains("BRDA:2,0,0,1\n").contains("BRDA:2,0,1,2\n").contains("BRH:2\n")


func test_implicit_false_arm_not_taken() -> void:
	_coverage.register_source(SCRIPT_A, CLAMP_SOURCE)
	_record(SCRIPT_A, [2, 2, 3, 3, 4, 4])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var block := _script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")
	assert_str(block).contains("BRDA:2,0,0,2\n").contains("BRDA:2,0,1,0\n").contains("BRH:1\n")


func test_merge_drops_unregistered_and_adds_new_scripts() -> void:
	_register(SCRIPT_A, [1, 2, 3])
	_register(SCRIPT_B, [1, 2])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	_new_session()
	_register(SCRIPT_A, [1, 2, 3])
	_register(SCRIPT_C, [1])
	_record(SCRIPT_A, [3])
	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	var content := FileAccess.get_file_as_string(LCOV_PATH)
	assert_str(content).not_contains("src/b.gd")
	assert_str(_script_block(content, "src/c.gd")).contains("DA:1,0\n")
	assert_str(_script_block(content, "src/a.gd")).contains("DA:3,1\n").contains("DA:1,0\n")


func test_merge_without_prior_report_exports() -> void:
	_register(SCRIPT_A, [1, 2])
	_record(SCRIPT_A, [1])

	assert_int(_coverage.export_lcov_merged(LCOV_PATH)).is_equal(OK)

	assert_str(_script_block(FileAccess.get_file_as_string(LCOV_PATH), "src/a.gd")).contains("DA:1,1\n").contains("LH:1\n")


func test_load_lcov_parses_lines_functions_and_branches() -> void:
	var file := FileAccess.open(LCOV_PATH, FileAccess.WRITE)
	file.store_string("\n".join([
		"TN:",
		"SF:" + ProjectSettings.globalize_path(SCRIPT_A),
		"FN:4,run",
		"FNDA:3,run",
		"FNF:1",
		"FNH:1",
		"BRDA:5,0,0,2",
		"BRDA:5,0,1,-",
		"BRF:2",
		"BRH:1",
		"DA:5,3",
		"DA:6,0",
		"LF:2",
		"LH:1",
		"end_of_record",
		"",
	]))
	file.close()

	var report: Dictionary = GdUnit4CoverageApi.load_lcov(LCOV_PATH)

	assert_dict(report).contains_keys([SCRIPT_A])
	var script: Dictionary = report[SCRIPT_A]
	assert_dict(script["lines"]).is_equal({ 5: 3, 6: 0 })
	assert_dict(script["functions"]).is_equal({ "run": { "line": 4, "calls": 3 } })
	assert_array(script["branches"][5]).is_equal(PackedInt64Array([2, 0]))


func test_load_lcov_reads_lcov2_function_records() -> void:
	var file := FileAccess.open(LCOV_PATH, FileAccess.WRITE)
	file.store_string("\n".join([
		"SF:" + ProjectSettings.globalize_path(SCRIPT_A),
		"FN:3,9,run",
		"FNDA:4,run",
		"end_of_record",
	]))
	file.close()

	var report: Dictionary = GdUnit4CoverageApi.load_lcov(LCOV_PATH)

	assert_dict(report[SCRIPT_A]["functions"]).is_equal({ "run": { "line": 3, "calls": 4 } })


func test_load_lcov_orders_arms_by_number_and_completes_a_cut_off_record() -> void:
	var file := FileAccess.open(LCOV_PATH, FileAccess.WRITE)
	file.store_string("\n".join([
		"SF:" + ProjectSettings.globalize_path(SCRIPT_A),
		"BRDA:5,0,2,4",
		"BRDA:5,0,0,1",
		"DA:5,5",
	]))
	file.close()

	var report: Dictionary = GdUnit4CoverageApi.load_lcov(LCOV_PATH)

	assert_dict(report[SCRIPT_A]["lines"]).is_equal({ 5: 5 })
	assert_array(report[SCRIPT_A]["branches"][5]).is_equal(PackedInt64Array([1, 4]))


func test_load_lcov_of_missing_file_is_empty() -> void:
	assert_dict(GdUnit4CoverageApi.load_lcov(REPORT_DIR + "/missing.lcov")).is_empty()


func test_export_and_load_round_trip() -> void:
	_register(SCRIPT_A, [1, 2])
	_record(SCRIPT_A, [2, 2])
	assert_int(_coverage.export_lcov(LCOV_PATH)).is_equal(OK)

	var report: Dictionary = GdUnit4CoverageApi.load_lcov(LCOV_PATH)

	assert_dict(report[SCRIPT_A]["lines"]).is_equal({ 1: 0, 2: 2 })


func test_report_percent_of_nothing_to_measure_is_no_data() -> void:
	assert_float(GdUnit4CoverageTestSupport.report_percent(0, 0)).is_less(0.0)
	assert_float(GdUnit4CoverageTestSupport.report_percent(1, 4)).is_equal(25.0)
	assert_float(GdUnit4CoverageTestSupport.report_percent(0, 4)).is_equal(0.0)


func test_report_delta_compares_the_shown_values() -> void:
	assert_str(GdUnit4CoverageTestSupport.report_delta(52.6, 53.8)).is_equal("+1.2")
	assert_str(GdUnit4CoverageTestSupport.report_delta(40.0, 39.6)).is_equal("-0.4")
	assert_str(GdUnit4CoverageTestSupport.report_delta(50.0, 52.0)).is_equal("+2.0")
	# 50.04 and 50.01 both show as 50.0%.
	assert_str(GdUnit4CoverageTestSupport.report_delta(50.04, 50.01)).is_equal("±0.0")
	assert_str(GdUnit4CoverageTestSupport.report_delta(-1.0, 50.0)).is_empty()


func _new_session() -> void:
	_coverage.reset()


func _register(script_path: String, lines: Array[int]) -> void:
	_coverage.register_script(script_path, PackedInt32Array(lines))


func _record(script_path: String, lines: Array[int]) -> void:
	for line in lines:
		_coverage.record_line(script_path, line)


## Extracts one script's record ("TN:" through "end_of_record") from the
## tracefile content, matching the SF path by suffix.
func _script_block(content: String, path_suffix: String) -> String:
	var block := ""
	var pending_tn := ""
	var in_block := false
	for line in content.split("\n"):
		if line.begins_with("TN:"):
			pending_tn = line + "\n"
			continue
		if line.begins_with("SF:"):
			in_block = line.replace("\\", "/").ends_with(path_suffix)
			if in_block:
				block = pending_tn
		if in_block:
			block += line + "\n"
			if line == "end_of_record":
				return block
	return block
