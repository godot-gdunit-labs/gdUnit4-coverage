// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Editor integration of gdUnit4-Coverage. Hosted by the addon's GDScript
// plugin (addons/gdunit4_coverage/plugin.gd), which adds it as a child while
// the plugin is enabled in Project Settings > Plugins; menus, docks and
// context menus are registered through that host EditorPlugin. It owns the coverage
// display: it listens for the gdUnit4 test session close event, loads the
// exported LCOV report and hands it to GdUnit4CoverageScriptDecorator, which
// draws gutter and line colors in the script editor.
//
// It also owns the native command layer: the "Run ... with
// Coverage" commands (tool menu, inspector popup, script editor + FileSystem
// context menus, Command Palette) live in GdUnit4CoverageCommands and are
// wired up here; the gdcov process spawn is the native GdUnit4CoverageRunner.

#ifndef GDUNIT4_COVERAGE_COVERAGE_EDITOR_INTEGRATION_H
#define GDUNIT4_COVERAGE_COVERAGE_EDITOR_INTEGRATION_H

#include "coverage_commands.h"
#include "gdunit4_contract.h"

#include <godot_cpp/classes/editor_dock.hpp>
#include <godot_cpp/classes/editor_plugin.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/popup_menu.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace gdunit4_coverage {

class GdUnit4CoverageReportPanel;
class GdUnit4CoverageScriptDecorator;
class GdUnit4CoverageRunnerSetupPrompt;

/// Editor-side coverage integration: gutter visualization, the Coverage
/// report panel in the bottom dock and the coverage run commands.
class GdUnit4CoverageEditorIntegration : public godot::Node {
	GDCLASS(GdUnit4CoverageEditorIntegration, godot::Node)

public:
	void _enter_tree() override;
	void _exit_tree() override;
	void _process(double p_delta) override;

	/// Loads the last exported LCOV report and shows the coverage gutter
	/// (tool menu entry).
	void show_last_report();
	/// Removes the coverage gutter from all open script editors (tool menu
	/// entry).
	void clear_display();

	/// Command entry points, delegating to GdUnit4CoverageCommands (bound
	/// so the tool menu, the injected inspector popup and the E2E driver
	/// can call them).
	void run_tests_with_coverage();
	void run_inspector_tests_with_coverage();
	void run_script_editor_tests_with_coverage();
	void run_filesystem_tests_with_coverage(const godot::PackedStringArray &p_paths);
	/// Terminates a running coverage run, e.g. a gdcov runner that hangs
	/// without ever closing its session (tool menu entry, report panel Stop button).
	void stop_coverage_run();
	/// Downloads and installs the gdcov runner matching this editor's Godot
	/// minor ("Setup Coverage Runner").
	void setup_coverage_runner();
	bool is_coverage_running() const;
	/// Terminates a running coverage run without a toast (E2E teardown).
	void terminate_coverage_run();
	/// True once the native commands finished their setup (E2E setup wait).
	bool are_commands_registered() const;

	/// gdUnit4 'gdunit_event' signal handler (editor side).
	void _on_gdunit_event(const godot::Variant &p_event);
	/// SESSION_CLOSE follow-up: polls until the runner's report export
	/// landed (the close event can race the file write), then refreshes
	/// gutter and panel; gives up after a few attempts for sessions that
	/// produce no report.
	void _poll_session_report();
	/// Run status of the report panel: a coverage run started, was stopped
	/// by the user, and the watch for a runner that exits without closing
	/// its session.
	void _on_coverage_run_started(int64_t p_test_count, bool p_partial);
	void _on_coverage_run_stopped();
	void _watch_coverage_run();
	/// gdUnit4 'gdunit_client_disconnected' handler - clears the
	/// session-active flag should a runner die without SESSION_CLOSE.
	void _on_gdunit_client_disconnected(int64_t p_client_id);
	/// Injected inspector context menu entry handlers.
	void _on_coverage_menu_index_pressed(int64_t p_index);
	void _on_coverage_menu_about_to_popup();

protected:
	static void _bind_methods();

private:
	/// The addon's GDScript EditorPlugin this node is a child of.
	godot::EditorPlugin *host() const;
	void register_project_settings() const;
	static void register_setting(const godot::String &p_name, const godot::Variant &p_default_value,
			godot::PropertyHint p_hint = godot::PROPERTY_HINT_NONE, const godot::String &p_hint_string = godot::String());
	void load_gdunit_event_types();
	void connect_gdunit_signals();

	/// One-time setup of the native command layer once the editor is fully
	/// up (first process frame): commands, tool menu entry, context menu
	/// plugins, Command Palette.
	void setup_commands();
	/// Pops GdUnit4CoverageRunnerSetupPrompt once at startup if no gdcov
	/// runner is configured/present for this editor's Godot minor and an
	/// automatic download exists for this platform.
	void maybe_prompt_runner_setup();
	/// Injects the "Run Tests with Coverage" entry into gdUnit4's inspector
	/// tree context menu (vendored fixed-item PopupMenu, no registration
	/// API). Retried from _process until the menu exists.
	bool try_inject_inspector_menu_entry();
	void remove_inspector_menu_entry();

	/// Parses the LCOV report and applies it to the currently visible script
	/// editor. With p_notify_missing a missing report file is reported.
	void display_report(bool p_notify_missing);
	static godot::String lcov_path();
	/// Content of settings::EXPORT_STAMP_FILE, empty when there is none.
	static godot::String read_export_stamp();

	GdUnit4CoverageScriptDecorator *decorator = nullptr;
	// The dock hosting the Coverage report panel; owned by this node.
	godot::EditorDock *report_dock = nullptr;
	// The Coverage report panel, a child of report_dock.
	GdUnit4CoverageReportPanel *report_panel = nullptr;
	// Native command layer; owned by this node.
	GdUnit4CoverageCommands *commands = nullptr;
	// gdcov download command; owned by this node, handed to
	// commands via set_downloader() for orchestration.
	GdUnit4CoverageRunnerDownloader *downloader = nullptr;
	// Startup confirm/progress popup for the gdcov download; owned by this
	// plugin, only shown once per editor session (see maybe_prompt_runner_setup()).
	GdUnit4CoverageRunnerSetupPrompt *setup_prompt = nullptr;
	godot::Ref<GdUnit4CoverageScriptEditorContextMenu> script_editor_menu;
	godot::Ref<GdUnit4CoverageScriptEditorContextMenu> script_editor_code_menu;
	godot::Ref<GdUnit4CoverageFileSystemContextMenu> filesystem_menu;
	// gdUnit4's inspector tree popup with the injected coverage entry (the
	// object id guards against the vendored menu being freed under us).
	godot::PopupMenu *inspector_context_menu = nullptr;
	godot::ObjectID inspector_context_menu_id;
	bool commands_setup_attempted = false;
	bool entry_points_registered = false;
	bool inspector_menu_injected = false;
	int inspector_menu_attempts = 0;
	bool active = false;
	bool gdunit_signals_connected = false;
	double watch_time_sec = 0.0;
	// GdUnitEvent type ids, resolved from the gdUnit4 sources at load.
	int64_t event_type_session_start = gdunit4::DEFAULT_EVENT_SESSION_START;
	int64_t event_type_session_close = gdunit4::DEFAULT_EVENT_SESSION_CLOSE;
	int64_t event_type_testcase_after = gdunit4::DEFAULT_EVENT_TESTCASE_AFTER;
	// The export stamp is the change signal: every export rewrites it with a
	// unique value, also when a partial run re-measures byte-identical
	// content. The close-handler poll covers the race with the runner's
	// export landing after SESSION_CLOSE.
	godot::String export_stamp_at_session_start;
	int report_poll_attempts = 0;
	// True while the close-poll waits for OUR spawned runner to exit (the
	// deterministic own-session signal); false = foreign-session heuristic.
	bool own_session_pending = false;
	// Whether the close-poll refreshes the script editor display too
	// (editor/show_coverage_gutter); the report panel always follows our own runs.
	bool display_after_session = true;
	// Export stamp when our coverage run was spawned: the base of the panel's
	// "report updated" check (SESSION_START can arrive after a fast run's
	// export, in the same frame as its SESSION_CLOSE).
	godot::String export_stamp_at_run_start;
	// True while _watch_coverage_run() is scheduled.
	bool run_watch_pending = false;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_EDITOR_INTEGRATION_H
