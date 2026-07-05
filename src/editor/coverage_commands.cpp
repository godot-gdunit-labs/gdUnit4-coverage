// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_commands.h"

#include "coverage_runner_setup_prompt.h"
#include "gdcov_runner_setting.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/editor_command_palette.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_toaster.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/script_editor.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

namespace {

constexpr const char *CONTEXT_MENU_ENTRY = "Run Tests with Coverage";
// GdUnitUiTools.get_icon("Play", Color.SEA_GREEN) equivalent.
const godot::Color ICON_TINT(0.180392f, 0.545098f, 0.341176f); // SEA_GREEN
constexpr float ICON_TINT_WEIGHT = 0.9f;

godot::String palette_key(const char *p_id) {
	return godot::String("GdUnit4/") + p_id;
}

} // namespace

bool GdUnit4CoverageCommands::setup() {
	if (ready) {
		return true;
	}
	if (!reflection.load()) {
		return false;
	}
	coverage_runner.instantiate();
	// Runner problem reports surface as editor toasts instead of log errors.
	coverage_runner->connect("runner_message", godot::Callable(this, "_on_runner_message"));
	coverage_runner->connect("run_started", godot::Callable(this, "_on_runner_started"));

	// Same entries the GdUnitCommandHandler registration produced before -
	// the overall (tool menu) run keeps its menu-only entry point.
	godot::EditorCommandPalette *palette = godot::EditorInterface::get_singleton()->get_command_palette();
	palette->add_command(COMMAND_INSPECTOR, palette_key(COMMAND_INSPECTOR),
			godot::Callable(this, "run_inspector_tests_with_coverage"));
	palette->add_command(COMMAND_SCRIPT_EDITOR, palette_key(COMMAND_SCRIPT_EDITOR),
			godot::Callable(this, "run_script_editor_tests_with_coverage"));
	palette->add_command(COMMAND_FILESYSTEM, palette_key(COMMAND_FILESYSTEM),
			godot::Callable(this, "run_selected_filesystem_tests_with_coverage"));
	palette->add_command(COMMAND_STOP_RUN, palette_key(COMMAND_STOP_RUN),
			godot::Callable(this, "stop_coverage_run"));
	palette->add_command(COMMAND_SETUP_RUNNER, palette_key(COMMAND_SETUP_RUNNER),
			godot::Callable(this, "setup_coverage_runner"));

	ready = true;
	return true;
}

void GdUnit4CoverageCommands::teardown() {
	if (!ready) {
		return;
	}
	ready = false;
	godot::EditorCommandPalette *palette = godot::EditorInterface::get_singleton()->get_command_palette();
	palette->remove_command(palette_key(COMMAND_INSPECTOR));
	palette->remove_command(palette_key(COMMAND_SCRIPT_EDITOR));
	palette->remove_command(palette_key(COMMAND_FILESYSTEM));
	palette->remove_command(palette_key(COMMAND_STOP_RUN));
	palette->remove_command(palette_key(COMMAND_SETUP_RUNNER));
	disconnect_inspector_stop_button();
	stop();
	coverage_runner.unref();
}

void GdUnit4CoverageCommands::run_tests_with_coverage() {
	if (!can_start_run()) {
		return;
	}
	// Full discovery, exactly like gdUnit4's "Run Tests Overall" (populates
	// the inspector tree via the discovery events). run() is a coroutine -
	// the returned function state resumes on its own, the "completed"
	// signal delivers the discovered tests.
	const godot::Variant result = reflection.discover_all_tests();
	if (result.get_type() == godot::Variant::ARRAY) {
		_on_overall_tests_discovered(result);
		return;
	}
	godot::Object *state = result;
	if (state == nullptr || !state->has_signal("completed")) {
		godot::UtilityFunctions::push_error("gdUnit4 Coverage: unexpected result from the gdUnit4 test discovery, coverage run aborted.");
		return;
	}
	pending_discovery_state = result;
	state->connect("completed", godot::Callable(this, "_on_overall_tests_discovered"), godot::Object::CONNECT_ONE_SHOT);
}

void GdUnit4CoverageCommands::_on_overall_tests_discovered(const godot::Variant &p_result) {
	pending_discovery_state = godot::Variant();
	// Only an overall run (full discovery) may replace the running total.
	execute_runner(p_result, false);
}

void GdUnit4CoverageCommands::run_inspector_tests_with_coverage() {
	if (!can_start_run()) {
		return;
	}
	bool has_selection = false;
	const godot::Array tests = reflection.collect_inspector_selection(has_selection);
	if (!has_selection) {
		show_toast(MESSAGE_WARNING, "gdUnit4 Coverage: no tests selected in the gdUnit4 inspector.");
		return;
	}
	// A selection run is always partial - even selecting the tree root: only
	// an overall run (tool menu, full discovery) may replace the running total.
	execute_runner(tests, true);
}

void GdUnit4CoverageCommands::run_script_editor_tests_with_coverage() {
	if (!can_start_run()) {
		return;
	}
	godot::ScriptEditor *script_editor = godot::EditorInterface::get_singleton()->get_script_editor();
	const godot::Ref<godot::Script> current_script = script_editor != nullptr ? script_editor->get_current_script() : godot::Ref<godot::Script>();
	if (current_script.is_null()) {
		show_toast(MESSAGE_WARNING, "gdUnit4 Coverage: no script is open in the script editor.");
		return;
	}
	godot::Array suite_scripts;
	suite_scripts.push_back(current_script);
	execute_runner(discover_suite_tests(suite_scripts), true);
}

void GdUnit4CoverageCommands::run_filesystem_tests_with_coverage(const godot::PackedStringArray &p_paths) {
	if (!can_start_run()) {
		return;
	}
	execute_runner(discover_suite_tests(reflection.scan_test_suites(p_paths)), true);
}

void GdUnit4CoverageCommands::run_selected_filesystem_tests_with_coverage() {
	const godot::PackedStringArray paths = godot::EditorInterface::get_singleton()->get_selected_paths();
	if (paths.is_empty()) {
		show_toast(MESSAGE_WARNING, "gdUnit4 Coverage: nothing is selected in the FileSystem dock.");
		return;
	}
	run_filesystem_tests_with_coverage(paths);
}

void GdUnit4CoverageCommands::stop_coverage_run() {
	if (!is_runner_active()) {
		show_toast(MESSAGE_INFO, "gdUnit4 Coverage: no coverage run is in progress.");
		return;
	}
	terminate_run();
	show_toast(MESSAGE_INFO, "gdUnit4 Coverage: the coverage run was stopped.");
}

void GdUnit4CoverageCommands::_on_inspector_stop_pressed() {
	if (is_runner_active()) {
		stop_coverage_run();
	}
}

void GdUnit4CoverageCommands::_on_runner_started(int64_t p_test_count, bool p_partial) {
	emit_signal("coverage_run_started", p_test_count, p_partial);
}

void GdUnit4CoverageCommands::terminate_run() {
	stop();
	// A runner killed before its session hook started leaves the mode behind.
	coverage_runner->remove_session_mode();
	// A runner killed before SESSION_CLOSE never ends the session it started.
	session_active = false;
	reflection.emit_session_close();
	emit_signal("coverage_run_stopped");
}

void GdUnit4CoverageCommands::connect_inspector_stop_button() {
	const godot::Callable on_pressed(this, "_on_inspector_stop_pressed");
	godot::Object *button = godot::ObjectDB::get_instance(inspector_stop_button);
	if (button == nullptr) {
		button = GdUnit4Reflection::inspector_stop_button();
	}
	if (button == nullptr) {
		return;
	}
	inspector_stop_button = godot::ObjectID(button->get_instance_id());
	if (!button->is_connected("pressed", on_pressed)) {
		button->connect("pressed", on_pressed);
	}
}

void GdUnit4CoverageCommands::disconnect_inspector_stop_button() {
	const godot::Callable on_pressed(this, "_on_inspector_stop_pressed");
	godot::Object *button = godot::ObjectDB::get_instance(inspector_stop_button);
	if (button != nullptr && button->is_connected("pressed", on_pressed)) {
		button->disconnect("pressed", on_pressed);
	}
	inspector_stop_button = godot::ObjectID();
}

void GdUnit4CoverageCommands::set_downloader(GdUnit4CoverageRunnerDownloader *p_downloader) {
	downloader = p_downloader;
	if (downloader != nullptr) {
		downloader->connect("setup_message", godot::Callable(this, "_on_setup_message"));
	}
}

void GdUnit4CoverageCommands::set_setup_prompt(GdUnit4CoverageRunnerSetupPrompt *p_setup_prompt) {
	setup_prompt = p_setup_prompt;
}

void GdUnit4CoverageCommands::setup_coverage_runner() {
	if (downloader == nullptr || setup_prompt == nullptr) {
		show_toast(MESSAGE_ERROR, "gdUnit4 Coverage: the runner downloader is not available.");
		return;
	}
	if (downloader->is_busy()) {
		show_toast(MESSAGE_WARNING, "gdUnit4 Coverage: a runner download is already in progress.");
		return;
	}
	const godot::String platform_arch = GdUnit4CoverageRunnerDownloader::platform_arch_key();
	if (platform_arch.is_empty()) {
		// No automatic download for this platform - downloader->start() reports
		// the clear "no automatic download" error itself.
		downloader->start();
		return;
	}
	setup_prompt->prompt_for_download(downloader, GdUnit4CoverageRunnerDownloader::godot_version_key(), platform_arch);
}

void GdUnit4CoverageCommands::_on_setup_message(int64_t p_severity, const godot::String &p_message) {
	show_toast(p_severity, p_message);
}

godot::Array GdUnit4CoverageCommands::discover_suite_tests(const godot::Array &p_suite_scripts) {
	// Mirrors GdUnitCommandScriptEditor._collect_tests: synchronous
	// per-script discovery framed by the discover events so the inspector
	// tree picks the tests up.
	reflection.emit_discover_start();
	pending_tests = reflection.new_test_case_array();
	for (int64_t i = 0; i < p_suite_scripts.size(); i++) {
		reflection.discover_tests(p_suite_scripts[i], godot::Callable(this, "_on_test_discovered"));
	}
	reflection.emit_discover_end();
	reflection.console_log_discover_results(pending_tests);
	const godot::Array tests = pending_tests;
	pending_tests = godot::Array();
	return tests;
}

void GdUnit4CoverageCommands::_on_test_discovered(const godot::Variant &p_test_case) {
	pending_tests.push_back(p_test_case);
	reflection.sink_discover(p_test_case);
}

void GdUnit4CoverageCommands::_context_menu_run_script_editor(const godot::Variant & /*p_selected*/) {
	run_script_editor_tests_with_coverage();
}

void GdUnit4CoverageCommands::_context_menu_run_filesystem(const godot::Variant &p_selected) {
	// The engine passes the selected FileSystem dock paths; non-suite files
	// in a mixed selection are filtered out by scan_test_suites.
	run_filesystem_tests_with_coverage(p_selected);
}

bool GdUnit4CoverageCommands::is_running() const {
	if (session_active) {
		return true;
	}
	return is_runner_active();
}

bool GdUnit4CoverageCommands::is_runner_active() const {
	return coverage_runner.is_valid() && coverage_runner->is_running();
}

void GdUnit4CoverageCommands::stop() {
	if (coverage_runner.is_valid()) {
		coverage_runner->stop();
	}
}

bool GdUnit4CoverageCommands::can_start_run() {
	if (!ready) {
		godot::UtilityFunctions::push_warning("gdUnit4 Coverage: coverage commands are not available.");
		return false;
	}
	if (is_running()) {
		show_toast(MESSAGE_WARNING, "gdUnit4 Coverage: a test session is already running.");
		return false;
	}
	coverage_runner->set_gdcov_path(GdcovRunnerSetting::get_path());
	// Fail fast (with the runner's reported error) before any discovery work.
	return !coverage_runner->resolve_gdcov_runner().is_empty();
}

void GdUnit4CoverageCommands::_on_runner_message(int64_t p_severity, const godot::String &p_message) {
	show_toast(p_severity, p_message);
}

void GdUnit4CoverageCommands::show_toast(int64_t p_severity, const godot::String &p_message) {
	// A plain Output line keeps the message readable later; push_error would
	// add an error log entry and a second toast.
	godot::UtilityFunctions::print(p_message);
	godot::EditorToaster *toaster = godot::EditorInterface::get_singleton()->get_editor_toaster();
	if (toaster != nullptr) {
		toaster->push_toast(p_message, static_cast<godot::EditorToaster::Severity>(p_severity));
	}
}

void GdUnit4CoverageCommands::execute_runner(const godot::Array &p_tests, bool p_partial) {
	if (coverage_runner.is_valid()) {
		connect_inspector_stop_button();
		coverage_runner->execute(p_tests, p_partial);
	}
}

godot::Ref<godot::Texture2D> GdUnit4CoverageCommands::command_icon() {
	if (icon.is_valid()) {
		return icon;
	}
	godot::Control *base_control = godot::EditorInterface::get_singleton()->get_base_control();
	const godot::Ref<godot::Texture2D> play_icon = base_control->get_theme_icon("Play", "EditorIcons");
	if (play_icon.is_null()) {
		return icon;
	}
	// GdUnitUiTools._modulate_texture: lerp every visible pixel toward the
	// tint color.
	godot::Ref<godot::Image> image = play_icon->get_image();
	if (image.is_null()) {
		icon = play_icon;
		return icon;
	}
	image = image->duplicate();
	if (image->is_compressed()) {
		image->decompress();
	}
	image->convert(godot::Image::FORMAT_RGBA8);
	for (int32_t y = 0; y < image->get_height(); y++) {
		for (int32_t x = 0; x < image->get_width(); x++) {
			const godot::Color pixel = image->get_pixel(x, y);
			if (pixel.a > 0.0f) {
				image->set_pixel(x, y, pixel.lerp(ICON_TINT, ICON_TINT_WEIGHT));
			}
		}
	}
	icon = godot::ImageTexture::create_from_image(image);
	return icon;
}

void GdUnit4CoverageCommands::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("run_tests_with_coverage"), &GdUnit4CoverageCommands::run_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_inspector_tests_with_coverage"), &GdUnit4CoverageCommands::run_inspector_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_script_editor_tests_with_coverage"), &GdUnit4CoverageCommands::run_script_editor_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_filesystem_tests_with_coverage", "paths"), &GdUnit4CoverageCommands::run_filesystem_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("run_selected_filesystem_tests_with_coverage"), &GdUnit4CoverageCommands::run_selected_filesystem_tests_with_coverage);
	godot::ClassDB::bind_method(godot::D_METHOD("stop_coverage_run"), &GdUnit4CoverageCommands::stop_coverage_run);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_inspector_stop_pressed"), &GdUnit4CoverageCommands::_on_inspector_stop_pressed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_runner_started", "test_count", "partial"), &GdUnit4CoverageCommands::_on_runner_started);
	godot::ClassDB::bind_method(godot::D_METHOD("setup_coverage_runner"), &GdUnit4CoverageCommands::setup_coverage_runner);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_setup_message", "severity", "message"), &GdUnit4CoverageCommands::_on_setup_message);
	godot::ClassDB::bind_method(godot::D_METHOD("is_running"), &GdUnit4CoverageCommands::is_running);
	godot::ClassDB::bind_method(godot::D_METHOD("stop"), &GdUnit4CoverageCommands::stop);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_runner_message", "severity", "message"), &GdUnit4CoverageCommands::_on_runner_message);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_test_discovered", "test_case"), &GdUnit4CoverageCommands::_on_test_discovered);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_overall_tests_discovered", "result"), &GdUnit4CoverageCommands::_on_overall_tests_discovered);
	godot::ClassDB::bind_method(godot::D_METHOD("_context_menu_run_script_editor", "selected"), &GdUnit4CoverageCommands::_context_menu_run_script_editor);
	godot::ClassDB::bind_method(godot::D_METHOD("_context_menu_run_filesystem", "selected"), &GdUnit4CoverageCommands::_context_menu_run_filesystem);
	// A coverage run started, and a coverage run was stopped by the user.
	ADD_SIGNAL(godot::MethodInfo("coverage_run_started",
			godot::PropertyInfo(godot::Variant::INT, "test_count"),
			godot::PropertyInfo(godot::Variant::BOOL, "partial")));
	ADD_SIGNAL(godot::MethodInfo("coverage_run_stopped"));
}

void GdUnit4CoverageScriptEditorContextMenu::_popup_menu(const godot::PackedStringArray & /*p_paths*/) {
	if (commands == nullptr || !commands->is_ready()) {
		return;
	}
	godot::ScriptEditor *script_editor = godot::EditorInterface::get_singleton()->get_script_editor();
	const godot::Ref<godot::Script> current_script = script_editor != nullptr ? script_editor->get_current_script() : godot::Ref<godot::Script>();
	if (current_script.is_null() || !commands->api().is_test_suite(current_script)) {
		return;
	}
	add_context_menu_item(CONTEXT_MENU_ENTRY,
			godot::Callable(commands, "_context_menu_run_script_editor"), commands->command_icon());
}

void GdUnit4CoverageFileSystemContextMenu::_popup_menu(const godot::PackedStringArray &p_paths) {
	if (commands == nullptr || !commands->is_ready()) {
		return;
	}
	// Mirrors gdUnit4's GdUnitEditorFileSystemContextMenuHandler path filter.
	bool any_valid = false;
	for (int64_t i = 0; i < p_paths.size(); i++) {
		if (commands->api().is_directory_or_test_suite(p_paths[i])) {
			any_valid = true;
			break;
		}
	}
	if (!any_valid) {
		return;
	}
	add_context_menu_item(CONTEXT_MENU_ENTRY,
			godot::Callable(commands, "_context_menu_run_filesystem"), commands->command_icon());
}

} // namespace gdunit4_coverage
