// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "lcov_parser.h"

#include "coverage/lcov_paths.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace gdunit4_coverage {

namespace {

uint64_t to_count(const godot::String &p_value) {
	return static_cast<uint64_t>(godot::Math::max<int64_t>(0, p_value.to_int()));
}

} // namespace

LcovRecord::Function &LcovRecord::function(const godot::String &p_name) {
	for (auto &entry : functions) {
		if (entry.first == p_name) {
			return entry.second;
		}
	}
	functions.emplace_back(p_name, Function());
	return functions.back().second;
}

std::map<godot::String, LcovRecord> LcovParser::read_records(const godot::String &p_path) {
	std::map<godot::String, LcovRecord> records;
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(p_path, godot::FileAccess::READ);
	if (file.is_null()) {
		return records;
	}

	LcovRecord record;
	bool in_record = false;
	while (!file->eof_reached()) {
		const godot::String line = file->get_line();
		const godot::String entry = line.strip_edges();
		if (entry.is_empty()) {
			continue;
		}
		record.text += line;
		record.text += "\n";
		if (entry.begins_with("SF:")) {
			// The reporter globalizes res:// paths - map them back so the
			// records are keyed the way scripts are addressed in the editor.
			record.script_path = lcov_script_path(entry.substr(3));
			in_record = true;
		} else if (!in_record) {
			continue;
		} else if (entry.begins_with("DA:")) {
			const godot::PackedStringArray parts = entry.substr(3).split(",");
			if (parts.size() >= 2) {
				record.lines[static_cast<int32_t>(parts[0].to_int())] = to_count(parts[1]);
			}
		} else if (entry.begins_with("FN:")) {
			// 'FN:<line>,<name>' (LCOV 1.x) or 'FN:<line>,<end line>,<name>' (LCOV 2.x).
			const godot::PackedStringArray parts = entry.substr(3).split(",");
			if (parts.size() >= 2) {
				record.function(parts[parts.size() - 1]).line = static_cast<int32_t>(parts[0].to_int());
			}
		} else if (entry.begins_with("FNDA:")) {
			const godot::PackedStringArray parts = entry.substr(5).split(",");
			if (parts.size() >= 2) {
				record.function(parts[1]).calls = to_count(parts[0]);
			}
		} else if (entry.begins_with("BRDA:")) {
			// BRDA:<line>,<block>,<arm>,<taken>; '-' = branch never reached.
			const godot::PackedStringArray parts = entry.substr(5).split(",");
			if (parts.size() >= 4) {
				const std::tuple<int32_t, int32_t, int32_t> key(static_cast<int32_t>(parts[0].to_int()),
						static_cast<int32_t>(parts[1].to_int()), static_cast<int32_t>(parts[2].to_int()));
				record.branches[key] = parts[3] == "-" ? LcovRecord::NOT_REACHED : static_cast<int64_t>(to_count(parts[3]));
			}
		} else if (entry == "end_of_record") {
			records[record.script_path] = record;
			record = LcovRecord();
			in_record = false;
		}
	}
	if (in_record) {
		record.text += "end_of_record\n";
		records[record.script_path] = record;
	}
	return records;
}

godot::Dictionary LcovParser::parse_file(const godot::String &p_path) {
	godot::Dictionary result;
	for (const auto &entry : read_records(p_path)) {
		const LcovRecord &record = entry.second;
		godot::Dictionary lines;
		for (const auto &line : record.lines) {
			lines[line.first] = static_cast<int64_t>(line.second);
		}
		godot::Dictionary functions;
		for (const auto &function : record.functions) {
			godot::Dictionary info;
			info["line"] = function.second.line;
			info["calls"] = static_cast<int64_t>(function.second.calls);
			functions[function.first] = info;
		}
		godot::Dictionary branches;
		for (const auto &branch : record.branches) {
			const int64_t branch_line = std::get<0>(branch.first);
			godot::PackedInt64Array taken = branches.get(branch_line, godot::PackedInt64Array());
			taken.push_back(branch.second == LcovRecord::NOT_REACHED ? 0 : branch.second);
			branches[branch_line] = taken;
		}
		godot::Dictionary script;
		script["lines"] = lines;
		script["functions"] = functions;
		script["branches"] = branches;
		result[entry.first] = script;
	}
	return result;
}

} // namespace gdunit4_coverage
