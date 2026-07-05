// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// LCOV tracefile parsing - the counterpart of reporter.h. One parser serves
// the editor (gutter and report panel) and the merge of a partial run.

#ifndef GDUNIT4_COVERAGE_LCOV_PARSER_H
#define GDUNIT4_COVERAGE_LCOV_PARSER_H

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace gdunit4_coverage {

/// One script record ("SF:" through "end_of_record") of a tracefile.
struct LcovRecord {
	/// Taken count of a BRDA arm that was never reached ('-').
	static constexpr int64_t NOT_REACHED = -1;

	struct Function {
		int32_t line = 0;
		uint64_t calls = 0;
	};

	/// The "SF:" path, localized back to res:// where the file lies inside
	/// the project.
	godot::String script_path;
	/// The record verbatim, "TN:" through "end_of_record", without blank lines.
	godot::String text;
	/// DA line -> execution count.
	std::map<int32_t, uint64_t> lines;
	/// FN/FNDA records in the order of their first appearance.
	std::vector<std::pair<godot::String, Function>> functions;
	/// (BRDA line, block, arm) -> taken count, NOT_REACHED for '-'.
	std::map<std::tuple<int32_t, int32_t, int32_t>, int64_t> branches;

	Function &function(const godot::String &p_name);
};

/// Parses LCOV tracefiles produced by LcovReporter (or any standard LCOV
/// tool) back into per-file line, function and branch coverage.
class LcovParser {
public:
	/// Reads the tracefile at the given path (res://, user:// and OS paths
	/// supported) into one record per script path. A script that occurs
	/// twice keeps its last record; a record cut off before "end_of_record"
	/// is completed. Unknown record types are skipped. Empty if the file
	/// cannot be read.
	static std::map<godot::String, LcovRecord> read_records(const godot::String &p_path);

	/// read_records() as a dictionary for the scripting API:
	///   { "res://script.gd": {
	///       "lines":     { line: hits, ... },                          // DA
	///       "functions": { name: { "line": int, "calls": int }, ... }, // FN/FNDA
	///       "branches":  { line: PackedInt64Array(taken per arm), ... } // BRDA
	///   }, ... }
	/// The arms of a branch line are ordered by block and arm number;
	/// never-reached arms ('-') are reported as taken 0.
	static godot::Dictionary parse_file(const godot::String &p_path);
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_LCOV_PARSER_H
