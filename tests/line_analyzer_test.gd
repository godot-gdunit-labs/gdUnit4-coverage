extends GdUnitTestSuite
## Unit tests of the C++ [i]GdScriptLineAnalyzer[/i]: candidate lines, function
## and branch detection, reached through the
## [i]GdUnit4CoverageTestSupport.analyze_*[/i] methods.
##
## Candidate lines: continuation lines of a multiline statement (open brackets, trailing
## backslash, triple-quoted strings) must not be reported as executable - the
## VM attributes the whole statement to its first line, so counting the
## continuation lines as uncovered skews the overall coverage percentage.


func _candidate_lines(source_lines: Array[String]) -> PackedInt32Array:
	return GdUnit4CoverageTestSupport.analyze_candidate_lines("\n".join(source_lines))


func _continuation_starts(source_lines: Array[String]) -> PackedInt32Array:
	return GdUnit4CoverageTestSupport.analyze_continuation_starts("\n".join(source_lines))


func test_simple_function_body() -> void:
	var lines := _candidate_lines([
		"func add(a: int, b: int) -> int:",
		"	return a + b",
	])

	assert_array(lines).contains_exactly([2])


func test_multiline_parenthesized_expression() -> void:
	# Reproduces examples/demo.gd code_block(): only the 'return (' line can
	# fire; the continuation lines 3-6 must not count as executable.
	var lines := _candidate_lines([
		"func code_block() -> String:",
		"	return (",
		'		"aaa"+',
		'		"bbb" +',
		'		"ccc"',
		"	)",
	])

	assert_array(lines).contains_exactly([2])


func test_multiline_array_literal() -> void:
	var lines := _candidate_lines([
		"func items() -> Array:",
		"	var values := [",
		"		1,",
		"		2,",
		"	]",
		"	return values",
	])

	assert_array(lines).contains_exactly([2, 6])


func test_multiline_dictionary_literal() -> void:
	var lines := _candidate_lines([
		"func config() -> Dictionary:",
		"	return {",
		'		"a": 1,',
		'		"b": 2,',
		"	}",
	])

	assert_array(lines).contains_exactly([2])


func test_backslash_continuation() -> void:
	var lines := _candidate_lines([
		"func total() -> int:",
		"	var total := 1 + \\",
		"		2",
		"	return total",
	])

	assert_array(lines).contains_exactly([2, 4])


func test_triple_quoted_multiline_string() -> void:
	# Brackets inside the string body must not open a bracket continuation.
	var lines := _candidate_lines([
		"func text() -> String:",
		'	var text := """',
		"aaa (((",
		'"""',
		"	return text",
	])

	assert_array(lines).contains_exactly([2, 5])


func test_brackets_inside_string_literal_ignored() -> void:
	var lines := _candidate_lines([
		"func brackets() -> String:",
		'	var s := "([{"',
		"	return s",
	])

	assert_array(lines).contains_exactly([2, 3])


func test_brackets_inside_comment_ignored() -> void:
	var lines := _candidate_lines([
		"func commented() -> int:",
		"	# opens ( bracket in comment",
		"	return 1",
	])

	assert_array(lines).contains_exactly([3])


func test_multiline_function_signature() -> void:
	# The open signature parenthesis makes the parameter lines continuations;
	# the first candidate is the real function body.
	var lines := _candidate_lines([
		"func many_args(",
		"		a: int,",
		"		b: int,",
		") -> int:",
		"	return a + b",
	])

	assert_array(lines).contains_exactly([5])


func test_continuation_starts_parenthesized_expression() -> void:
	# Lines 3-6 continue the statement started on line 2; all other lines
	# (including the statement start itself) map to 0.
	var starts := _continuation_starts([
		"func code_block() -> String:",
		"	return (",
		'		"aaa"+',
		'		"bbb" +',
		'		"ccc"',
		"	)",
	])

	assert_array(starts).contains_exactly([0, 0, 2, 2, 2, 2])


func test_continuation_starts_backslash() -> void:
	var starts := _continuation_starts([
		"func total() -> int:",
		"	var total := 1 + \\",
		"		2",
		"	return total",
	])

	assert_array(starts).contains_exactly([0, 0, 2, 0])


func test_continuation_starts_without_multiline_statements() -> void:
	var starts := _continuation_starts([
		"func add(a: int, b: int) -> int:",
		"	return a + b",
	])

	assert_array(starts).contains_exactly([0, 0])


func test_multiline_lambda_body_lines_are_candidates() -> void:
	# The VM compiles every statement of a lambda body with its own line,
	# also when the lambda sits inside the brackets of a call.
	var lines := _candidate_lines([
		"func run() -> void:",
		"	var values := [1, 2].map(func(x: int) -> int:",
		"		var y := x * 2",
		"		return y",
		"	)",
		"	print(values)",
	])

	assert_array(lines).contains_exactly([2, 3, 4, 6])


func test_multiline_lambda_as_signal_callback() -> void:
	var lines := _candidate_lines([
		"func _ready() -> void:",
		"	pressed.connect(func() -> void:",
		"		if visible:",
		"			hide()",
		"",
		"		# comment",
		"		count += 1)",
		"	count = 0",
	])

	assert_array(lines).contains_exactly([2, 3, 4, 7, 8])


func test_nested_multiline_lambdas() -> void:
	var lines := _candidate_lines([
		"func run() -> void:",
		"	call_deferred_thread_group(func() -> void:",
		"		var nested := func_outer(func(a: int) -> void:",
		"			print(a)",
		"		)",
		"		nested.call(",
		"			1)",
		"	)",
	])

	assert_array(lines).contains_exactly([2, 3, 4, 6])


func test_single_line_lambda_keeps_continuation_lines() -> void:
	var lines := _candidate_lines([
		"func run() -> void:",
		"	var values := [1, 2].map(func(x: int) -> int: return x * 2).filter(",
		"		func(x: int) -> bool: return x > 2",
		"	)",
	])

	assert_array(lines).contains_exactly([2])


func test_continuation_starts_around_multiline_lambda() -> void:
	var starts := _continuation_starts([
		"func run() -> void:",
		"	var values := [1, 2].map(func(x: int) -> int:",
		"		return x * 2",
		"	)",
		"	print(values)",
	])

	assert_array(starts).contains_exactly([0, 0, 0, 2, 0])


func test_branches_inside_multiline_lambda() -> void:
	var branches := _branches([
		"func run() -> void:",
		"	pressed.connect(func() -> void:",
		"		if visible:",
		"			hide()",
		"	)",
	])

	assert_array(branches).is_equal([{ "branch_line": 3, "arm_lines": PackedInt32Array([4, 0]) }])


func test_report_matches_unchanged_source() -> void:
	var source := "func run() -> void:\n\tvar x := 1\n\tprint(x)\n"

	# Reports carry the 'func' line with the call count, reports of older
	# versions do not: both match the unchanged source.
	assert_bool(GdUnit4CoverageTestSupport.analyze_report_matches(source, { 2: 1, 3: 0 })).is_true()
	assert_bool(GdUnit4CoverageTestSupport.analyze_report_matches(source, { 1: 1, 2: 1, 3: 0 })).is_true()
	assert_bool(GdUnit4CoverageTestSupport.analyze_report_matches(source, { 1: 1, 2: 1 })).is_false()


func test_report_does_not_match_moved_lines() -> void:
	# A line was inserted above: the report's line 2 is now line 3.
	var source := "func run() -> void:\n\t# new comment\n\tvar x := 1\n\tprint(x)\n"

	assert_bool(GdUnit4CoverageTestSupport.analyze_report_matches(source, { 2: 1, 3: 0 })).is_false()
	assert_bool(GdUnit4CoverageTestSupport.analyze_report_matches(source, { 3: 1 })).is_false()


func test_member_variables_without_code_are_not_candidates() -> void:
	var lines := _candidate_lines([
		"var untyped",
		"var variant_typed: Variant",
		"@export var exported: int",
		"var inferred := 1",
		"var with_value: Variant = null",
		"var typed_dictionary: Dictionary[String, int]",
		"static var static_untyped",
		"static var static_typed: String",
		"@onready var ready_variant: Variant",
		"var accessor_untyped:",
		"	get:",
		"		var local",
		"		return local",
		"",
		"func run() -> void:",
		"	var local_untyped",
		"	var local_variant: Variant",
		"	var cb := func() -> void:",
		"		var lambda_local",
		"	cb.call()",
		"",
		"class Inner:",
		"	var inner_untyped",
		"	var inner_typed: float",
	])

	assert_array(lines).contains_exactly([3, 4, 5, 6, 8, 12, 13, 16, 17, 18, 19, 20, 24])


func test_accessor_headers_are_not_candidates() -> void:
	var lines := _candidate_lines([
		"var value: int:",
		"	get:",
		"		return _value",
		"	set(new_value):",
		"		_value = new_value",
		"var inline_value: int:",
		"	get: return 7",
		"var _value := 0",
	])

	assert_array(lines).contains_exactly([1, 3, 5, 6, 7, 8])


func test_locals_of_a_multiline_signature_are_candidates() -> void:
	var lines := _candidate_lines([
		"func add(",
		"	amount: int,",
		") -> int:",
		"	var local",
		"	local = amount",
		"	return local",
	])

	assert_array(lines).contains_exactly([4, 5, 6])


func test_enum_without_space_is_not_a_candidate() -> void:
	var lines := _candidate_lines([
		"enum{A, B}",
		"func run() -> void:",
		"	pass",
	])

	assert_array(lines).contains_exactly([3])


func test_declarations_are_not_candidates() -> void:
	var lines := _candidate_lines([
		"class_name Demo",
		"extends RefCounted",
		"",
		"signal changed",
		"const LIMIT := 10",
		"",
		"func run() -> void:",
		"	changed.emit()",
	])

	assert_array(lines).contains_exactly([8])


func test_functions_with_body_lines() -> void:
	var functions := _functions([
		"extends RefCounted",
		"",
		"func add(a: int, b: int) -> int:",
		"	return a + b",
		"",
		"static func create() -> RefCounted:",
		"	var instance := RefCounted.new()",
		"	return instance",
	])

	assert_array(functions).is_equal([
		{ "name": "add", "declaration_line": 3, "body_line": 4 },
		{ "name": "create", "declaration_line": 6, "body_line": 7 },
	])


func test_functions_with_duplicate_names_are_disambiguated() -> void:
	var functions := _functions([
		"func run() -> void:",
		"	pass",
		"",
		"class Inner:",
		"	func run() -> void:",
		"		pass",
	])

	assert_array(functions.map(func(function: Dictionary) -> String: return function["name"])).is_equal(["run", "Inner.run"])


func test_functions_of_nested_inner_classes_are_qualified() -> void:
	var functions := _functions([
		"class Outer extends RefCounted:",
		"	class Inner:",
		"		func run() -> void:",
		"			pass",
		"	func run() -> void:",
		"		pass",
		"func run() -> void:",
		"	pass",
	])

	assert_array(functions.map(func(function: Dictionary) -> String: return function["name"])).is_equal(["Outer.Inner.run", "Outer.run", "run"])


func test_if_elif_else_branches() -> void:
	var branches := _branches([
		"func classify(value: int) -> String:",
		"	if value < 0:",
		"		return \"negative\"",
		"	elif value == 0:",
		"		return \"zero\"",
		"	else:",
		"		return \"positive\"",
	])

	assert_array(branches).is_equal([
		{ "branch_line": 2, "arm_lines": PackedInt32Array([3, 4]) },
		{ "branch_line": 4, "arm_lines": PackedInt32Array([5, 7]) },
	])


func test_if_without_else_has_implicit_false_arm() -> void:
	var branches := _branches([
		"func clamp_value(value: int) -> int:",
		"	if value > 10:",
		"		value = 10",
		"	return value",
	])

	assert_array(branches).is_equal([{ "branch_line": 2, "arm_lines": PackedInt32Array([3, 0]) }])


func test_match_has_one_arm_per_pattern() -> void:
	var branches := _branches([
		"func name_of(value: int) -> String:",
		"	match value:",
		"		0:",
		"			return \"zero\"",
		"		1, 2:",
		"			return \"small\"",
		"		_:",
		"			return \"large\"",
	])

	assert_array(branches).is_equal([{ "branch_line": 2, "arm_lines": PackedInt32Array([4, 6, 8]) }])


func test_else_with_trailing_comment_is_not_a_candidate() -> void:
	var lines := _candidate_lines([
		"func sign_of(x: int) -> int:",
		"	if x > 0:",
		"		return 1",
		"	else: # not positive",
		"		return -1",
	])

	assert_array(lines).contains_exactly([2, 3, 5])


func test_else_with_trailing_comment_targets_its_body() -> void:
	var branches := _branches([
		"func sign_of(x: int) -> int:",
		"	if x > 0:",
		"		return 1",
		"	else: # not positive",
		"		return -1",
	])

	assert_array(branches).is_equal([{ "branch_line": 2, "arm_lines": PackedInt32Array([3, 5]) }])


func test_else_with_inline_body_is_its_own_target() -> void:
	var source: Array[String] = [
		"func inline_else(x: int) -> int:",
		"	if x > 0:",
		"		return 1",
		"	else: return -1",
	]

	assert_array(_candidate_lines(source)).contains_exactly([2, 3, 4])
	assert_array(_branches(source)).is_equal([{ "branch_line": 2, "arm_lines": PackedInt32Array([3, 4]) }])


func test_function_with_inline_body() -> void:
	var source: Array[String] = [
		"func inline_body() -> int: return 7",
		"",
		"static func create() -> RefCounted: return RefCounted.new()",
		"",
		"func lookup() -> Dictionary[String, int]: # not inline",
		"	return {}",
	]

	assert_array(_candidate_lines(source)).contains_exactly([1, 3, 6])
	assert_array(_functions(source)).is_equal([
		{ "name": "inline_body", "declaration_line": 1, "body_line": 1 },
		{ "name": "create", "declaration_line": 3, "body_line": 3 },
		{ "name": "lookup", "declaration_line": 5, "body_line": 6 },
	])


func test_if_with_inline_body_is_not_reported() -> void:
	var source: Array[String] = [
		"func clamp_value(value: int) -> int:",
		"	if value > 10: return 10",
		"	return value",
	]

	assert_array(_candidate_lines(source)).contains_exactly([2, 3])
	assert_array(_branches(source)).is_empty()


func test_match_pattern_with_trailing_comment_and_inline_body() -> void:
	# The commented pattern keeps its arm; the inline arm '1: ...' keeps its arm
	# number but is not measured (-1): its pattern line also fires for every
	# test of the pattern.
	var branches := _branches([
		"func name_of(x: int) -> String:",
		"	match x:",
		"		0: # zero",
		"			return \"zero\"",
		"		1: return \"one\"",
		"		_:",
		"			return \"many\"",
	])

	assert_array(branches).is_equal([{ "branch_line": 2, "arm_lines": PackedInt32Array([4, -1, 7]) }])


func test_match_dictionary_pattern_is_an_arm() -> void:
	var branches := _branches([
		"func kind_of(value: Variant) -> String:",
		"	match value:",
		"		{ \"type\": 1 }:",
		"			return \"one\"",
		"		_:",
		"			return \"other\"",
	])

	assert_array(branches).is_equal([{ "branch_line": 2, "arm_lines": PackedInt32Array([4, 6]) }])


func _functions(source_lines: Array[String]) -> Array:
	return GdUnit4CoverageTestSupport.analyze_functions("\n".join(source_lines))


func _branches(source_lines: Array[String]) -> Array:
	return GdUnit4CoverageTestSupport.analyze_branches("\n".join(source_lines))


func test_annotated_declarations() -> void:
	var source: Array[String] = [
		"@tool",
		"@export var speed: float",
		"@export_range(0, 10) var level := 1",
		"",
		"@abstract func todo() -> void",
		"",
		"@rpc(\"any_peer\") func sync() -> void:",
		"	pass",
	]

	assert_array(_candidate_lines(source)).contains_exactly([2, 3, 8])
	assert_array(_functions(source)).is_equal([{ "name": "sync", "declaration_line": 7, "body_line": 8 }])


func test_branches_without_space_before_parenthesis() -> void:
	var branches := _branches([
		"func classify(value: int) -> String:",
		"	if(value < 0):",
		"		return \"negative\"",
		"	elif(value == 0):",
		"		return \"zero\"",
		"	match(value):",
		"		1:",
		"			return \"one\"",
		"	return \"positive\"",
	])

	assert_array(branches).is_equal([
		{ "branch_line": 2, "arm_lines": PackedInt32Array([3, 4]) },
		{ "branch_line": 4, "arm_lines": PackedInt32Array([5, 0]) },
		{ "branch_line": 6, "arm_lines": PackedInt32Array([8]) },
	])
