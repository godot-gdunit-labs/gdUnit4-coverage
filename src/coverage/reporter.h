// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// LCOV report generation.

#ifndef GDUNIT4_COVERAGE_REPORTER_H
#define GDUNIT4_COVERAGE_REPORTER_H

#include "coverage/data_structures.h"

#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdunit4_coverage {

/// Serializes collected coverage data into the LCOV tracefile format.
///
/// Emitted records per script:
///   TN:                 test name (empty)
///   SF:<path>           source file (res:// paths are globalized to OS paths)
///   FN:<line>,<name>    function declaration line (the LCOV 1.x form without
///                       an end line, which every LCOV consumer reads)
///   FNDA:<count>,<name> function call count (derived from body-line hits)
///   FNF/FNH             functions found / hit
///   BRDA:<line>,<block>,<arm>,<taken>  branch arm taken count ('-' = never
///                       reached); one branch statement per line, so <block>
///                       is always 0; <arm> is the arm number (the pattern
///                       index for 'match'), arms that cannot be measured
///                       are left out
///   BRF/BRH             branch arms found / taken
///   DA:<line>,<count>   line execution count; a function's declaration line
///                       is reported with its call count (see
///                       ScriptCoverageData::reported_lines)
///   LF/LH               lines found / hit
///   end_of_record
class LcovReporter {
public:
	/// Generates the complete LCOV tracefile content.
	static godot::String generate(const CoverageData &p_data, const godot::String &p_test_name = godot::String());

	/// Writes the LCOV tracefile to the given path (supports res:// and user://).
	/// The content goes to a temporary file first and replaces the target by
	/// rename, so an interrupted export never leaves a truncated report.
	/// Returns godot::OK on success or a file error code.
	static godot::Error write_file(const CoverageData &p_data, const godot::String &p_path, const godot::String &p_test_name = godot::String());

	/// Merge of a partial run into the tracefile at p_path. Per script:
	/// - untouched this session (no hit) and in the file with the same
	///   executable lines: the file's record is kept verbatim (no
	///   parse/re-serialize round trip),
	/// - touched and in the file with the same executable lines: the hits of
	///   both runs merge per line (the higher count wins) and branch arms keep
	///   the higher taken count, so a partial run never loses earlier hits,
	/// - its executable lines changed since the file's record, or not in the
	///   file: written from p_data alone.
	/// Scripts present in the file but no longer registered (deleted or newly
	/// excluded) are dropped - the session's registration is authoritative
	/// for what exists. A missing file degrades to write_file().
	static godot::Error write_merged(const CoverageData &p_data, const godot::String &p_path, const godot::String &p_test_name = godot::String());

private:
	static godot::String generate_script(const ScriptCoverageData &p_script, const godot::String &p_test_name);
	static godot::Error write_content(const godot::String &p_content, const godot::String &p_path);
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_REPORTER_H
