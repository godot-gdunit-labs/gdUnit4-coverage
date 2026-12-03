extends GdUnitTestSuite
## Tests of the include/exclude path filters and of the script scan that
## decides which scripts coverage tracks (src/coverage/collector.*,
## src/integration/script_scanner.*), reached through
## [i]GdUnit4CoverageTestSupport[/i].

const SCAN_DIR := "res://coverage-reports/coverage_filter_test"

var _coverage: GdUnit4CoverageTestSupport


func before_test() -> void:
	_coverage = GdUnit4CoverageTestSupport.new()


func after_test() -> void:
	_remove_tree(SCAN_DIR)


func test_default_excludes_the_gdunit4_addon() -> void:
	assert_array(GdUnit4CoverageTestSupport.default_exclude_paths()).contains_exactly(["res://addons/gdUnit4/"])


func test_default_excludes_track_the_project_addons_and_tests() -> void:
	_coverage.set_exclude_filters(GdUnit4CoverageTestSupport.default_exclude_paths())

	_register("res://addons/my_addon/a.gd")
	_register("res://addons/gdUnit4/src/core/GdUnitTools.gd")
	_register("res://tests/a_test.gd")
	_register("res://src/a.gd")

	assert_dict(_tracked_scripts()) \
		.contains_keys(["res://addons/my_addon/a.gd", "res://tests/a_test.gd", "res://src/a.gd"]) \
		.not_contains_keys(["res://addons/gdUnit4/src/core/GdUnitTools.gd"])


func test_no_tracked_scripts_hint_names_the_active_filters() -> void:
	var include_setting := "gdunit4_coverage/filter/include_paths"
	var exclude_setting := "gdunit4_coverage/filter/exclude_paths"
	var previous_include: Variant = ProjectSettings.get_setting(include_setting)
	var previous_exclude: Variant = ProjectSettings.get_setting(exclude_setting)
	ProjectSettings.set_setting(include_setting, PackedStringArray(["res://src/"]))
	ProjectSettings.set_setting(exclude_setting, PackedStringArray(["res://addons/", "res://tests/"]))
	var hint := GdUnit4CoverageTestSupport.no_tracked_scripts_hint()
	ProjectSettings.set_setting(include_setting, previous_include)
	ProjectSettings.set_setting(exclude_setting, previous_exclude)

	assert_str(hint) \
		.contains("No script was tracked") \
		.contains("include_paths: [res://src/]") \
		.contains("exclude_paths: [res://addons/, res://tests/]") \
		.contains("Project Settings > Gdunit4 Coverage > Filter")


func test_plugin_folder_is_never_tracked() -> void:
	# A project that measures its own addons replaces the default excludes.
	_coverage.set_include_filters(PackedStringArray(["res://addons/"]))
	_coverage.set_exclude_filters(PackedStringArray(["res://addons/gdUnit4/test/"]))

	_register("res://addons/gdunit4_coverage/GdUnit4CoverageApi.gd")
	_register("res://addons/gdunit4_coverage_extra/a.gd")
	_register("res://addons/gdUnit4/src/core/GdUnitTools.gd")

	var tracked := _tracked_scripts()
	assert_dict(tracked).contains_keys(["res://addons/gdunit4_coverage_extra/a.gd", "res://addons/gdUnit4/src/core/GdUnitTools.gd"])
	assert_dict(tracked).not_contains_keys(["res://addons/gdunit4_coverage/GdUnit4CoverageApi.gd"])


func test_exclude_filter_matches_whole_path_segments() -> void:
	_coverage.set_exclude_filters(PackedStringArray(["res://src"]))

	_register("res://src/a.gd")
	_register("res://src_old/a.gd")

	assert_dict(_tracked_scripts()).contains_keys(["res://src_old/a.gd"]).not_contains_keys(["res://src/a.gd"])


func test_exclude_filter_with_trailing_slash() -> void:
	_coverage.set_exclude_filters(PackedStringArray(["res://addons/"]))

	_register("res://addons/x/plugin.gd")
	_register("res://addons_extra/a.gd")

	assert_dict(_tracked_scripts()).contains_keys(["res://addons_extra/a.gd"]).not_contains_keys(["res://addons/x/plugin.gd"])


func test_include_filter_matches_whole_path_segments() -> void:
	_coverage.set_include_filters(PackedStringArray(["res://src"]))

	_register("res://src/a.gd")
	_register("res://src_old/a.gd")

	assert_dict(_tracked_scripts()).contains_keys(["res://src/a.gd"]).not_contains_keys(["res://src_old/a.gd"])


func test_include_filter_matches_single_file() -> void:
	_coverage.set_include_filters(PackedStringArray(["res://src/a.gd"]))

	_register("res://src/a.gd")
	_register("res://src/a.gdx.gd")

	assert_dict(_tracked_scripts()).contains_keys(["res://src/a.gd"]).not_contains_keys(["res://src/a.gdx.gd"])


func test_exclude_wins_over_include() -> void:
	_coverage.set_include_filters(PackedStringArray(["res://src/"]))
	_coverage.set_exclude_filters(PackedStringArray(["res://src/generated"]))

	_register("res://src/a.gd")
	_register("res://src/generated/b.gd")

	assert_dict(_tracked_scripts()).contains_keys(["res://src/a.gd"]).not_contains_keys(["res://src/generated/b.gd"])


func test_scan_skips_gdignore_nested_projects_and_excluded_directories() -> void:
	_write(SCAN_DIR + "/a.gd")
	_write(SCAN_DIR + "/sub/b.gd")
	_write(SCAN_DIR + "/sub/readme.txt")
	_write(SCAN_DIR + "/ignored/.gdignore")
	_write(SCAN_DIR + "/ignored/c.gd")
	_write(SCAN_DIR + "/nested_project/project.godot")
	_write(SCAN_DIR + "/nested_project/d.gd")
	_write(SCAN_DIR + "/excluded/e.gd")
	_coverage.set_exclude_filters(PackedStringArray([SCAN_DIR + "/excluded"]))

	var scripts: PackedStringArray = _coverage.find_tracked_scripts(SCAN_DIR)

	scripts.sort()
	assert_array(scripts).is_equal(PackedStringArray([SCAN_DIR + "/a.gd", SCAN_DIR + "/sub/b.gd"]))


func _register(script_path: String) -> void:
	_coverage.register_script(script_path, PackedInt32Array([1]))


func _tracked_scripts() -> Dictionary:
	var summary: Dictionary = _coverage.get_summary()
	return summary["scripts"]


func _write(path: String) -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(path.get_base_dir()))
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.store_string("extends RefCounted\n")
	file.close()


func _remove_tree(path: String) -> void:
	if not DirAccess.dir_exists_absolute(path):
		return
	for dir in DirAccess.get_directories_at(path):
		_remove_tree(path.path_join(dir))
	var dir_access := DirAccess.open(path)
	dir_access.set_include_hidden(true)
	for file in dir_access.get_files():
		DirAccess.remove_absolute(ProjectSettings.globalize_path(path.path_join(file)))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
