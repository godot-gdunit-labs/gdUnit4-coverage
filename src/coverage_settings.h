// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Project setting names and defaults shared between the runner-side hook
// implementation and the editor plugin.

#ifndef GDUNIT4_COVERAGE_COVERAGE_SETTINGS_H
#define GDUNIT4_COVERAGE_COVERAGE_SETTINGS_H

#include "gdunit4_contract.h"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gdunit4_coverage {
namespace settings {

// The single source of the extension version; the release pipeline checks the
// tag against its "version" key.
inline constexpr const char *PLUGIN_CFG = "res://addons/gdunit4_coverage/plugin.cfg";

// Read at runtime, not compiled in: a version bump recompiles nothing. Empty
// in an exported game that leaves plugin.cfg out.
inline godot::String version() {
	godot::Ref<godot::ConfigFile> plugin_cfg;
	plugin_cfg.instantiate();
	if (plugin_cfg->load(PLUGIN_CFG) != godot::OK) {
		return "";
	}
	return plugin_cfg->get_value("plugin", "version", "");
}

// LCOV report target path (res:// and user:// supported).
inline constexpr const char *LCOV_PATH = "gdunit4_coverage/export/lcov_path";
inline constexpr const char *DEFAULT_LCOV_PATH = "user://coverage/coverage.lcov";

// Automatically display the coverage gutter after a test session finished.
inline constexpr const char *SHOW_COVERAGE_GUTTER = "gdunit4_coverage/editor/show_coverage_gutter";

// Path to the gdcov runner binary (the patched Godot that records coverage
// in-process). An editor setting, not a project setting - the binary is
// machine- and OS-specific (see GdcovRunnerSetting). Required by the editor
// coverage commands, since the editor itself cannot be a gdcov build. Empty by
// default - "Setup Coverage Runner" downloads gdcov and sets it.
inline constexpr const char *RUNNER_PATH = "gdunit4_coverage/runner/gdcov_path";

// manifest.json location for the "Setup Coverage Runner" download command.
// Maps "<major>.<minor>[.<patch>]-<status>" -> "<platform>-<arch>" -> asset url + sha256
// (schema produced by scripts/build_gdcov_manifest.py). Points at the
// gdUnit4-coverage GitHub release assets - public release downloads need no
// auth, so there is no token setting. An editor setting, like RUNNER_PATH:
// it decides which program the editor installs and later runs, so it must
// not come from a project file. Not shown in the settings dialog (an
// override for forks and mirrors only).
inline constexpr const char *MANIFEST_URL = "gdunit4_coverage/runner/manifest_url";
inline constexpr const char *DEFAULT_MANIFEST_URL =
		"https://github.com/godot-gdunit-labs/gdUnit4-coverage/releases/latest/download/manifest.json";

// Removed project setting: execution counts are always recorded now. A value
// left in project.godot is removed at editor start.
inline constexpr const char *LEGACY_COUNT_HITS = "gdunit4_coverage/runner/count_hits";

// One-shot session-mode sidecar: GdUnit4CoverageRunner writes it right before
// spawning the gdcov runner, hook_startup() consumes it (read + delete) inside
// the spawned process. Content SESSION_MODE_PARTIAL marks a partial run
// (inspector selection, merged into the running LCOV total);
// anything else or a missing file (e.g. CLI runs) is a full/overall run.
// Lives under user:// because that path resolves identically in the editor
// and the spawned runner. Not a GdUnitRunnerConfig field: that class is
// gdUnit4 code with a fixed save_config() key set.
inline constexpr const char *SESSION_MODE_FILE = "user://coverage/session_mode.cfg";
inline constexpr const char *SESSION_MODE_PARTIAL = "partial";
inline constexpr const char *SESSION_MODE_OVERALL = "overall";

// The spawned runner's own engine log (--log-file), overwritten every run.
// --no-window suppresses its console, so without this the runner's output is
// otherwise unavailable whenever it fails or hangs before streaming any
// events back over gdUnit4's TCP server - the one place left to look.
inline constexpr const char *RUNNER_LOG_FILE = "user://coverage/gdcov.log";

// User argument ('-- --gdunit4-coverage') the coverage commands pass to the
// gdcov runner. Only with it the runner arms tracking when the extension
// loads; without it nothing of the coverage code runs before the session
// hook. Godot keeps arguments after '--' out of OS.get_cmdline_args(), so
// gdUnit4's argument parser never sees it.
inline constexpr const char *COVERAGE_RUN_ARGUMENT = "--gdunit4-coverage";

// One-shot list of the scripts a partial run touched (one res:// path per
// line): written by hook_shutdown() in the runner process, consumed by the
// report panel's SESSION_CLOSE refresh in the editor to auto-scope the view
// to what the run actually covered. Overall runs delete a stale file.
inline constexpr const char *TOUCHED_SCRIPTS_FILE = "user://coverage/last_run_touched.cfg";

// One-line export stamp, rewritten by hook_shutdown() after every successful
// LCOV export with a value unique per export. The editor compares it against
// the value seen at session start to detect a new report - the file mtime
// has one-second resolution and misses two exports within the same second.
inline constexpr const char *EXPORT_STAMP_FILE = "user://coverage/last_export.stamp";

// res:// path prefixes included in / excluded from coverage tracking. A
// prefix matches whole path segments: "res://src" covers "res://src/a.gd"
// but not "res://src_old/a.gd".
inline constexpr const char *INCLUDE_PATHS = "gdunit4_coverage/filter/include_paths";
inline constexpr const char *EXCLUDE_PATHS = "gdunit4_coverage/filter/exclude_paths";
// The gdUnit4 framework: the default exclude filter keeps it out, other
// addons of the project are measured.
inline constexpr const char *DEFAULT_EXCLUDE_PATH = "res://addons/gdUnit4/";
// The plugin's own folder: never tracked, whatever exclude_paths holds, so
// the coverage tooling does not show up in the project's coverage.
inline constexpr const char *PLUGIN_PATH = "res://addons/gdunit4_coverage/";

// Default exclude filter: the gdUnit4 addon, so the test framework does not
// count as covered code.
inline godot::PackedStringArray default_exclude_paths() {
	godot::PackedStringArray paths;
	paths.push_back(DEFAULT_EXCLUDE_PATH);
	return paths;
}

// The hint for a coverage run that tracked no script, naming the active
// filters.
inline godot::String no_tracked_scripts_hint() {
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	const godot::PackedStringArray include_paths = project_settings->get_setting(INCLUDE_PATHS, godot::PackedStringArray());
	const godot::PackedStringArray exclude_paths = project_settings->get_setting(EXCLUDE_PATHS, default_exclude_paths());
	return godot::vformat("No script was tracked: the filters exclude every script (include_paths: [%s], exclude_paths: [%s]). "
						  "Change them in Project Settings > Gdunit4 Coverage > Filter.",
			godot::String(", ").join(include_paths), godot::String(", ").join(exclude_paths));
}

// How coverage is visualized in the script editor.
inline constexpr const char *VIEW_MODE = "gdunit4_coverage/visualization/view_mode";
inline constexpr const char *VIEW_MODE_HINT = "Gutter Only,Gutter And Line Colors,Line Colors Only";
inline constexpr int VIEW_MODE_GUTTER_ONLY = 0;
inline constexpr int VIEW_MODE_GUTTER_AND_LINES = 1;
inline constexpr int VIEW_MODE_LINES_ONLY = 2;

// Coverage colors; partial marks branch lines with untaken arms.
inline constexpr const char *COLOR_COVERED = "gdunit4_coverage/visualization/color_covered";
inline constexpr const char *COLOR_UNCOVERED = "gdunit4_coverage/visualization/color_uncovered";
inline constexpr const char *COLOR_PARTIAL = "gdunit4_coverage/visualization/color_partial";
inline const godot::Color DEFAULT_COLOR_COVERED(0.36f, 0.78f, 0.36f, 0.85f);
inline const godot::Color DEFAULT_COLOR_UNCOVERED(0.86f, 0.31f, 0.31f, 0.85f);
inline const godot::Color DEFAULT_COLOR_PARTIAL(0.87f, 0.69f, 0.23f, 0.85f);

// Render per-line hit counts as text inside the coverage gutter.
inline constexpr const char *SHOW_HIT_COUNTS = "gdunit4_coverage/visualization/show_hit_counts";

// Coverage-percentage thresholds of the report panel: >= good renders in the
// covered color, >= warn in the partial color, below in the uncovered color.
inline constexpr const char *REPORT_THRESHOLD_GOOD = "gdunit4_coverage/report/threshold_good_percent";
inline constexpr double DEFAULT_REPORT_THRESHOLD_GOOD = 75.0;
inline constexpr const char *REPORT_THRESHOLD_WARN = "gdunit4_coverage/report/threshold_warn_percent";
inline constexpr double DEFAULT_REPORT_THRESHOLD_WARN = 50.0;

} // namespace settings
} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_SETTINGS_H
