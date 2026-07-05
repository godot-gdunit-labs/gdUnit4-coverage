extends GdUnitTestSuite
## Tests of the line recorder behind the gdcov coverage line hook
## (src/integration/line_hit_recorder.*).
##
## The hook tests read the running session's recorder and only run in a
## coverage session on the gdcov runner. The replay tests use a private table
## and run everywhere.

const TARGET_PATH := "res://tests/resources/line_hit_target.gd"
const INLINE_TARGET_PATH := "res://tests/resources/inline_bodies_target.gd"
const DECLARATIONS_TARGET_PATH := "res://tests/resources/declaration_lines_target.gd"
const LAMBDA_TARGET_PATH := "res://tests/resources/lambda_bodies_target.gd"
const MEMBERS_TARGET_PATH := "res://tests/resources/member_variables_target.gd"
const ACCESSORS_TARGET_PATH := "res://tests/resources/accessor_signature_target.gd"
const SCRIPT_A := "res://src/a.gd"
const SCRIPT_B := "res://src/b.gd"
const THREADS := 4
const CALLS_PER_THREAD := 2000


func test_hook_counts_every_line_executed_on_several_threads(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	var target: RefCounted = load(TARGET_PATH).new()
	var before := _recorded_hits()

	var threads: Array[Thread] = []
	for i in THREADS:
		var thread := Thread.new()
		thread.start(_call_compute.bind(target))
		threads.append(thread)
	for thread in threads:
		thread.wait_to_finish()

	var after := _recorded_hits()
	var expected := THREADS * CALLS_PER_THREAD
	for line: int in [6, 7, 8, 10]:
		assert_int(after.get(line, 0) - before.get(line, 0)).is_equal(expected)
	assert_dict(after).not_contains_keys([9, 14])


func test_hook_counts_bodies_on_the_block_line(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	var target: RefCounted = load(INLINE_TARGET_PATH).new()
	var before := _recorded_hits(INLINE_TARGET_PATH)

	for i in 3:
		target.call("inline_body")
	for x: int in [5, -5, -5]:
		target.call("sign_of", x)
	for x: int in [-1, -1, 1]:
		target.call("inline_else", x)
	for x: int in [0, 1, 2]:
		target.call("name_of", x)

	var after := _recorded_hits(INLINE_TARGET_PATH)
	# line: expected executions - 'func ...: return' and 'else: return' count
	# their body only, so they measure the call and the taken arm exactly.
	var expected := { 5: 3, 10: 1, 12: 2, 17: 1, 18: 2, 24: 1, 27: 1 }
	for line: int in expected:
		assert_int(after.get(line, 0) - before.get(line, 0)).is_equal(expected[line])
	# '1: return "one"' fires for both tests of the pattern (x = 1, x = 2) plus
	# its body once: the taken arm cannot be read from it, so it is no arm.
	assert_int(after.get(25, 0) - before.get(25, 0)).is_equal(3)


func test_hook_fires_for_every_candidate_line(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	# Member and local declarations without a value and the 'match' wildcard
	# are candidates too: the VM must report them, or they would stay uncovered.
	var target: RefCounted = load(DECLARATIONS_TARGET_PATH).new()
	target.call("pick", 0)
	target.call("pick", 1)

	var candidates := GdUnit4CoverageTestSupport.analyze_candidate_lines(FileAccess.get_file_as_string(DECLARATIONS_TARGET_PATH))
	var hits := _recorded_hits(DECLARATIONS_TARGET_PATH)
	assert_array(Array(candidates)).contains_exactly([4, 5, 6, 7, 12, 13, 14, 15, 16, 17, 18])
	for line: int in candidates:
		assert_int(hits.get(line, 0)).override_failure_message("line %d not reported" % line).is_greater(0)


func test_hook_counts_multiline_lambda_body_lines(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	# Lambda bodies inside the brackets of a call fire on their own lines.
	var target: RefCounted = load(LAMBDA_TARGET_PATH).new()
	var before := _recorded_hits(LAMBDA_TARGET_PATH)

	target.call("doubled", [1, 2, 3])
	target.call("call_nested")

	var after := _recorded_hits(LAMBDA_TARGET_PATH)
	# line: expected executions
	var expected := { 6: 1, 7: 3, 8: 3, 13: 1, 14: 1, 15: 2, 16: 1, 17: 2, 18: 2, 20: 1 }
	for line: int in expected:
		assert_int(after.get(line, 0) - before.get(line, 0)).override_failure_message("line %d" % line).is_equal(expected[line])
	var candidates := GdUnit4CoverageTestSupport.analyze_candidate_lines(FileAccess.get_file_as_string(LAMBDA_TARGET_PATH))
	assert_array(Array(candidates)).contains_exactly(expected.keys())


func test_hook_fires_for_member_variables_only_with_code(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	# 'var x' and 'var x: Variant' without a value compile to no code.
	var target: RefCounted = load(MEMBERS_TARGET_PATH).new()
	target.call("read")

	var candidates := GdUnit4CoverageTestSupport.analyze_candidate_lines(FileAccess.get_file_as_string(MEMBERS_TARGET_PATH))
	var hits := _recorded_hits(MEMBERS_TARGET_PATH)
	assert_array(Array(candidates)).contains_exactly([6, 7, 8, 12, 13, 14, 15])
	for line: int in candidates:
		assert_int(hits.get(line, 0)).override_failure_message("line %d not reported" % line).is_greater(0)
	assert_dict(hits).not_contains_keys([4, 5])


func test_hook_fires_for_accessor_bodies_and_multiline_signature_locals(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	# 'get:' and 'set(value):' never fire, like a function signature; the locals
	# of a function with a multiline signature do.
	var target: RefCounted = load(ACCESSORS_TARGET_PATH).new()
	target.set("value", 3)
	target.get("value")
	target.get("inline_value")
	target.call("add", 1)

	var candidates := GdUnit4CoverageTestSupport.analyze_candidate_lines(FileAccess.get_file_as_string(ACCESSORS_TARGET_PATH))
	var hits := _recorded_hits(ACCESSORS_TARGET_PATH)
	assert_array(Array(candidates)).contains_exactly([4, 6, 8, 9, 10, 11, 17, 18, 19])
	for line: int in candidates:
		assert_int(hits.get(line, 0)).override_failure_message("line %d not reported" % line).is_greater(0)


func test_tracking_is_armed_at_engine_start(
		_do_skip := not _is_coverage_session(),
		_skip_reason := "needs a coverage session on the gdcov runner"
) -> void:
	# Only a coverage command (user argument '--gdunit4-coverage') arms, and it
	# arms when the extension loads, before gdUnit4 created its runner objects.
	var coverage := Engine.get_singleton(GdUnit4CoverageApi.SINGLETON_NAME)
	assert_bool(coverage.call("was_started_for_coverage")).is_true()
	assert_bool(coverage.call("is_armed_at_engine_start")).is_true()


func test_replay_counts_every_execution() -> void:
	var hits := _replay([[SCRIPT_A, 2], [SCRIPT_A, 2], [SCRIPT_A, 3]])

	assert_dict(hits).is_equal({ SCRIPT_A: { 2: 2, 3: 1 } })


func test_replay_ignores_untracked_scripts_and_lines() -> void:
	var hits := _replay([[SCRIPT_A, 4], [SCRIPT_A, 9], [SCRIPT_A, -1], [SCRIPT_B, 2], [SCRIPT_A, 5]])

	assert_dict(hits).is_equal({ SCRIPT_A: { 5: 1 } })


func test_replay_switches_between_scripts() -> void:
	var lines := { SCRIPT_A: PackedInt32Array([2]), SCRIPT_B: PackedInt32Array([2]) }

	var hits: Dictionary = GdUnit4CoverageTestSupport.replay_line_hits(lines, [[SCRIPT_A, 2], [SCRIPT_B, 2], [SCRIPT_A, 2]])

	assert_dict(hits).is_equal({ SCRIPT_A: { 2: 2 }, SCRIPT_B: { 2: 1 } })


func test_replay_uses_a_fresh_table_each_time() -> void:
	_replay([[SCRIPT_A, 2]])

	var hits: Dictionary = GdUnit4CoverageTestSupport.replay_line_hits({ SCRIPT_A: PackedInt32Array([7]) }, [[SCRIPT_A, 2], [SCRIPT_A, 7]])

	assert_dict(hits).is_equal({ SCRIPT_A: { 7: 1 } })


func _replay(events: Array) -> Dictionary:
	return GdUnit4CoverageTestSupport.replay_line_hits({ SCRIPT_A: PackedInt32Array([2, 3, 5]) }, events)


func _call_compute(target: RefCounted) -> void:
	for i in CALLS_PER_THREAD:
		target.call("compute", 41)


func _recorded_hits(script_path := TARGET_PATH) -> Dictionary:
	return GdUnit4CoverageTestSupport.get_recorded_line_hits(script_path)


func _is_coverage_session() -> bool:
	return Engine.get_singleton(GdUnit4CoverageApi.SINGLETON_NAME).call("is_armed")
