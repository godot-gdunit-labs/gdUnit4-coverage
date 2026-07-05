extends GdUnitTestSuite
## Unit and end-to-end tests of the native [GdUnit4CoverageRunner]
## (src/integration/coverage_runner.*).
##
## The end-to-end test reproduces the editor flow with a bare [GdUnitTcpServer]
## (NOT GdUnitServer - that would re-emit the spawned runner's events into this
## outer test session): it spawns the real gdcov binary on a single demo test
## and verifies the events stream back until SESSION_CLOSE.

# One-shot session-mode file (settings::SESSION_MODE_FILE).
const SESSION_MODE_FILE := "user://coverage/session_mode.cfg"
# gdUnit4's editor test runner scene - the spawned runner's last argument.
const GDUNIT4_TEST_RUNNER := "res://addons/gdUnit4/src/core/runners/GdUnitTestRunner.tscn"
const SERVER_PORT_META := "gdunit_server_port"
const E2E_TIMEOUT_MS := 60 * 1000
const SEVERITY_WARNING := 1
const SEVERITY_ERROR := 2
const ARM_PROBE := "res://tests/resources/arm_probe.gd"

var _runner: GdUnit4CoverageRunner
var _messages: Array = []
var _saved_port_meta: Variant = null
var _saved_runner_config := PackedByteArray()
var _had_runner_config := false
var _dummy_gdcov_paths: Array[String] = []


func before_test() -> void:
	_runner = GdUnit4CoverageRunner.new()
	# User-facing problems arrive on the runner_message signal (the editor
	# presents them as toasts); collected here for assertions.
	_messages = []
	_runner.runner_message.connect(func(severity: int, message: String) -> void:
		_messages.append([severity, message]))
	_saved_port_meta = Engine.get_meta(SERVER_PORT_META) if Engine.has_meta(SERVER_PORT_META) else null
	_had_runner_config = FileAccess.file_exists(GdUnitRunnerConfig.CONFIG_FILE)
	if _had_runner_config:
		_saved_runner_config = FileAccess.get_file_as_bytes(GdUnitRunnerConfig.CONFIG_FILE)


func after_test() -> void:
	_runner.stop()
	if _saved_port_meta == null:
		if Engine.has_meta(SERVER_PORT_META):
			Engine.remove_meta(SERVER_PORT_META)
	else:
		Engine.set_meta(SERVER_PORT_META, _saved_port_meta)
	# execute() writes the shared runner config file - restore the pre-test state.
	if _had_runner_config:
		var file := FileAccess.open(GdUnitRunnerConfig.CONFIG_FILE, FileAccess.WRITE)
		file.store_buffer(_saved_runner_config)
		file.close()
	elif FileAccess.file_exists(GdUnitRunnerConfig.CONFIG_FILE):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(GdUnitRunnerConfig.CONFIG_FILE))
	# The session-mode tests write this one-shot file - never leave it behind.
	if FileAccess.file_exists(SESSION_MODE_FILE):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(SESSION_MODE_FILE))
	for path: String in _dummy_gdcov_paths:
		if FileAccess.file_exists(path):
			DirAccess.remove_absolute(path)
	_dummy_gdcov_paths.clear()


## Creates an empty placeholder file named user://<name> and returns its
## globalized path. The filename-based version guard never reads a gdcov
## binary's content, only its name, so an empty file is a legitimate stand-in
## for one in these tests. Removed automatically in after_test().
func _create_dummy_gdcov(name: String) -> String:
	var path := ProjectSettings.globalize_path("user://%s" % name)
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.close()
	_dummy_gdcov_paths.append(path)
	return path


func test_is_running_initially_false() -> void:
	assert_bool(_runner.is_running()).is_false()


func test_stop_without_running_process_is_noop() -> void:
	_runner.stop()
	_runner.stop()
	assert_bool(_runner.is_running()).is_false()


func test_resolve_gdcov_runner_without_active_server() -> void:
	if Engine.has_meta(SERVER_PORT_META):
		Engine.remove_meta(SERVER_PORT_META)

	assert_str(_runner.resolve_gdcov_runner()).is_empty()
	assert_array(_messages).contains([[SEVERITY_ERROR,
		"gdUnit4 Coverage: the gdUnit4 test server is not active. Open the gdUnit4 inspector and try again."]])


func test_resolve_gdcov_runner_without_path_setting() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	_runner.gdcov_path = ""

	assert_str(_runner.resolve_gdcov_runner()).is_empty()
	assert_array(_messages).contains([[SEVERITY_ERROR,
		"gdUnit4 Coverage: no gdcov runner configured - run \"Setup Coverage Runner\" or set 'Editor Settings > Gdunit4 Coverage > Runner > Gdcov Path'."]])


func test_resolve_gdcov_runner_with_missing_binary() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	_runner.gdcov_path = "res://does_not_exist/gdcov.exe"

	# The runner globalizes the configured path before checking it exists -
	# see coverage_runner.cpp resolve_gdcov_runner() - so the reported path
	# is the real OS path, not the res:// value that was set.
	var expected_path := ProjectSettings.globalize_path("res://does_not_exist/gdcov.exe")
	assert_str(_runner.resolve_gdcov_runner()).is_empty()
	assert_array(_messages).contains([[SEVERITY_ERROR,
		"gdUnit4 Coverage: gdcov runner not found at '%s'." % expected_path]])


## Without a connected listener the report must never be silent - it falls
## back to push_error (the bare CLI path).
func test_report_falls_back_to_push_error_without_listener() -> void:
	if Engine.has_meta(SERVER_PORT_META):
		Engine.remove_meta(SERVER_PORT_META)
	var unconnected_runner := GdUnit4CoverageRunner.new()

	# The abstract is_push_error declaration hides that the implementation is
	# a coroutine - the await IS required, the analyzer warning is a false positive.
	@warning_ignore("redundant_await")
	await assert_error(func() -> void: unconnected_runner.resolve_gdcov_runner()) \
		.is_push_error("gdUnit4 Coverage: the gdUnit4 test server is not active. Open the gdUnit4 inspector and try again.")


func test_resolve_gdcov_runner_with_valid_binary() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	var version_info := Engine.get_version_info()
	var dummy_path := _create_dummy_gdcov("gdcov-%d.%d-stable.exe" % [version_info["major"], version_info["minor"]])
	_runner.gdcov_path = dummy_path

	# The filename alone satisfies the version guard - its content (this is an
	# empty placeholder, not a real engine binary) is never read.
	assert_str(_runner.resolve_gdcov_runner()).is_equal(dummy_path)


## The version guard must reject a configured binary whose filename carries no
## gdcov-<version> prefix at all - unlike a spawn- or resource-based check, a
## filename-only guard has nothing else to fall back on.
func test_resolve_gdcov_runner_with_unversioned_filename() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	_runner.gdcov_path = ProjectSettings.globalize_path("res://project.godot")

	assert_str(_runner.resolve_gdcov_runner()).is_empty()
	assert_int(_messages.size()).is_equal(1)
	assert_int(_messages[0][0]).is_equal(SEVERITY_ERROR)
	assert_str(_messages[0][1]).contains("is not a version-named gdcov binary")


## The version guard must reject a gdcov binary named for a different Godot
## minor than the one currently running.
func test_resolve_gdcov_runner_with_wrong_version_filename() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	var dummy_path := _create_dummy_gdcov("gdcov-1.0-stable.exe")
	_runner.gdcov_path = dummy_path
	var version_info := Engine.get_version_info()

	assert_str(_runner.resolve_gdcov_runner()).is_empty()
	var expected_message := (
		"gdUnit4 Coverage: the gdcov runner at '%s' is named for Godot 1.0, but this project runs on Godot %d.%d" +
		" - gdcov must match the project's Godot minor exactly. Install the matching gdcov build."
	) % [dummy_path, version_info["major"], version_info["minor"]]
	assert_array(_messages).contains([[SEVERITY_ERROR, expected_message]])


func test_is_gdcov_version_compatible_with_matching_filename() -> void:
	var version_info := Engine.get_version_info()
	var dummy_path := _create_dummy_gdcov("gdcov-%d.%d-stable.exe" % [version_info["major"], version_info["minor"]])

	assert_bool(_runner.is_gdcov_version_compatible(dummy_path)).is_true()
	# A matching runner is silent: the check runs on every run start.
	assert_array(_messages).is_empty()


## A release candidate build of the running minor is compatible as well.
func test_is_gdcov_version_compatible_with_release_candidate_filename() -> void:
	var version_info := Engine.get_version_info()
	var dummy_path := _create_dummy_gdcov("gdcov-%d.%d-rc1.exe" % [version_info["major"], version_info["minor"]])

	assert_bool(_runner.is_gdcov_version_compatible(dummy_path)).is_true()
	assert_array(_messages).is_empty()


func test_save_runner_config() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	var config_path := "user://coverage_runner_test.cfg"

	# A plain (untyped) array must be accepted - the native runner normalizes
	# it to Array[GdUnitTestCase] before handing it to GdUnitRunnerConfig.
	var saved := _runner.save_runner_config([_demo_test_case()], config_path)

	assert_bool(saved).is_true()
	var config := GdUnitRunnerConfig.new()
	assert_bool(config.load_config(config_path).is_success()).is_true()
	assert_int(config.server_port()).is_equal(31_002)
	assert_int(config.test_cases().size()).is_equal(1)
	assert_str(config.test_cases()[0].test_name).is_equal("test_add")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(config_path))


func test_filter_gdscript_tests_skips_csharp_suites() -> void:
	var gd_test := _demo_test_case()
	var cs_test := GdUnitTestCase.from("res://tests/ExampleTest.cs", "res://tests/ExampleTest.cs", 8, "TestAdd")

	var tests := GdUnit4CoverageRunner.filter_gdscript_tests([cs_test, gd_test, cs_test])

	assert_array(tests).contains_exactly([gd_test])


func test_filter_gdscript_tests_keeps_gdscript_order() -> void:
	var first := GdUnitTestCase.from("res://tests/a_test.gd", "res://tests/a_test.gd", 3, "test_a")
	var second := GdUnitTestCase.from("res://tests/b_test.gd", "res://tests/b_test.gd", 4, "test_b")

	assert_array(GdUnit4CoverageRunner.filter_gdscript_tests([first, second])).contains_exactly([first, second])


func test_save_session_mode() -> void:
	assert_bool(_runner.save_session_mode(true)).is_true()
	assert_str(FileAccess.get_file_as_string(SESSION_MODE_FILE)).is_equal("partial")

	assert_bool(_runner.save_session_mode(false)).is_true()
	assert_str(FileAccess.get_file_as_string(SESSION_MODE_FILE)).is_equal("overall")


func test_remove_session_mode() -> void:
	_runner.save_session_mode(true)

	_runner.remove_session_mode()

	assert_bool(FileAccess.file_exists(SESSION_MODE_FILE)).is_false()
	# Removing a missing file is a no-op.
	_runner.remove_session_mode()


func test_native_consume_session_mode() -> void:
	_runner.save_session_mode(true)
	assert_bool(GdUnit4CoverageTestSupport.consume_session_mode()).is_true()
	# One-shot: consuming deletes the file ...
	assert_bool(FileAccess.file_exists(SESSION_MODE_FILE)).is_false()
	# ... and a missing file means overall.
	assert_bool(GdUnit4CoverageTestSupport.consume_session_mode()).is_false()

	_runner.save_session_mode(false)
	assert_bool(GdUnit4CoverageTestSupport.consume_session_mode()).is_false()


func test_build_arguments() -> void:
	var arguments := _runner.build_arguments()

	assert_bool(arguments.has("--no-window")).is_true()
	assert_bool(arguments.has("--path")).is_true()
	assert_bool(arguments.has("--log-file")).is_true()
	assert_bool(arguments.has("-d")).is_true()
	assert_bool(arguments.has("--ignore-error-breaks")).is_true()
	# The scene, then the coverage marker as a user argument gdUnit4 never sees.
	assert_str(arguments[arguments.size() - 3]).is_equal(GDUNIT4_TEST_RUNNER)
	assert_str(arguments[arguments.size() - 2]).is_equal("--")
	assert_str(arguments[arguments.size() - 1]).is_equal("--gdunit4-coverage")


func test_execute_without_tests_does_not_spawn() -> void:
	Engine.set_meta(SERVER_PORT_META, 31_002)
	var version_info := Engine.get_version_info()
	var dummy_path := _create_dummy_gdcov("gdcov-%d.%d-stable.exe" % [version_info["major"], version_info["minor"]])
	_runner.gdcov_path = dummy_path

	_runner.execute([], true)

	assert_bool(_runner.is_running()).is_false()
	assert_array(_messages).contains([[SEVERITY_WARNING, "gdUnit4 Coverage: no tests found to run."]])


## Coverage code runs only in a run started for coverage: a gdcov process
## without the '-- --gdunit4-coverage' marker arms nothing, one with it arms
## when the extension loads and records lines that run before any session.
func test_coverage_arms_only_for_an_explicit_coverage_run() -> void:
	var gdcov_path := _gdcov_binary(".exe" if OS.get_name() == "Windows" else "")
	if not FileAccess.file_exists(gdcov_path):
		push_warning("Skipping test_coverage_arms_only_for_an_explicit_coverage_run: no gdcov binary for this Godot minor in '%s'." % ProjectSettings.globalize_path("res://bin"))
		return

	var plain_run := _run_arm_probe(gdcov_path, [])
	var coverage_run := _run_arm_probe(gdcov_path, ["--", "--gdunit4-coverage"])

	assert_bool(plain_run.get("armed", true)).is_false()
	assert_int(int(plain_run.get("hits", -1))).is_equal(0)
	# The session hook of a plain run returns at once, inactive and silent.
	assert_bool(plain_run.get("hook_active", true)).is_false()
	assert_str(plain_run.get("hook_message", "missing")).is_empty()
	assert_bool(coverage_run.get("armed", false)).is_true()
	assert_int(int(coverage_run.get("hits", 0))).is_greater(0)
	assert_bool(coverage_run.get("hook_active", false)).is_true()


## Full round trip on the real gdcov binary: spawn, stream events over a bare
## TCP server, receive SESSION_CLOSE, terminate the runner.
func test_execute_end_to_end() -> void:
	if _is_on_coverage_runner():
		# Never spawn a nested gdcov run from inside a coverage run - it would
		# overwrite the shared runner config of the outer session.
		return
	if Engine.is_editor_hint():
		# The inspector's "Debug Tests" executes suites inside the editor
		# process - spawning a real gdcov run there doubles the test session
		# and juggles the shared runner config and server-port meta mid-run.
		# The spawn round trip is covered by CLI runs and the editor E2E.
		return
	var gdcov_path := _gdcov_binary(".exe")
	if not FileAccess.file_exists(gdcov_path):
		push_warning("Skipping test_execute_end_to_end: no gdcov .exe binary for this Godot minor in '%s'." % ProjectSettings.globalize_path("res://bin"))
		return

	var server: GdUnitTcpServer = auto_free(GdUnitTcpServer.new())
	add_child(server)
	var start_result := server.start()
	assert_bool(start_result.is_success()).is_true()
	Engine.set_meta(SERVER_PORT_META, start_result.value())
	_runner.gdcov_path = gdcov_path

	var received_event_types: Array[int] = []
	var session_closed := [false]
	server.rpc_data.connect(func(rpc_data: RPC) -> void:
		if rpc_data is RPCGdUnitEvent:
			var event: GdUnitEvent = rpc_data.event()
			received_event_types.append(event.type())
			if event.type() == GdUnitEvent.SESSION_CLOSE:
				session_closed[0] = true
				# Disconnect the client, otherwise the spawned runner waits
				# forever for the server to close the session.
				server.stop()
	)

	_runner.execute([_demo_test_case()], true)
	assert_bool(_runner.is_running()).is_true()

	var deadline := Time.get_ticks_msec() + E2E_TIMEOUT_MS
	while not session_closed[0] and Time.get_ticks_msec() < deadline:
		await get_tree().process_frame
	_runner.stop()

	assert_bool(session_closed[0]) \
		.override_failure_message("The spawned gdcov runner did not stream SESSION_CLOSE within %d ms." % E2E_TIMEOUT_MS) \
		.is_true()
	assert_array(received_event_types).contains(GdUnitEvent.SESSION_START, GdUnitEvent.SESSION_CLOSE)
	assert_bool(_runner.is_running()).is_false()


func _demo_test_case() -> GdUnitTestCase:
	return GdUnitTestCase.from("res://tests/demo_test.gd", "res://tests/demo_test.gd", 6, "test_add")


## The newest gdcov binary in res://bin for the running Godot minor, named
## like a release ("gdcov-4.7.2-stable", "gdcov-4.8-rc1.exe"), or an empty
## string when there is none.
func _gdcov_binary(extension: String) -> String:
	var version_info := Engine.get_version_info()
	var regex := RegEx.create_from_string(
		"^gdcov-%d\\.%d(\\.\\d+)?-[a-z0-9]+%s$" % [version_info["major"], version_info["minor"], extension.replace(".", "\\.")]
	)
	var newest := ""
	if not DirAccess.dir_exists_absolute("res://bin"):
		return newest
	for file_name in DirAccess.get_files_at("res://bin"):
		if regex.search(file_name) != null and (newest.is_empty() or file_name.naturalnocasecmp_to(newest) > 0):
			newest = file_name
	return "" if newest.is_empty() else ProjectSettings.globalize_path("res://bin/" + newest)


## Runs the arm probe in its own gdcov process and returns what it printed.
func _run_arm_probe(gdcov_path: String, extra_arguments: Array) -> Dictionary:
	var arguments := PackedStringArray(["--path", ProjectSettings.globalize_path("res://"), "--headless", "-d", "--ignore-error-breaks", "-s", ARM_PROBE])
	arguments.append_array(PackedStringArray(extra_arguments))
	var output: Array = []
	OS.execute(gdcov_path, arguments, output, true)
	for line in "\n".join(output).split("\n"):
		if line.begins_with("ARM_PROBE "):
			var parsed: Variant = JSON.parse_string(line.trim_prefix("ARM_PROBE "))
			return parsed if parsed is Dictionary else {}
	return {}


func _is_on_coverage_runner() -> bool:
	return OS.get_cmdline_user_args().has("--gdunit4-coverage")
