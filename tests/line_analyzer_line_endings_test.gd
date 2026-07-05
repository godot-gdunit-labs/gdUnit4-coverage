extends GdUnitTestSuite
## Unit tests of the C++ [i]GdScriptLineAnalyzer[/i] on sources with CRLF line
## endings, reached through the [i]GdUnit4CoverageTestSupport.analyze_*[/i]
## methods.


func test_crlf_source_matches_lf_source() -> void:
	# A script checked out with CRLF line endings reaches the runner with a
	# '\r' on every line, the script editor hands over LF text: both must
	# yield the same lines, or the gutter treats the report as outdated.
	var source_lines: Array[String] = [
		"func run() -> void:",
		"	var total := 1 + \\",
		"		2",
		"	pressed.connect(func() -> void:",
		"		if visible:",
		"			hide()",
		"	)",
		"	print(total)",
	]
	var lf_source := "\n".join(source_lines)
	var crlf_source := "\r\n".join(source_lines)

	assert_array(GdUnit4CoverageTestSupport.analyze_candidate_lines(crlf_source)).contains_exactly([2, 4, 5, 6, 8])
	assert_array(GdUnit4CoverageTestSupport.analyze_continuation_starts(crlf_source)) \
		.is_equal(GdUnit4CoverageTestSupport.analyze_continuation_starts(lf_source))
	assert_array(GdUnit4CoverageTestSupport.analyze_branches(crlf_source)) \
		.is_equal(GdUnit4CoverageTestSupport.analyze_branches(lf_source))
	assert_bool(GdUnit4CoverageTestSupport.analyze_report_matches(crlf_source, { 2: 1, 4: 1, 5: 1, 6: 0, 8: 1 })).is_true()
