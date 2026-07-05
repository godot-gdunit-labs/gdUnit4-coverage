// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Native coverage command layer: the four "Run ... with Coverage" commands
// and the script editor / FileSystem context menu handlers.
//
// Deliberately independent of GdUnitCommandHandler: the handler's command
// registry is a typed Dictionary[String, GdUnitBaseCommand] that cannot hold
// native objects, so the commands register their own Command Palette entries
// (under the "GdUnit4/<name>" keys) and track gdUnit4's session
// state via the SESSION_START/SESSION_CLOSE events instead of the private
// test_session_command.

#ifndef GDUNIT4_COVERAGE_COVERAGE_COMMANDS_H
#define GDUNIT4_COVERAGE_COVERAGE_COMMANDS_H

#include "coverage_runner_downloader.h"
#include "gdunit4_reflection.h"
#include "integration/coverage_runner.h"

#include <godot_cpp/classes/editor_context_menu_plugin.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable.hpp>

namespace gdunit4_coverage {

class GdUnit4CoverageRunnerSetupPrompt;

/// The coverage run commands. Owned by GdUnit4CoverageEditorIntegration; all
/// entry points (tool menu, inspector popup, context menus, Command
/// Palette, E2E driver) call the run_* methods directly.
class GdUnit4CoverageCommands : public godot::Object {
	GDCLASS(GdUnit4CoverageCommands, godot::Object)

public:
	// Command names: shown in the Command Palette and the menus, and the
	// palette key "GdUnit4/<name>".
	static constexpr const char *COMMAND_INSPECTOR = "Run Inspector Tests with Coverage";
	static constexpr const char *COMMAND_SCRIPT_EDITOR = "Run ScriptEditor Tests with Coverage";
	static constexpr const char *COMMAND_FILESYSTEM = "Run FileSystem Tests with Coverage";
	static constexpr const char *COMMAND_SETUP_RUNNER = "Setup Coverage Runner";
	static constexpr const char *COMMAND_STOP_RUN = "Stop Coverage Run";

	/// Loads the gdUnit4 reflection, creates the native coverage runner and
	/// registers the Command Palette entries. Returns readiness.
	bool setup();
	/// Removes the Command Palette entries again (plugin disabled).
	void teardown();
	bool is_ready() const { return ready; }

	/// Overall run: discovers all tests (GdUnitTestDiscoverer.run(), also
	/// populating the inspector tree) and runs them on the gdcov runner -
	/// only this run may replace the running LCOV total.
	void run_tests_with_coverage();
	/// Partial run of the tests selected in the gdUnit4 inspector tree.
	void run_inspector_tests_with_coverage();
	/// Partial run of the test suite opened in the script editor
	/// (whole-suite semantics: the merge granularity is per script anyway).
	void run_script_editor_tests_with_coverage();
	/// Partial run of the given FileSystem paths (directories + suites).
	void run_filesystem_tests_with_coverage(const godot::PackedStringArray &p_paths);
	/// Partial run of the current FileSystem dock selection (Command Palette).
	void run_selected_filesystem_tests_with_coverage();
	/// Terminates the running gdcov runner on user request, e.g. one that
	/// hangs without closing its session; reports when nothing runs.
	void stop_coverage_run();
	/// The stop button of the gdUnit4 inspector: stops a running coverage
	/// run, a gdUnit4 run is left to gdUnit4's own stop command.
	void _on_inspector_stop_pressed();
	/// Re-emits the runner's start as "coverage_run_started".
	void _on_runner_started(int64_t p_test_count, bool p_partial);

	/// Node infrastructure (an HTTPRequest child) the downloader needs comes
	/// from GdUnit4CoverageEditorIntegration (a Node); this class only owns the
	/// orchestration (Command Palette entry, toast reporting).
	void set_downloader(GdUnit4CoverageRunnerDownloader *p_downloader);
	/// Owned by the editor plugin alongside the downloader; setup_coverage_runner()
	/// pops its confirm/progress dialog instead of starting the download
	/// silently.
	void set_setup_prompt(GdUnit4CoverageRunnerSetupPrompt *p_setup_prompt);
	/// Downloads and installs the gdcov runner matching this editor's Godot
	/// minor ("Setup Coverage Runner").
	void setup_coverage_runner();
	void _on_setup_message(int64_t p_severity, const godot::String &p_message);

	/// True while a coverage run or a gdUnit4 test session is in progress.
	bool is_running() const;
	/// True while the spawned gdcov runner process is alive - identifies an
	/// editor-spawned coverage session at SESSION_CLOSE time (the runner is
	/// terminated 0.5 s after the close event).
	bool is_runner_active() const;
	/// Terminates a still-running gdcov runner (E2E teardown).
	void stop();
	/// SESSION_START/SESSION_CLOSE tracking, fed by the editor plugin's
	/// gdunit_event handler.
	void set_session_active(bool p_active) {
		session_active = p_active;
	}

	/// The shared "Play" icon tinted sea-green (GdUnitUiTools.get_icon
	/// equivalent), used by every coverage menu entry.
	godot::Ref<godot::Texture2D> command_icon();

	const GdUnit4Reflection &api() const { return reflection; }

	/// Presents a runner problem report as an editor toast (severity values
	/// match EditorToaster::Severity).
	void _on_runner_message(int64_t p_severity, const godot::String &p_message);
	/// Sink callable for the synchronous per-script discovery.
	void _on_test_discovered(const godot::Variant &p_test_case);
	/// Continuation of the overall run's discovery coroutine.
	void _on_overall_tests_discovered(const godot::Variant &p_result);
	/// Context menu callbacks - the engine invokes them with the selection,
	/// which is ignored (script editor) or filtered downstream (filesystem).
	void _context_menu_run_script_editor(const godot::Variant &p_selected);
	void _context_menu_run_filesystem(const godot::Variant &p_selected);

protected:
	static void _bind_methods();

private:
	/// Common guard: ready, nothing running, gdcov runner configured.
	bool can_start_run();
	/// Editor toast notification (falls back to the engine log when the
	/// toaster is unavailable).
	void show_toast(int64_t p_severity, const godot::String &p_message);
	/// Discovers the tests of the given suite scripts (emitting the discover
	/// events so the inspector tree updates) and returns them.
	godot::Array discover_suite_tests(const godot::Array &p_suite_scripts);
	void execute_runner(const godot::Array &p_tests, bool p_partial);
	/// Kills the runner and closes the session it started, so the inspector
	/// leaves its running state.
	void terminate_run();
	/// Connects the gdUnit4 inspector stop button once it exists.
	void connect_inspector_stop_button();
	void disconnect_inspector_stop_button();

	GdUnit4Reflection reflection;
	godot::Ref<GdUnit4CoverageRunner> coverage_runner;
	// Not owned - lives as long as the editor plugin (which owns the Node
	// tree the downloader's HTTPRequest child needs).
	GdUnit4CoverageRunnerDownloader *downloader = nullptr;
	// Not owned - same lifetime note as downloader above.
	GdUnit4CoverageRunnerSetupPrompt *setup_prompt = nullptr;
	// Accumulator of discover_suite_tests' sink callable.
	godot::Array pending_tests;
	// Keeps the overall run's discovery coroutine state alive until its
	// "completed" signal fired (the state is RefCounted).
	godot::Variant pending_discovery_state;
	godot::Ref<godot::Texture2D> icon;
	// The connected inspector stop button; freed with the gdUnit4 dock.
	godot::ObjectID inspector_stop_button;
	bool session_active = false;
	bool ready = false;
};

/// "Run Tests with Coverage" in the script editor context menu, visible when
/// the open script is a gdUnit4 test suite. One instance per slot
/// (CONTEXT_SLOT_SCRIPT_EDITOR and _SCRIPT_EDITOR_CODE).
class GdUnit4CoverageScriptEditorContextMenu : public godot::EditorContextMenuPlugin {
	GDCLASS(GdUnit4CoverageScriptEditorContextMenu, godot::EditorContextMenuPlugin)

public:
	void _popup_menu(const godot::PackedStringArray &p_paths) override;
	void set_commands(GdUnit4CoverageCommands *p_commands) { commands = p_commands; }

protected:
	static void _bind_methods() {}

private:
	GdUnit4CoverageCommands *commands = nullptr;
};

/// "Run Tests with Coverage" in the FileSystem dock context menu, visible
/// when the selection contains directories or gdUnit4 test suites.
class GdUnit4CoverageFileSystemContextMenu : public godot::EditorContextMenuPlugin {
	GDCLASS(GdUnit4CoverageFileSystemContextMenu, godot::EditorContextMenuPlugin)

public:
	void _popup_menu(const godot::PackedStringArray &p_paths) override;
	void set_commands(GdUnit4CoverageCommands *p_commands) { commands = p_commands; }

protected:
	static void _bind_methods() {}

private:
	GdUnit4CoverageCommands *commands = nullptr;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_COMMANDS_H
