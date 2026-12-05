// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_singleton.h"

#include "coverage/lcov_parser.h"
#include "coverage/line_analyzer.h"
#include "coverage/reporter.h"
#include "coverage_settings.h"
#include "integration/line_hit_recorder.h"
#include "integration/script_scanner.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine_debugger.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <map>

namespace gdunit4_coverage {

void GdUnit4Coverage::reset() {
	collector.reset();
}

godot::Dictionary GdUnit4Coverage::get_summary() {
	refresh_coverage_hits();
	return collector.get_summary();
}

godot::Dictionary GdUnit4Coverage::get_script_coverage(const godot::String &p_script_path) {
	refresh_coverage_hits();
	return collector.get_script_coverage(p_script_path);
}

godot::Error GdUnit4Coverage::export_lcov(const godot::String &p_path) {
	refresh_coverage_hits();
	return LcovReporter::write_file(collector.get_data(), p_path);
}

godot::Error GdUnit4Coverage::export_lcov_merged(const godot::String &p_path) {
	refresh_coverage_hits();
	return LcovReporter::write_merged(collector.get_data(), p_path);
}

godot::Dictionary GdUnit4Coverage::load_lcov(const godot::String &p_path) const {
	return LcovParser::parse_file(p_path);
}

godot::String GdUnit4Coverage::get_version() const {
	return settings::version();
}

bool GdUnit4Coverage::has_gdcov_line_hook() const {
	godot::EngineDebugger *debugger = godot::EngineDebugger::get_singleton();
	return debugger != nullptr && debugger->is_active() && LineHitRecorder::is_supported();
}

bool GdUnit4Coverage::consume_session_mode_file() {
	if (!godot::FileAccess::file_exists(settings::SESSION_MODE_FILE)) {
		return false;
	}
	const godot::String mode = godot::FileAccess::get_file_as_string(settings::SESSION_MODE_FILE).strip_edges();
	godot::DirAccess::remove_absolute(godot::ProjectSettings::get_singleton()->globalize_path(settings::SESSION_MODE_FILE));
	return mode == settings::SESSION_MODE_PARTIAL;
}

bool GdUnit4Coverage::was_started_for_coverage() {
	return godot::OS::get_singleton()->get_cmdline_user_args().has(settings::COVERAGE_RUN_ARGUMENT);
}

godot::Dictionary GdUnit4Coverage::hook_startup() {
	godot::Dictionary result;
	result["active"] = false;
	result["partial"] = false;
	result["message"] = godot::String();
	// The hook takes part in every gdUnit4 session ("Run Tests", "Debug
	// Tests", CI): only a run started for coverage goes further.
	if (!was_started_for_coverage()) {
		return result;
	}
	// Consumed before any further early return: even an inactive session
	// (stock binary) must not leave the one-shot mode file behind.
	partial_session = consume_session_mode_file();
	result["partial"] = partial_session;

	// Coverage records in-process inside the gdcov runner; a stock Godot
	// binary has no coverage line hook.
	if (!has_gdcov_line_hook()) {
		godot::EngineDebugger *debugger = godot::EngineDebugger::get_singleton();
		if (debugger == nullptr || !debugger->is_active()) {
			result["message"] = "Coverage tracking inactive: no active debugger. Run the tests with the gdcov runner (launched with -d).";
		} else {
			result["message"] = "Coverage tracking inactive: this Godot binary has no coverage support. Run the tests with the gdcov runner, an outdated gdcov is updated by \"Setup Coverage Runner\".";
		}
		return result;
	}

	if (armed) {
		result["active"] = true;
		result["message"] = armed_message();
		return result;
	}
	const godot::Dictionary arm_result = configure_and_arm();
	if (bool(arm_result["armed"])) {
		result["active"] = true;
		result["message"] = armed_message();
	} else {
		result["message"] = godot::vformat("Coverage tracking inactive: %s", godot::String(arm_result["reason"]));
	}
	return result;
}

void GdUnit4Coverage::arm_at_engine_start() {
	// Only a coverage command passes the argument; every other process stops
	// here, before any coverage code runs.
	if (!was_started_for_coverage()) {
		return;
	}
	if (armed || !has_gdcov_line_hook()) {
		return;
	}
	const godot::Dictionary arm_result = configure_and_arm();
	armed_at_engine_start = bool(arm_result["armed"]);
}

godot::Dictionary GdUnit4Coverage::configure_and_arm() {
	reset();
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	collector.set_include_filters(project_settings->get_setting(settings::INCLUDE_PATHS, godot::PackedStringArray()));
	collector.set_exclude_filters(project_settings->get_setting(settings::EXCLUDE_PATHS, settings::default_exclude_paths()));
	armed_at_engine_start = false;
	return arm_coverage();
}

godot::String GdUnit4Coverage::armed_message() const {
	return godot::vformat("Coverage tracking armed%s: %d scripts, %d lines tracked (gdUnit4-coverage v%s).",
			armed_at_engine_start ? " at engine start" : "", armed_script_count, armed_line_count, get_version());
}

godot::Dictionary GdUnit4Coverage::hook_shutdown() {
	godot::Dictionary result;
	result["success"] = true;
	result["partial"] = partial_session;
	result["message"] = godot::String();
	result["error"] = godot::String();

	refresh_coverage_hits();
	disarm_coverage();

	const godot::String lcov_path = godot::ProjectSettings::get_singleton()->get_setting(settings::LCOV_PATH, settings::DEFAULT_LCOV_PATH);
	// The touched-scripts sidecar MUST be final before the LCOV write: the
	// editor refreshes when the report file changes and consumes the sidecar
	// in that refresh - written afterwards it can be missed (observed as a
	// lost auto scope on fast CI runners).
	save_touched_scripts();
	// A partial run merges into the running total; only an overall run may
	// replace the report wholesale.
	const godot::Error error = partial_session ? export_lcov_merged(lcov_path) : export_lcov(lcov_path);
	if (error != godot::OK) {
		result["success"] = false;
		result["error"] = godot::vformat("LCOV export to '%s' failed: %s", lcov_path, godot::UtilityFunctions::error_string(error));
		return result;
	}
	// Written last: a changed stamp tells the editor the report is complete.
	save_export_stamp();

	const godot::Dictionary summary = get_summary();
	if (collector.get_data().empty()) {
		result["message"] = godot::vformat("Coverage: %s", settings::no_tracked_scripts_hint());
	} else if (partial_session) {
		result["message"] = godot::vformat("Partial coverage: %d/%d lines covered (%.1f%%), report merged into '%s'.",
				int64_t(summary["lines_hit"]), int64_t(summary["lines_found"]), double(summary["coverage_percent"]), lcov_path);
	} else {
		result["message"] = godot::vformat("Coverage: %d/%d lines covered (%.1f%%), report exported to '%s'.",
				int64_t(summary["lines_hit"]), int64_t(summary["lines_found"]), double(summary["coverage_percent"]), lcov_path);
	}
	return result;
}

void GdUnit4Coverage::save_touched_scripts() const {
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	// Overall runs must not leave a stale touched list behind - the panel
	// would auto-scope to a previous partial run's set.
	if (!partial_session) {
		if (godot::FileAccess::file_exists(settings::TOUCHED_SCRIPTS_FILE)) {
			godot::DirAccess::remove_absolute(project_settings->globalize_path(settings::TOUCHED_SCRIPTS_FILE));
		}
		return;
	}
	const godot::String base_dir = project_settings->globalize_path(godot::String(settings::TOUCHED_SCRIPTS_FILE).get_base_dir());
	const godot::Error dir_error = godot::DirAccess::make_dir_recursive_absolute(base_dir);
	if (dir_error != godot::OK) {
		godot::UtilityFunctions::push_warning(godot::vformat("gdUnit4 Coverage: can't create '%s': %s - the report panel will not scope to this run.",
				base_dir, godot::UtilityFunctions::error_string(dir_error)));
		return;
	}
	godot::String touched;
	for (const auto &entry : collector.get_data()) {
		if (entry.second.covered_line_count() > 0) {
			touched += entry.first;
			touched += "\n";
		}
	}
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(settings::TOUCHED_SCRIPTS_FILE, godot::FileAccess::WRITE);
	if (file.is_null() || !file->store_string(touched)) {
		godot::UtilityFunctions::push_warning(godot::vformat("gdUnit4 Coverage: can't write '%s' - the report panel will not scope to this run.",
				settings::TOUCHED_SCRIPTS_FILE));
	}
}

void GdUnit4Coverage::save_export_stamp() const {
	const godot::String stamp = godot::vformat("%d-%d-%d", godot::OS::get_singleton()->get_process_id(),
			int64_t(godot::Time::get_singleton()->get_unix_time_from_system() * 1000.0), int64_t(godot::Time::get_singleton()->get_ticks_usec()));
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(settings::EXPORT_STAMP_FILE, godot::FileAccess::WRITE);
	if (file.is_null() || !file->store_string(stamp)) {
		godot::UtilityFunctions::push_warning(godot::vformat("gdUnit4 Coverage: can't write '%s' - the editor may not refresh the coverage display.",
				settings::EXPORT_STAMP_FILE));
	}
}

godot::Dictionary GdUnit4Coverage::arm_coverage() {
	godot::Dictionary result;
	result["armed"] = false;
	result["scripts"] = 0;
	result["lines"] = 0;
	result["reason"] = godot::String();

	if (armed) {
		result["armed"] = true;
		result["reason"] = "already armed";
		return result;
	}

	if (!has_gdcov_line_hook()) {
		result["reason"] = "not running under the gdcov coverage runner";
		return result;
	}

	const godot::PackedStringArray scripts = ScriptScanner::tracked_scripts("res://", collector);

	// From now on every execution of a tracked script line is counted
	// in-process.
	LineHitRecorder::ScriptLines armed_lines;
	int64_t line_count = 0;
	int64_t script_count = 0;
	for (int64_t i = 0; i < scripts.size(); i++) {
		const godot::String &path = scripts[i];
		const godot::String source = godot::FileAccess::get_file_as_string(path);
		if (source.is_empty()) {
			continue;
		}
		const godot::PackedInt32Array lines = GdScriptLineAnalyzer::candidate_lines(source);
		if (lines.is_empty()) {
			continue;
		}
		collector.register_script(path, lines);
		collector.register_functions(path, GdScriptLineAnalyzer::functions(source, lines));
		collector.register_branches(path, GdScriptLineAnalyzer::branches(source, lines));
		armed_lines[path] = lines;
		line_count += lines.size();
		script_count++;
	}

	if (!LineHitRecorder::start(armed_lines)) {
		collector.reset();
		result["reason"] = "the gdcov coverage line hook is not available";
		return result;
	}

	armed = true;
	armed_script_count = script_count;
	armed_line_count = line_count;

	result["armed"] = true;
	result["scripts"] = script_count;
	result["lines"] = line_count;
	return result;
}

void GdUnit4Coverage::refresh_coverage_hits() {
	if (!armed) {
		return;
	}
	// The recorder holds the running totals, so the collector is rebuilt from
	// them instead of adding them up a second time.
	collector.clear_hits();
	for (const auto &entry : LineHitRecorder::collect()) {
		for (const auto &hit : entry.second) {
			collector.record_line_hits(entry.first, hit.first, hit.second);
		}
	}
}

void GdUnit4Coverage::disarm_coverage() {
	if (!armed) {
		return;
	}
	LineHitRecorder::stop();
	armed = false;
	armed_at_engine_start = false;
}

void GdUnit4Coverage::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("reset"), &GdUnit4Coverage::reset);
	godot::ClassDB::bind_method(godot::D_METHOD("get_summary"), &GdUnit4Coverage::get_summary);
	godot::ClassDB::bind_method(godot::D_METHOD("get_script_coverage", "script_path"), &GdUnit4Coverage::get_script_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("export_lcov", "path"), &GdUnit4Coverage::export_lcov);
	godot::ClassDB::bind_method(godot::D_METHOD("export_lcov_merged", "path"), &GdUnit4Coverage::export_lcov_merged);
	godot::ClassDB::bind_method(godot::D_METHOD("load_lcov", "path"), &GdUnit4Coverage::load_lcov);
	godot::ClassDB::bind_method(godot::D_METHOD("get_version"), &GdUnit4Coverage::get_version);
	godot::ClassDB::bind_method(godot::D_METHOD("has_gdcov_line_hook"), &GdUnit4Coverage::has_gdcov_line_hook);
	godot::ClassDB::bind_static_method("GdUnit4Coverage", godot::D_METHOD("was_started_for_coverage"), &GdUnit4Coverage::was_started_for_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("hook_startup"), &GdUnit4Coverage::hook_startup);
	godot::ClassDB::bind_method(godot::D_METHOD("hook_shutdown"), &GdUnit4Coverage::hook_shutdown);
	godot::ClassDB::bind_method(godot::D_METHOD("is_armed"), &GdUnit4Coverage::is_armed);
	godot::ClassDB::bind_method(godot::D_METHOD("is_armed_at_engine_start"), &GdUnit4Coverage::is_armed_at_engine_start);
}

} // namespace gdunit4_coverage
