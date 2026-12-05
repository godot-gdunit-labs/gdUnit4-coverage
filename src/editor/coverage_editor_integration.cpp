// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_editor_integration.h"

#include "coverage/lcov_parser.h"
#include "coverage_report_panel.h"
#include "coverage_runner_setup_prompt.h"
#include "coverage_script_decorator.h"
#include "coverage_settings.h"
#include "e2e_flags.h"
#include "gdcov_runner_setting.h"
#include "gdunit4_contract.h"
#include "gdunit4_events.h"
#include "godot_version.h"

#include <godot_cpp/classes/display_server.hpp>
#include <godot_cpp/classes/editor_dock.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

namespace {

constexpr const char *MENU_SHOW_REPORT = "GdUnit4 Coverage: Show Last Report";
constexpr const char *MENU_CLEAR_DISPLAY = "GdUnit4 Coverage: Clear Display";
constexpr const char *MENU_RUN_COVERAGE = "GdUnit4 Coverage: Run Tests with Coverage";
constexpr const char *MENU_SETUP_RUNNER = "GdUnit4 Coverage: Setup Coverage Runner";
constexpr const char *MENU_STOP_RUN = "GdUnit4 Coverage: Stop Coverage Run";

// Item ids injected into gdUnit4's inspector context menu - well clear of
// the menu's own hardcoded ids (0-5, see GdUnitInspectorContextMenu).
constexpr int32_t CONTEXT_MENU_SEPARATOR_ID = 99;
constexpr int32_t CONTEXT_MENU_COVERAGE_ID = 100;
// The injection depends on gdUnit4's vendored inspector UI - retried from
// the watch interval, degrades to a warning (tool menu + Command Palette
// remain as fallbacks).
constexpr int MAX_INSPECTOR_MENU_ATTEMPTS = 15;

// Interval to re-check the coverage server process and the pending
// GdUnitSignals connection.
constexpr double WATCH_INTERVAL_SEC = 2.0;
// After SESSION_CLOSE the report is polled every REPORT_POLL_INTERVAL_SEC,
// at most REPORT_POLL_ATTEMPTS times (5 s), for the runner's export to land.
constexpr double REPORT_POLL_INTERVAL_SEC = 0.25;
constexpr int REPORT_POLL_ATTEMPTS = 20;
// Interval to check that the runner of a coverage run is still alive.
constexpr double RUN_WATCH_INTERVAL_SEC = 1.0;

} // namespace

godot::EditorPlugin *GdUnit4CoverageEditorIntegration::host() const {
	return godot::Object::cast_to<godot::EditorPlugin>(get_parent());
}

void GdUnit4CoverageEditorIntegration::_enter_tree() {
	if (host() == nullptr) {
		godot::UtilityFunctions::push_error("gdUnit4 Coverage: the editor integration must be a child of the addon's EditorPlugin.");
		return;
	}
	if (!godot::FileAccess::file_exists(gdunit4::PLUGIN_CFG)) {
		godot::UtilityFunctions::push_warning("gdUnit4 Coverage: gdUnit4 addon not found, editor coverage integration is disabled.");
		return;
	}

	register_project_settings();

	decorator = memnew(GdUnit4CoverageScriptDecorator);
	decorator->attach();

	host()->add_tool_menu_item(MENU_SHOW_REPORT, godot::Callable(this, "show_last_report"));
	host()->add_tool_menu_item(MENU_CLEAR_DISPLAY, godot::Callable(this, "clear_display"));

	// The command layer (tool menu run entry, context menus, Command
	// Palette) is set up from the first process frame via setup_commands() -
	// the gdUnit4 scripts it reflects on are safely loadable by then.
	commands = memnew(GdUnit4CoverageCommands);

	// The gdcov download command needs an HTTPRequest child to
	// function, hence a real Node in the tree - owned here, the orchestration
	// (Command Palette entry, toasts) lives in commands.
	downloader = memnew(GdUnit4CoverageRunnerDownloader);
	add_child(downloader);
	commands->set_downloader(downloader);

	setup_prompt = memnew(GdUnit4CoverageRunnerSetupPrompt);
	setup_prompt->build_ui();
	add_child(setup_prompt);
	commands->set_setup_prompt(setup_prompt);
	maybe_prompt_runner_setup();

	// The "GdUnit Coverage" report panel in the bottom dock (next to GdUnit Console).
	report_panel = memnew(GdUnit4CoverageReportPanel);
	report_panel->build_ui();
	report_dock = memnew(godot::EditorDock);
	report_dock->set_title("GdUnit Coverage");
	report_dock->set_layout_key("GdUnit4Coverage");
	report_dock->set_default_slot(godot::EditorDock::DOCK_SLOT_BOTTOM);
	report_dock->add_child(report_panel);
	host()->add_dock(report_dock);
	// The panel's Clear (and a missing report on reload) must also remove
	// the coverage gutter and line colors from the script editors.
	report_panel->connect("report_cleared", godot::Callable(this, "clear_display"));
	report_panel->reload_report();

	active = true;
	// Poll until the GdUnitSignals singleton exists (gdUnit4 creates it lazily).
	set_process(true);
	godot::UtilityFunctions::print(godot::vformat(
			"gdUnit4 Coverage: editor integration active (gdcov in-process coverage), v%s.",
			settings::version()));
}

void GdUnit4CoverageEditorIntegration::_exit_tree() {
	if (!active) {
		return;
	}
	active = false;
	set_process(false);

	godot::EditorPlugin *plugin = host();
	plugin->remove_tool_menu_item(MENU_SHOW_REPORT);
	plugin->remove_tool_menu_item(MENU_CLEAR_DISPLAY);

	if (entry_points_registered) {
		plugin->remove_tool_menu_item(MENU_RUN_COVERAGE);
		plugin->remove_tool_menu_item(MENU_STOP_RUN);
		plugin->remove_tool_menu_item(MENU_SETUP_RUNNER);
		plugin->remove_context_menu_plugin(script_editor_menu);
		plugin->remove_context_menu_plugin(script_editor_code_menu);
		plugin->remove_context_menu_plugin(filesystem_menu);
		entry_points_registered = false;
	}
	script_editor_menu.unref();
	script_editor_code_menu.unref();
	filesystem_menu.unref();
	remove_inspector_menu_entry();
	if (commands != nullptr) {
		commands->teardown();
		memdelete(commands);
		commands = nullptr;
	}
	if (setup_prompt != nullptr) {
		remove_child(setup_prompt);
		memdelete(setup_prompt);
		setup_prompt = nullptr;
	}
	if (downloader != nullptr) {
		remove_child(downloader);
		memdelete(downloader);
		downloader = nullptr;
	}

	if (report_dock != nullptr) {
		plugin->remove_dock(report_dock);
		// Frees the report panel with it.
		memdelete(report_dock);
		report_dock = nullptr;
		report_panel = nullptr;
	}

	if (gdunit_signals_connected) {
		godot::Object *signals = GdUnit4Reflection::gdunit_signals();
		if (signals != nullptr && signals->is_connected("gdunit_event", godot::Callable(this, "_on_gdunit_event"))) {
			signals->disconnect("gdunit_event", godot::Callable(this, "_on_gdunit_event"));
		}
		if (signals != nullptr && signals->is_connected("gdunit_client_disconnected", godot::Callable(this, "_on_gdunit_client_disconnected"))) {
			signals->disconnect("gdunit_client_disconnected", godot::Callable(this, "_on_gdunit_client_disconnected"));
		}
	}
	gdunit_signals_connected = false;

	if (decorator != nullptr) {
		decorator->detach();
		memdelete(decorator);
		decorator = nullptr;
	}
}

void GdUnit4CoverageEditorIntegration::_process(double p_delta) {
	if (!active) {
		return;
	}
	if (!commands_setup_attempted) {
		commands_setup_attempted = true;
		setup_commands();
	}
	if (!gdunit_signals_connected) {
		connect_gdunit_signals();
	}
	watch_time_sec += p_delta;
	if (watch_time_sec < WATCH_INTERVAL_SEC) {
		return;
	}
	watch_time_sec = 0.0;

	// The inspector popup is vendored gdUnit4 UI without a registration API -
	// keep trying until it exists, then degrade to a warning (tool menu and
	// Command Palette remain as fallbacks).
	bool inspector_menu_pending = false;
	if (commands != nullptr && commands->is_ready() && !inspector_menu_injected) {
		inspector_menu_pending = !try_inject_inspector_menu_entry() && ++inspector_menu_attempts < MAX_INSPECTOR_MENU_ATTEMPTS;
		if (!inspector_menu_injected && !inspector_menu_pending) {
			godot::UtilityFunctions::push_warning("gdUnit4 Coverage: gdUnit4 inspector context menu not found, coverage entry not added.");
		}
	}

	// Once connected to gdUnit4's signals, the SESSION_CLOSE event drives the
	// gutter display, so we no longer need per-frame processing.
	if (gdunit_signals_connected && !inspector_menu_pending) {
		set_process(false);
	}
}

void GdUnit4CoverageEditorIntegration::setup_commands() {
	if (commands == nullptr || !commands->setup()) {
		return;
	}
	godot::EditorPlugin *plugin = host();
	plugin->add_tool_menu_item(MENU_RUN_COVERAGE, godot::Callable(this, "run_tests_with_coverage"));
	plugin->add_tool_menu_item(MENU_STOP_RUN, godot::Callable(this, "stop_coverage_run"));
	plugin->add_tool_menu_item(MENU_SETUP_RUNNER, godot::Callable(this, "setup_coverage_runner"));
	commands->connect("coverage_run_started", godot::Callable(this, "_on_coverage_run_started"));
	commands->connect("coverage_run_stopped", godot::Callable(this, "_on_coverage_run_stopped"));
	report_panel->connect("stop_requested", godot::Callable(this, "stop_coverage_run"));
	script_editor_menu.instantiate();
	script_editor_menu->set_commands(commands);
	script_editor_code_menu.instantiate();
	script_editor_code_menu->set_commands(commands);
	filesystem_menu.instantiate();
	filesystem_menu->set_commands(commands);
	plugin->add_context_menu_plugin(godot::EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, script_editor_menu);
	plugin->add_context_menu_plugin(godot::EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR_CODE, script_editor_code_menu);
	plugin->add_context_menu_plugin(godot::EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, filesystem_menu);
	entry_points_registered = true;
}

bool GdUnit4CoverageEditorIntegration::try_inject_inspector_menu_entry() {
	godot::Node *inspector = godot::Object::cast_to<godot::Node>(GdUnit4Reflection::inspector());
	if (inspector == nullptr) {
		return false;
	}
	godot::PopupMenu *menu = godot::Object::cast_to<godot::PopupMenu>(inspector->find_child(gdunit4::INSPECTOR_CONTEXT_MENU_NODE, true, false));
	if (menu == nullptr) {
		return false;
	}
	menu->add_separator("", CONTEXT_MENU_SEPARATOR_ID);
	menu->add_item("Run Tests with Coverage", CONTEXT_MENU_COVERAGE_ID);
	menu->set_item_icon(menu->get_item_index(CONTEXT_MENU_COVERAGE_ID), commands->command_icon());
	menu->connect("index_pressed", godot::Callable(this, "_on_coverage_menu_index_pressed"));
	menu->connect("about_to_popup", godot::Callable(this, "_on_coverage_menu_about_to_popup"));
	inspector_context_menu = menu;
	inspector_context_menu_id = godot::ObjectID(menu->get_instance_id());
	inspector_menu_injected = true;
	return true;
}

void GdUnit4CoverageEditorIntegration::remove_inspector_menu_entry() {
	if (inspector_context_menu == nullptr || godot::ObjectDB::get_instance(inspector_context_menu_id) == nullptr) {
		inspector_context_menu = nullptr;
		return;
	}
	if (inspector_context_menu->is_connected("index_pressed", godot::Callable(this, "_on_coverage_menu_index_pressed"))) {
		inspector_context_menu->disconnect("index_pressed", godot::Callable(this, "_on_coverage_menu_index_pressed"));
	}
	if (inspector_context_menu->is_connected("about_to_popup", godot::Callable(this, "_on_coverage_menu_about_to_popup"))) {
		inspector_context_menu->disconnect("about_to_popup", godot::Callable(this, "_on_coverage_menu_about_to_popup"));
	}
	for (const int32_t item_id : { CONTEXT_MENU_COVERAGE_ID, CONTEXT_MENU_SEPARATOR_ID }) {
		const int32_t index = inspector_context_menu->get_item_index(item_id);
		if (index >= 0) {
			inspector_context_menu->remove_item(index);
		}
	}
	inspector_context_menu = nullptr;
}

void GdUnit4CoverageEditorIntegration::run_tests_with_coverage() {
	if (commands != nullptr) {
		commands->run_tests_with_coverage();
	}
}

void GdUnit4CoverageEditorIntegration::run_inspector_tests_with_coverage() {
	if (commands != nullptr) {
		commands->run_inspector_tests_with_coverage();
	}
}

void GdUnit4CoverageEditorIntegration::run_script_editor_tests_with_coverage() {
	if (commands != nullptr) {
		commands->run_script_editor_tests_with_coverage();
	}
}

void GdUnit4CoverageEditorIntegration::run_filesystem_tests_with_coverage(const godot::PackedStringArray &p_paths) {
	if (commands != nullptr) {
		commands->run_filesystem_tests_with_coverage(p_paths);
	}
}

void GdUnit4CoverageEditorIntegration::setup_coverage_runner() {
	if (commands != nullptr) {
		commands->setup_coverage_runner();
	}
}

void GdUnit4CoverageEditorIntegration::maybe_prompt_runner_setup() {
	// Nobody can answer the prompt in a headless editor (e.g. --import), and
	// the editor E2E test provides its own gdcov - it sets the runner path
	// only after this check runs, so the prompt would always pop up there.
	if (godot::DisplayServer::get_singleton()->get_name() == "headless" ||
			e2e::is_e2e_run()) {
		return;
	}
	// A runner for another Godot minor (left over from an editor update) is
	// as unusable as none.
	const godot::String gdcov_path = GdcovRunnerSetting::get_path();
	if (!gdcov_path.is_empty() && godot::FileAccess::file_exists(gdcov_path) &&
			GdUnit4CoverageRunner::parse_gdcov_filename_version(gdcov_path.get_file()) == godot_minor_version()) {
		return;
	}
	const godot::String platform_arch = GdUnit4CoverageRunnerDownloader::platform_arch_key();
	if (platform_arch.is_empty()) {
		// No automatic download for this platform - the manual "Setup
		// Coverage Runner" command already explains this when used.
		return;
	}
	setup_prompt->prompt_for_download(downloader, GdUnit4CoverageRunnerDownloader::godot_version_key(), platform_arch);
}

bool GdUnit4CoverageEditorIntegration::is_coverage_running() const {
	return commands != nullptr && commands->is_running();
}

void GdUnit4CoverageEditorIntegration::terminate_coverage_run() {
	if (commands != nullptr) {
		commands->stop();
	}
}

void GdUnit4CoverageEditorIntegration::stop_coverage_run() {
	if (commands != nullptr) {
		commands->stop_coverage_run();
	}
}

bool GdUnit4CoverageEditorIntegration::are_commands_registered() const {
	return commands != nullptr && commands->is_ready();
}

void GdUnit4CoverageEditorIntegration::_on_coverage_menu_index_pressed(int64_t p_index) {
	if (inspector_context_menu != nullptr && inspector_context_menu->get_item_id(static_cast<int32_t>(p_index)) == CONTEXT_MENU_COVERAGE_ID) {
		run_inspector_tests_with_coverage();
	}
}

// gdUnit4's disable_items()/enable_items() only touch the menu's own fixed
// ids - keep the coverage entry's disabled state in sync ourselves. The
// command itself also guards is_running(), this is visual consistency only.
void GdUnit4CoverageEditorIntegration::_on_coverage_menu_about_to_popup() {
	if (inspector_context_menu != nullptr) {
		inspector_context_menu->set_item_disabled(
				inspector_context_menu->get_item_index(CONTEXT_MENU_COVERAGE_ID), is_coverage_running());
	}
}

void GdUnit4CoverageEditorIntegration::_on_gdunit_client_disconnected(int64_t /*p_client_id*/) {
	if (commands != nullptr) {
		commands->set_session_active(false);
	}
}

void GdUnit4CoverageEditorIntegration::show_last_report() {
	display_report(true);
}

void GdUnit4CoverageEditorIntegration::clear_display() {
	if (decorator != nullptr) {
		decorator->clear();
	}
}

void GdUnit4CoverageEditorIntegration::_on_gdunit_event(const godot::Variant &p_event) {
	godot::Object *event = p_event;
	if (event == nullptr) {
		return;
	}
	const int64_t type = event->call("type");
	// Session tracking for the command layer's is_running() guard - any
	// session counts (normal gdUnit4 runs and spawned coverage runs alike).
	if (commands != nullptr && (type == event_type_session_start || type == event_type_session_close)) {
		commands->set_session_active(type == event_type_session_start);
	}
	if (type == event_type_testcase_after) {
		if (report_panel != nullptr) {
			report_panel->advance_run();
		}
	} else if (type == event_type_session_start) {
		export_stamp_at_session_start = read_export_stamp();
	} else if (type == event_type_session_close) {
		const bool own_session = commands != nullptr && commands->is_runner_active();
		display_after_session = bool(godot::ProjectSettings::get_singleton()->get_setting(settings::SHOW_COVERAGE_GUTTER, true));
		if (!display_after_session && !own_session) {
			return;
		}
		// The runner process exports the report around the streamed
		// SESSION_CLOSE - the file may not be rewritten yet when this
		// handler runs. An editor-spawned session is detected via the still
		// running gdcov process (deterministic - the stamp check fails when
		// slow editor frames batch a fast session's START and CLOSE events
		// into one frame and the snapshot is already post-export); foreign
		// sessions fall back to the export stamp.
		report_poll_attempts = REPORT_POLL_ATTEMPTS;
		own_session_pending = own_session;
		_poll_session_report();
	}
}

void GdUnit4CoverageEditorIntegration::_poll_session_report() {
	if (!active) {
		return;
	}
	bool refresh = false;
	if (own_session_pending) {
		// Our own coverage session: the export is final once the spawned
		// runner exited (it is terminated 0.5 s after SESSION_CLOSE).
		refresh = commands == nullptr || !commands->is_runner_active();
	} else {
		// Foreign session: the export stamp changes with every export, also
		// for byte-identical reports and exports within the same second.
		const godot::String stamp = read_export_stamp();
		refresh = !stamp.is_empty() && stamp != export_stamp_at_session_start;
	}
	if (refresh) {
		const bool own_session = own_session_pending;
		own_session_pending = false;
		godot::UtilityFunctions::print("gdUnit4 Coverage: refreshing the coverage display after the test session.");
		if (display_after_session) {
			display_report(false);
		}
		if (report_panel != nullptr) {
			report_panel->reload_after_session();
			if (own_session) {
				const godot::String stamp = read_export_stamp();
				report_panel->finish_run(!stamp.is_empty() && stamp != export_stamp_at_run_start);
			}
			// E2E screenshot support: bring the panel to front so the driver
			// can capture it (env-gated, inert in normal sessions).
			if (e2e::is_screenshot_run() && report_dock != nullptr) {
				report_dock->make_visible();
			}
		}
		return;
	}
	if (--report_poll_attempts <= 0) {
		if (own_session_pending && report_panel != nullptr) {
			report_panel->finish_run(false);
		}
		own_session_pending = false;
		godot::UtilityFunctions::print("gdUnit4 Coverage: session produced no report change, refresh skipped.");
		return;
	}
	godot::SceneTree *tree = godot::Object::cast_to<godot::SceneTree>(godot::Engine::get_singleton()->get_main_loop());
	if (tree == nullptr) {
		return;
	}
	godot::Ref<godot::SceneTreeTimer> timer = tree->create_timer(REPORT_POLL_INTERVAL_SEC);
	timer->connect("timeout", godot::Callable(this, "_poll_session_report"), godot::Object::CONNECT_ONE_SHOT);
}

void GdUnit4CoverageEditorIntegration::_on_coverage_run_started(int64_t p_test_count, bool p_partial) {
	if (report_panel == nullptr) {
		return;
	}
	export_stamp_at_run_start = read_export_stamp();
	report_panel->begin_run(p_test_count, p_partial);
	if (!run_watch_pending) {
		run_watch_pending = true;
		_watch_coverage_run();
	}
}

void GdUnit4CoverageEditorIntegration::_on_coverage_run_stopped() {
	if (report_panel != nullptr) {
		report_panel->cancel_run();
	}
}

void GdUnit4CoverageEditorIntegration::_watch_coverage_run() {
	if (!active || report_panel == nullptr || !report_panel->is_run_in_progress()) {
		run_watch_pending = false;
		return;
	}
	// A runner that exited (crashed) without closing its session: the
	// close-poll never runs, end the panel's run state here.
	if (commands != nullptr && !commands->is_runner_active() && !own_session_pending) {
		run_watch_pending = false;
		report_panel->finish_run(false);
		return;
	}
	godot::SceneTree *tree = godot::Object::cast_to<godot::SceneTree>(godot::Engine::get_singleton()->get_main_loop());
	if (tree == nullptr) {
		run_watch_pending = false;
		return;
	}
	godot::Ref<godot::SceneTreeTimer> timer = tree->create_timer(RUN_WATCH_INTERVAL_SEC);
	timer->connect("timeout", godot::Callable(this, "_watch_coverage_run"), godot::Object::CONNECT_ONE_SHOT);
}

void GdUnit4CoverageEditorIntegration::register_project_settings() const {
	register_setting(settings::LCOV_PATH, settings::DEFAULT_LCOV_PATH);
	register_setting(settings::SHOW_COVERAGE_GUTTER, true);
	GdcovRunnerSetting::register_settings();
	GdcovRunnerSetting::migrate_project_settings();
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	if (project_settings->has_setting(settings::LEGACY_COUNT_HITS)) {
		project_settings->clear(settings::LEGACY_COUNT_HITS);
		project_settings->save();
	}
	register_setting(settings::INCLUDE_PATHS, godot::PackedStringArray());
	register_setting(settings::EXCLUDE_PATHS, settings::default_exclude_paths());
	register_setting(settings::VIEW_MODE, settings::VIEW_MODE_GUTTER_ONLY, godot::PROPERTY_HINT_ENUM, settings::VIEW_MODE_HINT);
	register_setting(settings::COLOR_COVERED, settings::DEFAULT_COLOR_COVERED);
	register_setting(settings::COLOR_UNCOVERED, settings::DEFAULT_COLOR_UNCOVERED);
	register_setting(settings::COLOR_PARTIAL, settings::DEFAULT_COLOR_PARTIAL);
	register_setting(settings::SHOW_HIT_COUNTS, false);
	// Report panel percentage thresholds (>= good green, >= warn amber).
	register_setting(settings::REPORT_THRESHOLD_GOOD, settings::DEFAULT_REPORT_THRESHOLD_GOOD, godot::PROPERTY_HINT_RANGE, "0,100,1");
	register_setting(settings::REPORT_THRESHOLD_WARN, settings::DEFAULT_REPORT_THRESHOLD_WARN, godot::PROPERTY_HINT_RANGE, "0,100,1");
}

void GdUnit4CoverageEditorIntegration::register_setting(const godot::String &p_name, const godot::Variant &p_default_value,
		godot::PropertyHint p_hint, const godot::String &p_hint_string) {
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	if (!project_settings->has_setting(p_name)) {
		project_settings->set_setting(p_name, p_default_value);
	}
	project_settings->set_initial_value(p_name, p_default_value);
	godot::Dictionary info;
	info["name"] = p_name;
	info["type"] = p_default_value.get_type();
	info["hint"] = p_hint;
	info["hint_string"] = p_hint_string;
	project_settings->add_property_info(info);
}

void GdUnit4CoverageEditorIntegration::load_gdunit_event_types() {
	event_type_session_start = gdunit4::load_event_type("SESSION_START", gdunit4::DEFAULT_EVENT_SESSION_START);
	event_type_session_close = gdunit4::load_event_type("SESSION_CLOSE", gdunit4::DEFAULT_EVENT_SESSION_CLOSE);
	event_type_testcase_after = gdunit4::load_event_type("TESTCASE_AFTER", gdunit4::DEFAULT_EVENT_TESTCASE_AFTER);
}

void GdUnit4CoverageEditorIntegration::connect_gdunit_signals() {
	godot::Object *signals = GdUnit4Reflection::gdunit_signals();
	if (signals == nullptr) {
		return;
	}
	load_gdunit_event_types();
	signals->connect("gdunit_event", godot::Callable(this, "_on_gdunit_event"));
	signals->connect("gdunit_client_disconnected", godot::Callable(this, "_on_gdunit_client_disconnected"));
	gdunit_signals_connected = true;
}

void GdUnit4CoverageEditorIntegration::display_report(bool p_notify_missing) {
	const godot::String report_path = lcov_path();
	if (!godot::FileAccess::file_exists(report_path)) {
		if (p_notify_missing) {
			godot::UtilityFunctions::push_warning(godot::vformat("gdUnit4 Coverage: no coverage report found at '%s', run the tests first.", report_path));
		}
		return;
	}
	const godot::Dictionary report = LcovParser::parse_file(report_path);
	decorator->show_report(report);
	godot::UtilityFunctions::print(godot::vformat("gdUnit4 Coverage: coverage gutter loaded from '%s' (%d scripts).", report_path, report.size()));
}

godot::String GdUnit4CoverageEditorIntegration::read_export_stamp() {
	if (!godot::FileAccess::file_exists(settings::EXPORT_STAMP_FILE)) {
		return godot::String();
	}
	return godot::FileAccess::get_file_as_string(settings::EXPORT_STAMP_FILE).strip_edges();
}

godot::String GdUnit4CoverageEditorIntegration::lcov_path() {
	return godot::ProjectSettings::get_singleton()->get_setting(settings::LCOV_PATH, settings::DEFAULT_LCOV_PATH);
}

void GdUnit4CoverageEditorIntegration::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("show_last_report"), &GdUnit4CoverageEditorIntegration::show_last_report);
	godot::ClassDB::bind_method(godot::D_METHOD("clear_display"), &GdUnit4CoverageEditorIntegration::clear_display);
	godot::ClassDB::bind_method(godot::D_METHOD("run_tests_with_coverage"), &GdUnit4CoverageEditorIntegration::run_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_inspector_tests_with_coverage"), &GdUnit4CoverageEditorIntegration::run_inspector_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_script_editor_tests_with_coverage"), &GdUnit4CoverageEditorIntegration::run_script_editor_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_filesystem_tests_with_coverage", "paths"), &GdUnit4CoverageEditorIntegration::run_filesystem_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("setup_coverage_runner"), &GdUnit4CoverageEditorIntegration::setup_coverage_runner);
	godot::ClassDB::bind_method(godot::D_METHOD("is_coverage_running"), &GdUnit4CoverageEditorIntegration::is_coverage_running);
	godot::ClassDB::bind_method(godot::D_METHOD("terminate_coverage_run"), &GdUnit4CoverageEditorIntegration::terminate_coverage_run);
	godot::ClassDB::bind_method(godot::D_METHOD("stop_coverage_run"), &GdUnit4CoverageEditorIntegration::stop_coverage_run);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_coverage_run_started", "test_count", "partial"), &GdUnit4CoverageEditorIntegration::_on_coverage_run_started);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_coverage_run_stopped"), &GdUnit4CoverageEditorIntegration::_on_coverage_run_stopped);
	godot::ClassDB::bind_method(godot::D_METHOD("_watch_coverage_run"), &GdUnit4CoverageEditorIntegration::_watch_coverage_run);
	godot::ClassDB::bind_method(godot::D_METHOD("are_commands_registered"), &GdUnit4CoverageEditorIntegration::are_commands_registered);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_gdunit_client_disconnected", "client_id"), &GdUnit4CoverageEditorIntegration::_on_gdunit_client_disconnected);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_coverage_menu_index_pressed", "index"), &GdUnit4CoverageEditorIntegration::_on_coverage_menu_index_pressed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_coverage_menu_about_to_popup"), &GdUnit4CoverageEditorIntegration::_on_coverage_menu_about_to_popup);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_gdunit_event", "event"), &GdUnit4CoverageEditorIntegration::_on_gdunit_event);
	godot::ClassDB::bind_method(godot::D_METHOD("_poll_session_report"), &GdUnit4CoverageEditorIntegration::_poll_session_report);
}

} // namespace gdunit4_coverage
