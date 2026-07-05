// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Heuristic detection of candidate executable lines in GDScript source.
// Selects the lines the gdcov runner tracks and establishes the LF (lines
// found) baseline for LCOV reports.

#ifndef GDUNIT4_COVERAGE_LINE_ANALYZER_H
#define GDUNIT4_COVERAGE_LINE_ANALYZER_H

#include "coverage/data_structures.h"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <vector>

namespace gdunit4_coverage {

/// Identifies lines that can emit OPCODE_LINE events in the GDScript VM.
///
/// The heuristic is intentionally conservative towards over-inclusion for
/// line tracking (a tracked non-executable line is never reached by the VM
/// and therefore harmless), while excluding lines that are known to never
/// fire (declarations, 'else:', function signatures) to keep the LF baseline
/// honest.
class GdScriptLineAnalyzer {
public:
	/// Returns the 1-based candidate executable line numbers of the source.
	/// Continuation lines of a multiline statement (open brackets, trailing
	/// backslash, triple-quoted string) are excluded - the VM attributes the
	/// whole statement to its first line. The body of a multiline lambda
	/// inside brackets ('connect(func():') is the exception: its statements
	/// fire on their own lines and are candidates. A member variable without
	/// a value that is untyped or typed 'Variant' is not a candidate: the
	/// compiler emits no code for it.
	static godot::PackedInt32Array candidate_lines(const godot::String &p_source);

	/// True when p_report_lines (the LCOV DA line numbers of one script, as
	/// keys) are exactly the candidate lines of p_source plus the declaration
	/// lines of its functions with a body (see
	/// ScriptCoverageData::reported_lines), or only the candidate lines, as
	/// reports of older versions have them. A report written for an older
	/// version of the script fails the check: its line numbers no longer
	/// refer to the same code.
	static bool matches_report_lines(const godot::String &p_source, const godot::Array &p_report_lines);

	/// One entry per source line (index 0 = line 1): the 1-based first line of
	/// the multiline statement the line continues, or 0 when the line starts a
	/// statement itself. Used to tint continuation lines with the coverage
	/// color of their statement in the editor gutter.
	static godot::PackedInt32Array continuation_starts(const godot::String &p_source);

	/// Returns the function declarations of the source. The body line of each
	/// function is the first candidate executable line after its declaration,
	/// or the declaration line itself for a body on the same line.
	/// Inner class methods are qualified with their class names
	/// ('Inner.run'); names that still collide get their declaration line
	/// appended ('run@12').
	static std::vector<FunctionInfo> functions(const godot::String &p_source, const godot::PackedInt32Array &p_candidate_lines);

	/// Returns the branch points of the source: 'if'/'elif' conditions (two
	/// arms each) and 'match' statements (one arm per pattern). Ternary
	/// expressions ('a if c else b') and loop conditions are not detected.
	/// An arm whose body sits on the condition or pattern line ('if c: x',
	/// '1: x') shares that line's hits with the test itself and cannot be
	/// measured: such an 'if'/'elif' is not reported, such a 'match' arm keeps
	/// its place as BranchInfo::ARM_NOT_MEASURED, so the other arms keep their
	/// pattern number. A 'match' without a measured arm is not reported.
	static std::vector<BranchInfo> branches(const godot::String &p_source, const godot::PackedInt32Array &p_candidate_lines);
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_LINE_ANALYZER_H
