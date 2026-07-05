// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Coverage data collector.
// Passively records execution events (in-process line hits collected from the
// gdcov runner). It never modifies or instruments user code
// (see docs/technical-design/PATCHED_ENGINE_COVERAGE.md).

#ifndef GDUNIT4_COVERAGE_COLLECTOR_H
#define GDUNIT4_COVERAGE_COLLECTOR_H

#include "coverage/data_structures.h"

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <vector>

namespace gdunit4_coverage {

/// Accumulates the line execution counts of a test session.
class CoverageCollector {
public:
	/// Declares the executable lines of a script up-front so unexecuted
	/// lines appear in reports with a hit count of 0.
	void register_script(const godot::String &p_script_path, const godot::PackedInt32Array &p_executable_lines);

	/// Declares the functions of a script so reports carry FN/FNDA records.
	/// Call counts are derived from the body-line hits at report time.
	void register_functions(const godot::String &p_script_path, const std::vector<FunctionInfo> &p_functions);

	/// Declares the branch points of a script so reports carry BRDA records.
	/// Taken counts are derived from the arm target line hits at report time.
	void register_branches(const godot::String &p_script_path, const std::vector<BranchInfo> &p_branches);

	/// Records a single line execution event.
	void record_line(const godot::String &p_script_path, int32_t p_line);

	/// Records p_count executions of a line at once (bulk import of the
	/// runner's aggregated hit counts).
	void record_line_hits(const godot::String &p_script_path, int32_t p_line, uint64_t p_count);

	/// Clears all accumulated coverage data.
	void reset();

	/// Sets every recorded execution count back to 0, keeping the registered
	/// scripts, lines, functions and branches.
	void clear_hits();

	/// Path prefix filters, e.g. include "res://src/", exclude "res://addons/".
	/// The plugin folder (settings::PLUGIN_PATH) is never tracked.
	/// An empty include list tracks every res:// script not excluded. A filter
	/// matches whole path segments (see matches_filter()).
	void set_include_filters(const godot::PackedStringArray &p_filters) { include_filters = p_filters; }
	void set_exclude_filters(const godot::PackedStringArray &p_filters) { exclude_filters = p_filters; }
	const godot::PackedStringArray &get_include_filters() const { return include_filters; }
	const godot::PackedStringArray &get_exclude_filters() const { return exclude_filters; }

	/// True if events for the given script should be recorded.
	bool is_tracked(const godot::String &p_script_path) const;

	/// True if p_path is p_filter itself or lies below it. The filter is a
	/// path prefix that ends at a segment boundary: "res://src" and
	/// "res://src/" both match "res://src" and "res://src/a.gd", never
	/// "res://src_old/a.gd".
	static bool matches_filter(const godot::String &p_path, const godot::String &p_filter);

	const CoverageData &get_data() const { return coverage_data; }

	/// { lines_found, lines_hit, coverage_percent, scripts: { path: { lines_found, lines_hit, coverage_percent } } }.
	godot::Dictionary get_summary() const;
	/// { line_number: execution_count } of one script, empty when unknown.
	godot::Dictionary get_script_coverage(const godot::String &p_script_path) const;

private:
	ScriptCoverageData &get_or_create_script(const godot::String &p_script_path);

	CoverageData coverage_data;
	godot::PackedStringArray include_filters;
	godot::PackedStringArray exclude_filters;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COLLECTOR_H
