// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// GdUnit4CoverageTestSupport - entry points for this project's own test
// suites. Not part of the public API: each instance owns a private collector,
// so tests never touch the engine singleton that records the running session.

#ifndef GDUNIT4_COVERAGE_TEST_SUPPORT_H
#define GDUNIT4_COVERAGE_TEST_SUPPORT_H

#include "coverage/collector.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace gdunit4_coverage {

class GdUnit4CoverageTestSupport : public godot::RefCounted {
	GDCLASS(GdUnit4CoverageTestSupport, godot::RefCounted)

public:
	void set_include_filters(const godot::PackedStringArray &p_filters) { collector.set_include_filters(p_filters); }
	void set_exclude_filters(const godot::PackedStringArray &p_filters) { collector.set_exclude_filters(p_filters); }
	void register_script(const godot::String &p_script_path, const godot::PackedInt32Array &p_executable_lines);
	/// Registers a script from its source the way a coverage session does:
	/// candidate lines, functions and branches.
	void register_source(const godot::String &p_script_path, const godot::String &p_source);
	void record_line(const godot::String &p_script_path, int32_t p_line);
	void reset() { collector.reset(); }
	godot::Dictionary get_summary() const { return collector.get_summary(); }
	godot::Error export_lcov(const godot::String &p_path) const;
	godot::Error export_lcov_merged(const godot::String &p_path) const;

	/// The res:// paths of the scripts below p_dir that coverage tracks with
	/// this instance's filters (see ScriptScanner).
	godot::PackedStringArray find_tracked_scripts(const godot::String &p_dir) const;

	/// GdScriptLineAnalyzer::candidate_lines.
	static godot::PackedInt32Array analyze_candidate_lines(const godot::String &p_source);
	/// GdScriptLineAnalyzer::continuation_starts.
	static godot::PackedInt32Array analyze_continuation_starts(const godot::String &p_source);
	/// GdScriptLineAnalyzer::functions as [{ name, declaration_line, body_line }, ...].
	static godot::Array analyze_functions(const godot::String &p_source);
	/// GdScriptLineAnalyzer::branches as [{ branch_line, arm_lines: PackedInt32Array }, ...].
	static godot::Array analyze_branches(const godot::String &p_source);

	/// GdScriptLineAnalyzer::matches_report_lines for the LCOV "lines" of one
	/// script ({ line: hits }).
	static bool analyze_report_matches(const godot::String &p_source, const godot::Dictionary &p_report_lines);

	/// The hit counts ({ line: count }, executed lines only) the running
	/// coverage session recorded so far for a script.
	static godot::Dictionary get_recorded_line_hits(const godot::String &p_script_path);
	/// Replays line events ([[path, line], ...]) through the line recorder on
	/// a private table of the given tracked lines ({ path: PackedInt32Array })
	/// and returns { path: { line: count } }.
	static godot::Dictionary replay_line_hits(const godot::Dictionary &p_lines, const godot::Array &p_events);

	/// CoverageAggregate::percent, the report panel's percentage of a metric;
	/// negative for 0 of 0.
	static double report_percent(int64_t p_covered, int64_t p_total);
	/// The report panel's change between two percentages (CoverageAggregate::format_delta).
	static godot::String report_delta(double p_before, double p_after);

	/// settings::default_exclude_paths.
	static godot::PackedStringArray default_exclude_paths();
	/// settings::no_tracked_scripts_hint.
	static godot::String no_tracked_scripts_hint();

	/// GdUnit4Coverage::consume_session_mode_file.
	static bool consume_session_mode();

protected:
	static void _bind_methods();

private:
	CoverageCollector collector;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_TEST_SUPPORT_H
