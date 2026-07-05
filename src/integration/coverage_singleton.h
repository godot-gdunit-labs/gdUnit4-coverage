// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// GdUnit4Coverage - the scripting-facing coverage singleton.
// Registered as an engine singleton so GDScript can reach it via
// Engine.get_singleton("GdUnit4Coverage").

#ifndef GDUNIT4_COVERAGE_COVERAGE_SINGLETON_H
#define GDUNIT4_COVERAGE_COVERAGE_SINGLETON_H

#include "coverage/collector.h"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <map>

namespace gdunit4_coverage {

/// Public scripting API of the coverage extension, wrapped for GDScript by
/// GdUnit4CoverageApi. The hook_* methods and is_armed() serve the gdUnit4
/// test session hook; the project's own tests use GdUnit4CoverageTestSupport.
class GdUnit4Coverage : public godot::Object {
	GDCLASS(GdUnit4Coverage, godot::Object)

public:
	/// Clears all collected coverage data.
	void reset();

	/// Summary over all scripts: lines_found, lines_hit, coverage_percent,
	/// scripts. While tracking is armed it includes the hits recorded so far.
	godot::Dictionary get_summary();
	/// Per-line data of one script: { line_number: execution_count }. While
	/// tracking is armed it includes the hits recorded so far.
	godot::Dictionary get_script_coverage(const godot::String &p_script_path);

	/// Writes the collected data as LCOV tracefile (res:// and user://
	/// supported). While tracking is armed it includes the hits recorded so far.
	godot::Error export_lcov(const godot::String &p_path);

	/// Merges the collected data of a partial run into the LCOV tracefile at
	/// p_path (see LcovReporter::write_merged): touched scripts merge line by
	/// line, untouched scripts keep the file's existing record. Missing file
	/// behaves like export_lcov().
	godot::Error export_lcov_merged(const godot::String &p_path);

	/// Loads an LCOV tracefile back into per-file coverage (see
	/// LcovParser::parse_file): { "res://script.gd": { "lines": {...},
	/// "functions": {...}, "branches": {...} }, ... }.
	godot::Dictionary load_lcov(const godot::String &p_path) const;

	godot::String get_version() const;

	/// True when this Godot binary can record coverage: an active
	/// EngineDebugger and the coverage line hook of the gdcov engine patch
	/// (see LineHitRecorder). A stock binary returns false, so coverage
	/// cleanly no-ops.
	bool has_gdcov_line_hook() const;

	/// True when this process was started for coverage: the coverage commands
	/// pass the user argument settings::COVERAGE_RUN_ARGUMENT. Every other
	/// process (a plain or debug test run, the editor) runs no coverage code.
	static bool was_started_for_coverage();

	/// Arms line tracking when the extension loads, before any script runs,
	/// but only in a gdcov runner started by a coverage command (user argument
	/// settings::COVERAGE_RUN_ARGUMENT): code gdUnit4 executes before its
	/// session hooks start (member initializers of its runner objects, static
	/// initializers of scripts loaded early) is recorded too. Without the
	/// argument it returns at once.
	void arm_at_engine_start();

	/// Session startup of the gdUnit4 test session hook. Outside a coverage run
	/// (was_started_for_coverage()) it returns at once: inactive, empty message. In a
	/// coverage run it consumes the session mode and reports the tracking
	/// armed at engine start, or applies the configured filters and arms
	/// tracking now when it is not armed yet (a second session in the same
	/// process). Requires the gdcov runner.
	/// Returns { active: bool, partial: bool, message: String }.
	godot::Dictionary hook_startup();

	/// Session shutdown of the gdUnit4 test session hook: collects the
	/// recorded hits, disarms tracking, exports the LCOV report to the
	/// configured path and then rewrites the export stamp
	/// (settings::EXPORT_STAMP_FILE).
	/// Returns { success: bool, partial: bool, message: String, error: String }.
	godot::Dictionary hook_shutdown();

	/// True if in-process line tracking is currently armed.
	bool is_armed() const { return armed; }
	/// True when the current tracking was armed at engine start, before any
	/// script ran (arm_at_engine_start()).
	bool is_armed_at_engine_start() const { return armed && armed_at_engine_start; }

	/// Consumes the one-shot session-mode file (settings::SESSION_MODE_FILE,
	/// written by GdUnit4CoverageRunner before spawning the runner) and
	/// deletes it, so a leftover can not leak the mode into a later run.
	/// Returns true for a partial run; a missing file means overall.
	static bool consume_session_mode_file();

protected:
	static void _bind_methods();

private:
	/// Registers all tracked scripts and starts recording their candidate
	/// executable lines through the gdcov line hook.
	/// Returns { armed: bool, scripts: int, lines: int, reason: String }.
	godot::Dictionary arm_coverage();
	/// Resets the collected data, applies the configured filters and arms.
	godot::Dictionary configure_and_arm();
	/// The hook_startup() message of an armed session.
	godot::String armed_message() const;
	/// Replaces the collector's hit counts with the hits recorded so far.
	/// Does nothing while tracking is not armed.
	void refresh_coverage_hits();
	void disarm_coverage();
	/// Persists the scripts this partial run touched (one res:// path per
	/// line, settings::TOUCHED_SCRIPTS_FILE) so the editor's report panel can
	/// auto-scope its view to them; overall runs delete a stale file instead.
	void save_touched_scripts() const;
	/// Rewrites settings::EXPORT_STAMP_FILE with a value unique per export.
	void save_export_stamp() const;

	CoverageCollector collector;
	bool armed = false;
	bool armed_at_engine_start = false;
	int64_t armed_script_count = 0;
	int64_t armed_line_count = 0;
	bool partial_session = false;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_SINGLETON_H
