// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "reporter.h"

#include "coverage/lcov_parser.h"
#include "coverage/lcov_paths.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/error_macros.hpp>

#include <algorithm>

namespace gdunit4_coverage {

godot::String LcovReporter::generate(const CoverageData &p_data, const godot::String &p_test_name) {
	godot::String out;
	for (const auto &script_entry : p_data) {
		out += generate_script(script_entry.second, p_test_name);
	}
	return out;
}

godot::String LcovReporter::generate_script(const ScriptCoverageData &p_script, const godot::String &p_test_name) {
	godot::String out;
	out += "TN:" + p_test_name + "\n";
	out += "SF:" + lcov_source_file(p_script.script_path) + "\n";

	// Function records - call counts are derived from body-line hits.
	uint64_t functions_hit = 0;
	for (const FunctionInfo &fn : p_script.functions) {
		out += "FN:" + godot::String::num_int64(fn.declaration_line) + "," + fn.name + "\n";
	}
	for (const FunctionInfo &fn : p_script.functions) {
		const uint64_t call_count = p_script.function_call_count(fn);
		out += "FNDA:" + godot::String::num_uint64(call_count) + "," + fn.name + "\n";
		if (call_count > 0) {
			functions_hit++;
		}
	}
	out += "FNF:" + godot::String::num_uint64(p_script.functions.size()) + "\n";
	out += "FNH:" + godot::String::num_uint64(functions_hit) + "\n";

	// Branch records - taken counts are derived from arm target line hits.
	// 'BRDA:<line>,<block>,<arm>,<taken>'; '-' when the branch line itself
	// never executed.
	uint64_t branches_found = 0;
	uint64_t branches_hit = 0;
	for (const BranchInfo &branch : p_script.branches) {
		const bool branch_executed = p_script.line_hits(branch.branch_line) > 0;
		for (int32_t arm = 0; arm < static_cast<int32_t>(branch.arm_lines.size()); arm++) {
			if (!branch.is_measured(arm)) {
				continue;
			}
			branches_found++;
			out += "BRDA:" + godot::String::num_int64(branch.branch_line) + ",0," + godot::String::num_int64(arm) + ",";
			if (!branch_executed) {
				out += "-\n";
				continue;
			}
			const uint64_t taken = p_script.branch_taken(branch, arm);
			out += godot::String::num_uint64(taken) + "\n";
			if (taken > 0) {
				branches_hit++;
			}
		}
	}
	out += "BRF:" + godot::String::num_uint64(branches_found) + "\n";
	out += "BRH:" + godot::String::num_uint64(branches_hit) + "\n";

	// Line records.
	const std::map<int32_t, uint64_t> lines = p_script.reported_lines();
	uint64_t lines_hit = 0;
	for (const auto &line : lines) {
		out += "DA:" + godot::String::num_int64(line.first) + "," + godot::String::num_uint64(line.second) + "\n";
		if (line.second > 0) {
			lines_hit++;
		}
	}
	out += "LF:" + godot::String::num_uint64(lines.size()) + "\n";
	out += "LH:" + godot::String::num_uint64(lines_hit) + "\n";
	out += "end_of_record\n";
	return out;
}

godot::Error LcovReporter::write_file(const CoverageData &p_data, const godot::String &p_path, const godot::String &p_test_name) {
	return write_content(generate(p_data, p_test_name), p_path);
}

godot::Error LcovReporter::write_merged(const CoverageData &p_data, const godot::String &p_path, const godot::String &p_test_name) {
	const std::map<godot::String, LcovRecord> prior = LcovParser::read_records(p_path);
	godot::String out;
	for (const auto &script_entry : p_data) {
		const ScriptCoverageData &script = script_entry.second;
		const auto it = prior.find(script_entry.first);
		// Not in the file, or its executable lines moved since the earlier
		// record: measured from scratch - the old line numbers no longer mean
		// the same code.
		if (it == prior.end() || !has_same_line_numbers(script.reported_lines(), it->second.lines)) {
			out += generate_script(script, p_test_name);
			continue;
		}
		// Untouched this session: keep the file's existing record verbatim.
		if (script.covered_line_count() == 0) {
			out += it->second.text;
			continue;
		}
		// Touched, unchanged script: the earlier hits stay, each line keeps the
		// higher count of both runs, each branch arm the higher taken count. The
		// arms are kept explicitly: an implicit 'else' arm is derived from its
		// lines, and the per-line maximum of two runs does not derive it.
		ScriptCoverageData merged = script;
		for (const BranchInfo &branch : script.branches) {
			for (int32_t arm = 0; arm < static_cast<int32_t>(branch.arm_lines.size()); arm++) {
				if (branch.is_measured(arm)) {
					merged.branch_taken_floor[{ branch.branch_line, arm }] = script.branch_taken(branch, arm);
				}
			}
		}
		for (auto &line : merged.lines) {
			const auto prior_line = it->second.lines.find(line.first);
			if (prior_line != it->second.lines.end() && prior_line->second > line.second) {
				line.second = prior_line->second;
			}
		}
		for (const auto &branch : it->second.branches) {
			if (std::get<1>(branch.first) == 0 && branch.second != LcovRecord::NOT_REACHED) {
				uint64_t &floor = merged.branch_taken_floor[{ std::get<0>(branch.first), std::get<2>(branch.first) }];
				floor = std::max(floor, static_cast<uint64_t>(branch.second));
			}
		}
		out += generate_script(merged, p_test_name);
	}
	return write_content(out, p_path);
}

godot::Error LcovReporter::write_content(const godot::String &p_content, const godot::String &p_path) {
	ERR_FAIL_COND_V_MSG(p_path.is_empty(), godot::ERR_INVALID_PARAMETER, "LCOV export path is empty.");

	const godot::String base_dir = p_path.get_base_dir();
	if (!base_dir.is_empty() && !godot::DirAccess::dir_exists_absolute(base_dir)) {
		const godot::Error dir_error = godot::DirAccess::make_dir_recursive_absolute(base_dir);
		ERR_FAIL_COND_V_MSG(dir_error != godot::OK, dir_error, "Cannot create directory for LCOV export: " + base_dir);
	}

	const godot::String temp_path = p_path + godot::String(".tmp");
	{
		const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(temp_path, godot::FileAccess::WRITE);
		if (file.is_null()) {
			const godot::Error open_error = godot::FileAccess::get_open_error();
			ERR_FAIL_V_MSG(open_error, "Cannot open LCOV export file for writing: " + temp_path);
		}
		const bool stored = file->store_string(p_content);
		const godot::Error write_error = file->get_error();
		file->close();
		if (!stored || write_error != godot::OK) {
			godot::DirAccess::remove_absolute(temp_path);
			ERR_FAIL_V_MSG(godot::ERR_FILE_CANT_WRITE, "Cannot write LCOV export file: " + temp_path);
		}
	}

	// rename_absolute replaces an existing target: atomically on POSIX, as
	// remove + move on Windows. Either way the new report is complete before
	// the old one goes away.
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	const godot::String global_temp = settings != nullptr ? settings->globalize_path(temp_path) : temp_path;
	const godot::String global_path = settings != nullptr ? settings->globalize_path(p_path) : p_path;
	const godot::Error rename_error = godot::DirAccess::rename_absolute(global_temp, global_path);
	if (rename_error != godot::OK) {
		godot::DirAccess::remove_absolute(global_temp);
		ERR_FAIL_V_MSG(rename_error, "Cannot move the LCOV export into place: " + p_path);
	}
	return godot::OK;
}

} // namespace gdunit4_coverage
