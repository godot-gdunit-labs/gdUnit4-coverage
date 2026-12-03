// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "test_support.h"

#include "coverage/coverage_aggregate.h"
#include "coverage/line_analyzer.h"
#include "coverage/reporter.h"
#include "coverage_settings.h"
#include "integration/coverage_singleton.h"
#include "integration/line_hit_recorder.h"
#include "integration/script_scanner.h"

#include <map>
#include <utility>
#include <vector>

namespace gdunit4_coverage {

namespace {

LineHitRecorder::ScriptLines to_script_lines(const godot::Dictionary &p_lines) {
	LineHitRecorder::ScriptLines lines;
	const godot::Array paths = p_lines.keys();
	for (int64_t i = 0; i < paths.size(); i++) {
		lines[paths[i]] = p_lines[paths[i]];
	}
	return lines;
}

godot::Dictionary to_dictionary(const LineHitRecorder::LineHits &p_hits) {
	godot::Dictionary result;
	for (const auto &hit : p_hits) {
		result[hit.first] = static_cast<int64_t>(hit.second);
	}
	return result;
}

} // namespace

void GdUnit4CoverageTestSupport::register_script(const godot::String &p_script_path, const godot::PackedInt32Array &p_executable_lines) {
	collector.register_script(p_script_path, p_executable_lines);
}

void GdUnit4CoverageTestSupport::register_source(const godot::String &p_script_path, const godot::String &p_source) {
	const godot::PackedInt32Array lines = GdScriptLineAnalyzer::candidate_lines(p_source);
	collector.register_script(p_script_path, lines);
	collector.register_functions(p_script_path, GdScriptLineAnalyzer::functions(p_source, lines));
	collector.register_branches(p_script_path, GdScriptLineAnalyzer::branches(p_source, lines));
}

void GdUnit4CoverageTestSupport::record_line(const godot::String &p_script_path, int32_t p_line) {
	collector.record_line(p_script_path, p_line);
}

godot::Error GdUnit4CoverageTestSupport::export_lcov(const godot::String &p_path) const {
	return LcovReporter::write_file(collector.get_data(), p_path);
}

godot::Error GdUnit4CoverageTestSupport::export_lcov_merged(const godot::String &p_path) const {
	return LcovReporter::write_merged(collector.get_data(), p_path);
}

godot::PackedStringArray GdUnit4CoverageTestSupport::find_tracked_scripts(const godot::String &p_dir) const {
	return ScriptScanner::tracked_scripts(p_dir, collector);
}

godot::PackedInt32Array GdUnit4CoverageTestSupport::analyze_candidate_lines(const godot::String &p_source) {
	return GdScriptLineAnalyzer::candidate_lines(p_source);
}

godot::PackedInt32Array GdUnit4CoverageTestSupport::analyze_continuation_starts(const godot::String &p_source) {
	return GdScriptLineAnalyzer::continuation_starts(p_source);
}

godot::Array GdUnit4CoverageTestSupport::analyze_functions(const godot::String &p_source) {
	godot::Array result;
	for (const FunctionInfo &function : GdScriptLineAnalyzer::functions(p_source, GdScriptLineAnalyzer::candidate_lines(p_source))) {
		godot::Dictionary entry;
		entry["name"] = function.name;
		entry["declaration_line"] = function.declaration_line;
		entry["body_line"] = function.body_line;
		result.push_back(entry);
	}
	return result;
}

godot::Array GdUnit4CoverageTestSupport::analyze_branches(const godot::String &p_source) {
	godot::Array result;
	for (const BranchInfo &branch : GdScriptLineAnalyzer::branches(p_source, GdScriptLineAnalyzer::candidate_lines(p_source))) {
		godot::PackedInt32Array arm_lines;
		for (const int32_t arm_line : branch.arm_lines) {
			arm_lines.push_back(arm_line);
		}
		godot::Dictionary entry;
		entry["branch_line"] = branch.branch_line;
		entry["arm_lines"] = arm_lines;
		result.push_back(entry);
	}
	return result;
}

bool GdUnit4CoverageTestSupport::analyze_report_matches(const godot::String &p_source, const godot::Dictionary &p_report_lines) {
	return GdScriptLineAnalyzer::matches_report_lines(p_source, p_report_lines.keys());
}

godot::Dictionary GdUnit4CoverageTestSupport::get_recorded_line_hits(const godot::String &p_script_path) {
	const std::map<godot::String, LineHitRecorder::LineHits> hits = LineHitRecorder::collect();
	const auto it = hits.find(p_script_path);
	return it != hits.end() ? to_dictionary(it->second) : godot::Dictionary();
}

godot::Dictionary GdUnit4CoverageTestSupport::replay_line_hits(const godot::Dictionary &p_lines, const godot::Array &p_events) {
	std::vector<std::pair<godot::String, int32_t>> events;
	for (int64_t i = 0; i < p_events.size(); i++) {
		const godot::Array event = p_events[i];
		events.emplace_back(event[0], static_cast<int32_t>(int64_t(event[1])));
	}
	godot::Dictionary result;
	for (const auto &entry : LineHitRecorder::replay(to_script_lines(p_lines), events)) {
		result[entry.first] = to_dictionary(entry.second);
	}
	return result;
}

double GdUnit4CoverageTestSupport::report_percent(int64_t p_covered, int64_t p_total) {
	return CoverageAggregate::percent(p_covered, p_total);
}

godot::String GdUnit4CoverageTestSupport::report_delta(double p_before, double p_after) {
	return CoverageAggregate::format_delta(p_before, p_after);
}

godot::PackedStringArray GdUnit4CoverageTestSupport::default_exclude_paths() {
	return settings::default_exclude_paths();
}

godot::String GdUnit4CoverageTestSupport::no_tracked_scripts_hint() {
	return settings::no_tracked_scripts_hint();
}

bool GdUnit4CoverageTestSupport::consume_session_mode() {
	return GdUnit4Coverage::consume_session_mode_file();
}

void GdUnit4CoverageTestSupport::_bind_methods() {
	const char *name = "GdUnit4CoverageTestSupport";
	godot::ClassDB::bind_method(godot::D_METHOD("set_include_filters", "filters"), &GdUnit4CoverageTestSupport::set_include_filters);
	godot::ClassDB::bind_method(godot::D_METHOD("set_exclude_filters", "filters"), &GdUnit4CoverageTestSupport::set_exclude_filters);
	godot::ClassDB::bind_method(godot::D_METHOD("register_script", "script_path", "executable_lines"), &GdUnit4CoverageTestSupport::register_script);
	godot::ClassDB::bind_method(godot::D_METHOD("register_source", "script_path", "source"), &GdUnit4CoverageTestSupport::register_source);
	godot::ClassDB::bind_method(godot::D_METHOD("record_line", "script_path", "line"), &GdUnit4CoverageTestSupport::record_line);
	godot::ClassDB::bind_method(godot::D_METHOD("reset"), &GdUnit4CoverageTestSupport::reset);
	godot::ClassDB::bind_method(godot::D_METHOD("get_summary"), &GdUnit4CoverageTestSupport::get_summary);
	godot::ClassDB::bind_method(godot::D_METHOD("export_lcov", "path"), &GdUnit4CoverageTestSupport::export_lcov);
	godot::ClassDB::bind_method(godot::D_METHOD("export_lcov_merged", "path"), &GdUnit4CoverageTestSupport::export_lcov_merged);
	godot::ClassDB::bind_method(godot::D_METHOD("find_tracked_scripts", "dir"), &GdUnit4CoverageTestSupport::find_tracked_scripts);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("analyze_candidate_lines", "source"), &GdUnit4CoverageTestSupport::analyze_candidate_lines);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("analyze_continuation_starts", "source"), &GdUnit4CoverageTestSupport::analyze_continuation_starts);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("analyze_functions", "source"), &GdUnit4CoverageTestSupport::analyze_functions);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("analyze_branches", "source"), &GdUnit4CoverageTestSupport::analyze_branches);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("analyze_report_matches", "source", "report_lines"), &GdUnit4CoverageTestSupport::analyze_report_matches);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("get_recorded_line_hits", "script_path"), &GdUnit4CoverageTestSupport::get_recorded_line_hits);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("replay_line_hits", "lines", "events"), &GdUnit4CoverageTestSupport::replay_line_hits);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("report_percent", "covered", "total"), &GdUnit4CoverageTestSupport::report_percent);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("report_delta", "before", "after"), &GdUnit4CoverageTestSupport::report_delta);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("default_exclude_paths"), &GdUnit4CoverageTestSupport::default_exclude_paths);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("no_tracked_scripts_hint"), &GdUnit4CoverageTestSupport::no_tracked_scripts_hint);
	godot::ClassDB::bind_static_method(name, godot::D_METHOD("consume_session_mode"), &GdUnit4CoverageTestSupport::consume_session_mode);
}

} // namespace gdunit4_coverage
