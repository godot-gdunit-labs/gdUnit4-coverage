// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "collector.h"

#include "coverage_settings.h"

#include <godot_cpp/variant/variant.hpp>

namespace gdunit4_coverage {

void CoverageCollector::register_script(const godot::String &p_script_path, const godot::PackedInt32Array &p_executable_lines) {
	if (!is_tracked(p_script_path)) {
		return;
	}
	ScriptCoverageData &script = get_or_create_script(p_script_path);
	for (int64_t i = 0; i < p_executable_lines.size(); i++) {
		const int32_t line = p_executable_lines[i];
		if (line <= 0) {
			continue;
		}
		script.lines.emplace(line, 0);
	}
}

void CoverageCollector::register_functions(const godot::String &p_script_path, const std::vector<FunctionInfo> &p_functions) {
	if (!is_tracked(p_script_path)) {
		return;
	}
	ScriptCoverageData &script = get_or_create_script(p_script_path);
	script.functions = p_functions;
}

void CoverageCollector::register_branches(const godot::String &p_script_path, const std::vector<BranchInfo> &p_branches) {
	if (!is_tracked(p_script_path)) {
		return;
	}
	ScriptCoverageData &script = get_or_create_script(p_script_path);
	script.branches = p_branches;
}

void CoverageCollector::record_line(const godot::String &p_script_path, int32_t p_line) {
	record_line_hits(p_script_path, p_line, 1);
}

void CoverageCollector::record_line_hits(const godot::String &p_script_path, int32_t p_line, uint64_t p_count) {
	if (p_line <= 0 || p_count == 0 || !is_tracked(p_script_path)) {
		return;
	}
	get_or_create_script(p_script_path).lines[p_line] += p_count;
}

void CoverageCollector::reset() {
	coverage_data.clear();
}

void CoverageCollector::clear_hits() {
	for (auto &entry : coverage_data) {
		entry.second.clear_hits();
	}
}

bool CoverageCollector::is_tracked(const godot::String &p_script_path) const {
	if (matches_filter(p_script_path, settings::PLUGIN_PATH)) {
		return false;
	}
	for (int64_t i = 0; i < exclude_filters.size(); i++) {
		if (matches_filter(p_script_path, exclude_filters[i])) {
			return false;
		}
	}
	if (include_filters.is_empty()) {
		return true;
	}
	for (int64_t i = 0; i < include_filters.size(); i++) {
		if (matches_filter(p_script_path, include_filters[i])) {
			return true;
		}
	}
	return false;
}

bool CoverageCollector::matches_filter(const godot::String &p_path, const godot::String &p_filter) {
	if (p_filter.is_empty()) {
		return false;
	}
	const godot::String directory = p_filter.ends_with("/") ? p_filter : p_filter + godot::String("/");
	return p_path == p_filter || p_path.begins_with(directory) || p_path + godot::String("/") == directory;
}

static double percent(uint64_t p_hit, uint64_t p_found) {
	return p_found == 0 ? 0.0 : 100.0 * static_cast<double>(p_hit) / static_cast<double>(p_found);
}

godot::Dictionary CoverageCollector::get_summary() const {
	uint64_t lines_found = 0;
	uint64_t lines_hit = 0;
	godot::Dictionary scripts;
	for (const auto &entry : coverage_data) {
		const ScriptCoverageData &script = entry.second;
		const uint64_t script_lines_found = script.reported_lines().size();
		const uint64_t script_lines_hit = script.covered_line_count();
		lines_found += script_lines_found;
		lines_hit += script_lines_hit;

		godot::Dictionary script_summary;
		script_summary["lines_found"] = static_cast<int64_t>(script_lines_found);
		script_summary["lines_hit"] = static_cast<int64_t>(script_lines_hit);
		script_summary["coverage_percent"] = percent(script_lines_hit, script_lines_found);
		scripts[script.script_path] = script_summary;
	}
	godot::Dictionary result;
	result["lines_found"] = static_cast<int64_t>(lines_found);
	result["lines_hit"] = static_cast<int64_t>(lines_hit);
	result["coverage_percent"] = percent(lines_hit, lines_found);
	result["scripts"] = scripts;
	return result;
}

godot::Dictionary CoverageCollector::get_script_coverage(const godot::String &p_script_path) const {
	godot::Dictionary lines;
	const auto it = coverage_data.find(p_script_path);
	if (it == coverage_data.end()) {
		return lines;
	}
	for (const auto &line_entry : it->second.reported_lines()) {
		lines[line_entry.first] = static_cast<int64_t>(line_entry.second);
	}
	return lines;
}

ScriptCoverageData &CoverageCollector::get_or_create_script(const godot::String &p_script_path) {
	ScriptCoverageData &script = coverage_data[p_script_path];
	if (script.script_path.is_empty()) {
		script.script_path = p_script_path;
	}
	return script;
}

} // namespace gdunit4_coverage
