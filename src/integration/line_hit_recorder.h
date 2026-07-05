// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// LineHitRecorder - counts the executed lines of the tracked scripts inside
// the gdcov runner. The gdcov engine patch calls a native hook for every
// executed GDScript line while the debugger is active; this class installs
// that hook and owns the hit table.

#ifndef GDUNIT4_COVERAGE_LINE_HIT_RECORDER_H
#define GDUNIT4_COVERAGE_LINE_HIT_RECORDER_H

#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace gdunit4_coverage {

class LineHitRecorder {
public:
	using LineHits = std::vector<std::pair<int32_t, uint64_t>>;

	/// True when this Godot binary provides the gdcov coverage line hook.
	/// Probed once per process.
	static bool is_supported();

	using ScriptLines = std::map<godot::String, godot::PackedInt32Array>;

	/// Starts recording the given lines (script path -> lines), counting every
	/// execution. Replaces the table of a previous start. Returns false when
	/// the hook is not supported.
	static bool start(const ScriptLines &p_lines);

	/// Stops recording. The hit counts of the last start stay readable.
	static void stop();

	/// The executed lines of the last start with their hit counts, per script.
	static std::map<godot::String, LineHits> collect();

	/// Records the given line events (script path, line) into a private table
	/// with the same code path the hook uses and returns its hits. Does not
	/// touch the recording table. Exposed for the test suite.
	static std::map<godot::String, LineHits> replay(const ScriptLines &p_lines, const std::vector<std::pair<godot::String, int32_t>> &p_events);

	/// Removes the hook and frees every table. Only safe while no script
	/// runs, i.e. when the extension is unloaded.
	static void shutdown();
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_LINE_HIT_RECORDER_H
