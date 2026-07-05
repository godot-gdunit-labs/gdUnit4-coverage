// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Coverage counters of a report node and their percentages, shown by the
// report panel.

#ifndef GDUNIT4_COVERAGE_COVERAGE_AGGREGATE_H
#define GDUNIT4_COVERAGE_COVERAGE_AGGREGATE_H

#include <godot_cpp/variant/string.hpp>

#include <cmath>
#include <cstdint>

namespace gdunit4_coverage {

/// Aggregated coverage counters of one report node (function, script,
/// directory or the whole report).
struct CoverageAggregate {
	int64_t lines_total = 0;
	int64_t lines_covered = 0;
	int64_t arms_total = 0;
	int64_t arms_taken = 0;
	int64_t functions_total = 0;
	int64_t functions_called = 0;

	void add(const CoverageAggregate &p_other) {
		lines_total += p_other.lines_total;
		lines_covered += p_other.lines_covered;
		arms_total += p_other.arms_total;
		arms_taken += p_other.arms_taken;
		functions_total += p_other.functions_total;
		functions_called += p_other.functions_called;
	}

	/// percent() of a metric without anything to measure (0 of 0): shown as
	/// "–", not as 100%.
	static constexpr double NO_DATA = -1.0;

	static double percent(int64_t p_covered, int64_t p_total) {
		return p_total == 0 ? NO_DATA : 100.0 * static_cast<double>(p_covered) / static_cast<double>(p_total);
	}
	double line_percent() const { return percent(lines_covered, lines_total); }
	double branch_percent() const { return percent(arms_taken, arms_total); }
	double function_percent() const { return percent(functions_called, functions_total); }
	/// Combined lines + branch arms, the "overall" metric of the summary.
	double overall_percent() const { return percent(lines_covered + arms_taken, lines_total + arms_total); }

	/// Change between two percentages as the panel shows them, one decimal
	/// ("+1.2", "-0.4", "±0.0"); computed from the shown values, so a delta
	/// never contradicts them. Empty when one side has no data.
	static godot::String format_delta(double p_before, double p_after) {
		if (p_before < 0.0 || p_after < 0.0) {
			return godot::String();
		}
		const double delta = (std::round(p_after * 10.0) - std::round(p_before * 10.0)) / 10.0;
		if (delta == 0.0) {
			// UTF-8 encoded plus-minus sign.
			return godot::String::utf8("\xC2\xB1") + "0.0";
		}
		return godot::String::num(delta, 1).pad_decimals(1).insert(0, delta > 0.0 ? "+" : "");
	}
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_AGGREGATE_H
