// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Core data structures for coverage tracking.

#ifndef GDUNIT4_COVERAGE_DATA_STRUCTURES_H
#define GDUNIT4_COVERAGE_DATA_STRUCTURES_H

#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace gdunit4_coverage {

/// A function declaration found in GDScript source.
struct FunctionInfo {
	godot::String name;
	/// 1-based line of the 'func' declaration (reported as FN: line).
	int32_t declaration_line = 0;
	/// 1-based first candidate executable line of the body; its execution
	/// count is the function's call count (0 when the body is empty).
	int32_t body_line = 0;
};

/// A branch point found in GDScript source ('if'/'elif' condition or 'match').
struct BranchInfo {
	/// Arm target of a 'match' pattern with its body on the pattern line: the
	/// arm keeps its number, but its taken count cannot be measured and it
	/// is not reported.
	static constexpr int32_t ARM_NOT_MEASURED = -1;

	/// 1-based line of the branching statement (reported as the BRDA line).
	int32_t branch_line = 0;
	/// Taken-target line per arm, indexed by the arm number: the first
	/// executable line reached when the arm is taken. For if/elif exactly two
	/// arms - [true target, false target], where a false target of 0 means
	/// there is no 'else'/'elif' (implicit fall-through; its taken count is
	/// derived as branch hits minus true-arm hits). For 'match' one arm per
	/// pattern, ARM_NOT_MEASURED for a pattern with an inline body.
	std::vector<int32_t> arm_lines;

	bool is_measured(int32_t p_arm) const {
		return p_arm >= 0 && p_arm < static_cast<int32_t>(arm_lines.size()) && arm_lines[p_arm] != ARM_NOT_MEASURED;
	}
};

/// (branch line, arm number), the key of a branch arm.
using BranchArm = std::pair<int32_t, int32_t>;

/// Aggregated coverage for one script file.
struct ScriptCoverageData {
	godot::String script_path;
	/// Line number -> execution count, ordered so reports are deterministic.
	/// 0 means the line is known to be executable but was never hit.
	std::map<int32_t, uint64_t> lines;
	/// Declared functions (source order). A function's call count is derived
	/// from the execution count of its first body line - there is no separate
	/// function-entry recording.
	std::vector<FunctionInfo> functions;
	/// Branch points (source order). Arm taken counts are derived from the
	/// arm target line hits - there is no separate branch recording.
	std::vector<BranchInfo> branches;
	/// Lower bounds of arm taken counts, carried over from an earlier report
	/// when a partial run is merged.
	std::map<BranchArm, uint64_t> branch_taken_floor;

	/// Call count of the given function, derived from its body line hits.
	uint64_t function_call_count(const FunctionInfo &p_function) const {
		return line_hits(p_function.body_line);
	}

	/// Line execution counts as reported: the recorded lines plus the
	/// declaration line of each function with a body, counted with the
	/// function's call count. GDScript never executes a 'func' line itself,
	/// but LCOV consumers expect the FN line of a function to be a line record.
	std::map<int32_t, uint64_t> reported_lines() const {
		std::map<int32_t, uint64_t> result = lines;
		for (const FunctionInfo &function : functions) {
			if (function.body_line > 0) {
				result.emplace(function.declaration_line, function_call_count(function));
			}
		}
		return result;
	}

	/// Execution count of a line; 0 when the line is unknown.
	uint64_t line_hits(int32_t p_line) const {
		const auto it = lines.find(p_line);
		return it == lines.end() ? 0 : it->second;
	}

	/// Taken count of one measured branch arm. An arm target of 0 is the
	/// implicit false arm of an 'if' without 'else': derived as branch hits
	/// minus true-arm hits.
	uint64_t branch_taken(const BranchInfo &p_branch, int32_t p_arm) const {
		if (!p_branch.is_measured(p_arm)) {
			return 0;
		}
		uint64_t taken = 0;
		const int32_t target = p_branch.arm_lines[p_arm];
		if (target > 0) {
			taken = line_hits(target);
		} else {
			const int32_t true_target = p_branch.arm_lines[0];
			const uint64_t branch_hits = line_hits(p_branch.branch_line);
			const uint64_t true_hits = true_target > 0 ? line_hits(true_target) : 0;
			taken = branch_hits > true_hits ? branch_hits - true_hits : 0;
		}
		const auto floor = branch_taken_floor.find({ p_branch.branch_line, p_arm });
		return floor != branch_taken_floor.end() && floor->second > taken ? floor->second : taken;
	}

	/// Number of lines executed at least once.
	uint64_t covered_line_count() const {
		uint64_t hit = 0;
		for (const auto &entry : reported_lines()) {
			if (entry.second > 0) {
				hit++;
			}
		}
		return hit;
	}

	/// Sets every execution count back to 0, keeping the registered lines,
	/// functions and branches.
	void clear_hits() {
		for (auto &entry : lines) {
			entry.second = 0;
		}
	}
};

/// True when both maps hold exactly the same line numbers (the keys).
template <typename A, typename B>
bool has_same_line_numbers(const std::map<int32_t, A> &p_first, const std::map<int32_t, B> &p_second) {
	if (p_first.size() != p_second.size()) {
		return false;
	}
	auto second = p_second.begin();
	for (const auto &first : p_first) {
		if (first.first != second->first) {
			return false;
		}
		++second;
	}
	return true;
}

/// Script path -> coverage data for the whole session.
using CoverageData = std::map<godot::String, ScriptCoverageData>;

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_DATA_STRUCTURES_H
