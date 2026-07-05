// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_runner.h"

#include "coverage_settings.h"
#include "gdunit4_contract.h"
#include "gdunit4_events.h"
#include "godot_version.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/reg_ex.hpp>
#include <godot_cpp/classes/reg_ex_match.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

namespace {

// Same flush grace period after SESSION_CLOSE as GdUnitCommandTestSession.stop.
constexpr double KILL_GRACE_SEC = 0.5;

} // namespace

bool GdUnit4CoverageRunner::is_running() const {
	return runner_pid > 0 && godot::OS::get_singleton()->is_process_running(static_cast<int32_t>(runner_pid));
}

void GdUnit4CoverageRunner::stop() {
	if (is_running()) {
		const godot::Error result = godot::OS::get_singleton()->kill(static_cast<int32_t>(runner_pid));
		if (result != godot::OK) {
			report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: stopping the gdcov runner failed: %s", godot::UtilityFunctions::error_string(result)));
		}
	}
	runner_pid = -1;
}

void GdUnit4CoverageRunner::report(MessageSeverity p_severity, const godot::String &p_message) {
	// Without a listener (bare CLI use) the message must never be silent -
	// fall back to the engine log.
	if (get_signal_connection_list("runner_message").is_empty()) {
		if (p_severity == MESSAGE_ERROR) {
			godot::UtilityFunctions::push_error(p_message);
		} else if (p_severity == MESSAGE_WARNING) {
			godot::UtilityFunctions::push_warning(p_message);
		} else {
			godot::UtilityFunctions::print(p_message);
		}
		return;
	}
	emit_signal("runner_message", p_severity, p_message);
}

void GdUnit4CoverageRunner::execute(const godot::Array &p_tests, bool p_partial) {
	if (is_running()) {
		report(MESSAGE_WARNING, "gdUnit4 Coverage: a coverage run is already in progress.");
		return;
	}
	const godot::String runner_path = resolve_gdcov_runner();
	if (runner_path.is_empty()) {
		return;
	}
	const godot::Array tests = filter_gdscript_tests(p_tests);
	const int64_t skipped = p_tests.size() - tests.size();
	if (skipped > 0) {
		report(MESSAGE_WARNING, godot::vformat("gdUnit4 Coverage: skipped %d C# tests, gdcov runs GDScript tests only.", skipped));
	}
	if (tests.is_empty()) {
		report(MESSAGE_WARNING, "gdUnit4 Coverage: no tests found to run.");
		return;
	}
	if (!save_runner_config(tests)) {
		return;
	}
	if (!save_session_mode(p_partial)) {
		return;
	}
	if (godot::Engine::get_singleton()->is_editor_hint()) {
		const godot::Ref<godot::Script> editor_controls = godot::ResourceLoader::get_singleton()->load(gdunit4::EDITOR_CONTROLS_SCRIPT);
		if (editor_controls.is_valid()) {
			editor_controls->call("save_all_open_script");
		}
	}

	runner_pid = godot::OS::get_singleton()->create_process(runner_path, build_arguments(), false);
	if (runner_pid <= 0) {
		runner_pid = -1;
		// Nobody consumes the one-shot mode file now: left behind, it would
		// turn the next coverage run (also a CLI run) into a partial one.
		remove_session_mode();
		report(MESSAGE_ERROR, "gdUnit4 Coverage: failed to start the gdcov runner.");
		return;
	}
	// The spawned runner process does not quit by itself - like gdUnit4's own
	// session command we terminate it when the session has closed. The event
	// arrives here because gdUnit4's server re-emits the streamed runner
	// events into GdUnitSignals. Connected lazily (not at construction): at
	// this point gdUnit4 is fully active and owns the signals disposal.
	connect_gdunit_event();
	godot::UtilityFunctions::print(godot::vformat("gdUnit4 Coverage: running %d tests with coverage on '%s' (pid %d).", tests.size(), runner_path, runner_pid));
	emit_signal("run_started", tests.size(), p_partial);
}

godot::Array GdUnit4CoverageRunner::filter_gdscript_tests(const godot::Array &p_tests) {
	godot::Array tests;
	for (int64_t i = 0; i < p_tests.size(); i++) {
		const godot::Variant test = p_tests[i];
		const godot::Object *test_case = test;
		if (test_case != nullptr && godot::String(test_case->get("source_file")).get_extension() == "gd") {
			tests.push_back(test);
		}
	}
	return tests;
}

godot::String GdUnit4CoverageRunner::resolve_gdcov_runner() {
	if (!godot::Engine::get_singleton()->has_meta(gdunit4::SERVER_PORT_META)) {
		report(MESSAGE_ERROR, "gdUnit4 Coverage: the gdUnit4 test server is not active. Open the gdUnit4 inspector and try again.");
		return godot::String();
	}
	if (gdcov_path.is_empty()) {
		report(MESSAGE_ERROR, "gdUnit4 Coverage: no gdcov runner configured - run \"Setup Coverage Runner\" or set 'Editor Settings > Gdunit4 Coverage > Runner > Gdcov Path'.");
		return godot::String();
	}
	// OS::create_process needs a real OS path, never a virtual res:// one.
	const godot::String os_path = godot::ProjectSettings::get_singleton()->globalize_path(gdcov_path);
	if (!godot::FileAccess::file_exists(os_path)) {
		report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: gdcov runner not found at '%s'.", os_path));
		return godot::String();
	}
	if (!is_gdcov_version_compatible(os_path)) {
		return godot::String();
	}
	return os_path;
}

godot::String GdUnit4CoverageRunner::parse_gdcov_filename_version(const godot::String &p_filename) {
	godot::Ref<godot::RegEx> regex;
	regex.instantiate();
	regex->compile("^gdcov-(\\d+)\\.(\\d+)");
	const godot::Ref<godot::RegExMatch> match = regex->search(p_filename);
	if (match.is_null()) {
		return godot::String();
	}
	return godot::vformat("%s.%s", match->get_string(1), match->get_string(2));
}

bool GdUnit4CoverageRunner::is_gdcov_version_compatible(const godot::String &p_gdcov_path) {
	const godot::String runner_version = parse_gdcov_filename_version(p_gdcov_path.get_file());
	const godot::String engine_version = godot_minor_version();
	if (runner_version.is_empty()) {
		report(MESSAGE_ERROR,
				godot::vformat("gdUnit4 Coverage: '%s' is not a version-named gdcov binary (expected a filename starting with 'gdcov-%s', e.g. from the \"Setup Coverage Runner\" command) - rename it or re-download it.",
						p_gdcov_path, engine_version));
		return false;
	}
	if (runner_version != engine_version) {
		report(MESSAGE_ERROR,
				godot::vformat("gdUnit4 Coverage: the gdcov runner at '%s' is named for Godot %s, but this project runs on Godot %s - gdcov must match the project's Godot minor exactly. Install the matching gdcov build.",
						p_gdcov_path, runner_version, engine_version));
		return false;
	}
	return true;
}

bool GdUnit4CoverageRunner::save_runner_config(const godot::Array &p_tests, const godot::String &p_path) {
	const godot::Ref<godot::Script> config_resource = runner_config_script();
	if (config_resource.is_null()) {
		report(MESSAGE_ERROR, "gdUnit4 Coverage: GdUnitRunnerConfig not found - is the gdUnit4 addon installed?");
		return false;
	}
	const godot::String path = p_path.is_empty() ? godot::String(config_resource->get("CONFIG_FILE")) : p_path;
	const int64_t server_port = godot::Engine::get_singleton()->get_meta(gdunit4::SERVER_PORT_META, -1);

	// add_test_cases takes a typed Array[GdUnitTestCase] - normalize, the
	// tests may arrive as a plain Array (e.g. from the test suite).
	godot::Array tests;
	tests.set_typed(godot::Variant::OBJECT, "RefCounted", test_case_script());
	tests.assign(p_tests);

	const godot::Variant config = config_resource->call("new");
	godot::Object *config_object = config;
	if (config_object == nullptr) {
		report(MESSAGE_ERROR, "gdUnit4 Coverage: could not create a GdUnitRunnerConfig instance.");
		return false;
	}
	config_object->call("set_server_port", server_port);
	config_object->call("add_test_cases", tests);
	const godot::Variant result = config_object->call("save_config", path);
	godot::Object *result_object = result;
	if (result_object == nullptr || bool(result_object->call("is_error"))) {
		const godot::String message = result_object != nullptr ? godot::String(result_object->call("error_message")) : godot::String("save_config failed");
		report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: %s", message));
		return false;
	}
	return true;
}

bool GdUnit4CoverageRunner::save_session_mode(bool p_partial, const godot::String &p_path) {
	const godot::String path = p_path.is_empty() ? godot::String(settings::SESSION_MODE_FILE) : p_path;
	const godot::String global_path = godot::ProjectSettings::get_singleton()->globalize_path(path);
	const godot::Error error = godot::DirAccess::make_dir_recursive_absolute(global_path.get_base_dir());
	if (error != godot::OK) {
		report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: can't create the session mode directory for '%s': %s", path, godot::UtilityFunctions::error_string(error)));
		return false;
	}
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(path, godot::FileAccess::WRITE);
	if (file.is_null()) {
		report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: can't write the session mode file '%s': %s", path, godot::UtilityFunctions::error_string(godot::FileAccess::get_open_error())));
		return false;
	}
	if (!file->store_string(p_partial ? settings::SESSION_MODE_PARTIAL : settings::SESSION_MODE_OVERALL)) {
		report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: can't write the session mode file '%s'.", path));
		return false;
	}
	return true;
}

void GdUnit4CoverageRunner::remove_session_mode(const godot::String &p_path) {
	const godot::String path = p_path.is_empty() ? godot::String(settings::SESSION_MODE_FILE) : p_path;
	if (godot::FileAccess::file_exists(path)) {
		godot::DirAccess::remove_absolute(godot::ProjectSettings::get_singleton()->globalize_path(path));
	}
}

godot::PackedStringArray GdUnit4CoverageRunner::build_arguments() const {
	godot::PackedStringArray arguments;
	if (godot::OS::get_singleton()->is_stdout_verbose()) {
		arguments.push_back("--verbose");
	}
	arguments.push_back("--no-window");
	arguments.push_back("--path");
	arguments.push_back(godot::ProjectSettings::get_singleton()->globalize_path("res://"));
	// --log-file wants a real filesystem path, not user:// - unlike the runner
	// config/session-mode files, which the spawned runner itself resolves.
	arguments.push_back("--log-file");
	arguments.push_back(godot::ProjectSettings::get_singleton()->globalize_path(settings::RUNNER_LOG_FILE));
	arguments.push_back("-d");
	arguments.push_back("--ignore-error-breaks");
	arguments.push_back(gdunit4::TEST_RUNNER_SCENE);
	arguments.push_back("--");
	arguments.push_back(settings::COVERAGE_RUN_ARGUMENT);
	return arguments;
}

void GdUnit4CoverageRunner::_on_gdunit_event(const godot::Variant &p_event) {
	godot::Object *event = p_event;
	if (event == nullptr || !is_running()) {
		return;
	}
	if (!event_type_loaded) {
		event_type_session_close = gdunit4::load_event_type("SESSION_CLOSE", gdunit4::DEFAULT_EVENT_SESSION_CLOSE);
		event_type_loaded = true;
	}
	if (int64_t(event->call("type")) != event_type_session_close) {
		return;
	}
	// Give the runner time to flush its remaining RPCs (same grace period as
	// GdUnitCommandTestSession.stop), then terminate it.
	godot::SceneTree *tree = godot::Object::cast_to<godot::SceneTree>(godot::Engine::get_singleton()->get_main_loop());
	if (tree == nullptr) {
		stop();
		return;
	}
	godot::Ref<godot::SceneTreeTimer> timer = tree->create_timer(KILL_GRACE_SEC);
	timer->connect("timeout", godot::Callable(this, "stop"), godot::Object::CONNECT_ONE_SHOT);
}

void GdUnit4CoverageRunner::connect_gdunit_event() {
	const godot::Ref<godot::Script> signals_script = godot::ResourceLoader::get_singleton()->load(gdunit4::SIGNALS_SCRIPT);
	if (signals_script.is_null()) {
		return;
	}
	godot::Object *signals = signals_script->call("instance");
	if (signals == nullptr) {
		return;
	}
	if (!signals->is_connected("gdunit_event", godot::Callable(this, "_on_gdunit_event"))) {
		signals->connect("gdunit_event", godot::Callable(this, "_on_gdunit_event"));
	}
}

godot::Ref<godot::Script> GdUnit4CoverageRunner::runner_config_script() {
	if (config_script.is_null()) {
		config_script = godot::ResourceLoader::get_singleton()->load(gdunit4::RUNNER_CONFIG_SCRIPT);
	}
	return config_script;
}

godot::Ref<godot::Script> GdUnit4CoverageRunner::test_case_script() {
	if (case_script.is_null()) {
		case_script = godot::ResourceLoader::get_singleton()->load(gdunit4::TEST_CASE_SCRIPT);
	}
	return case_script;
}

void GdUnit4CoverageRunner::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("is_running"), &GdUnit4CoverageRunner::is_running);
	godot::ClassDB::bind_method(godot::D_METHOD("stop"), &GdUnit4CoverageRunner::stop);
	godot::ClassDB::bind_method(godot::D_METHOD("execute", "tests", "partial"), &GdUnit4CoverageRunner::execute);
	godot::ClassDB::bind_method(godot::D_METHOD("set_gdcov_path", "path"), &GdUnit4CoverageRunner::set_gdcov_path);
	godot::ClassDB::bind_method(godot::D_METHOD("get_gdcov_path"), &GdUnit4CoverageRunner::get_gdcov_path);
	ADD_PROPERTY(godot::PropertyInfo(godot::Variant::STRING, "gdcov_path"), "set_gdcov_path", "get_gdcov_path");
	godot::ClassDB::bind_method(godot::D_METHOD("resolve_gdcov_runner"), &GdUnit4CoverageRunner::resolve_gdcov_runner);
	godot::ClassDB::bind_method(godot::D_METHOD("is_gdcov_version_compatible", "gdcov_path"), &GdUnit4CoverageRunner::is_gdcov_version_compatible);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunner", godot::D_METHOD("filter_gdscript_tests", "tests"), &GdUnit4CoverageRunner::filter_gdscript_tests);
	godot::ClassDB::bind_method(godot::D_METHOD("save_runner_config", "tests", "path"), &GdUnit4CoverageRunner::save_runner_config, DEFVAL(godot::String()));
	godot::ClassDB::bind_method(godot::D_METHOD("save_session_mode", "partial", "path"), &GdUnit4CoverageRunner::save_session_mode, DEFVAL(godot::String()));
	godot::ClassDB::bind_method(godot::D_METHOD("remove_session_mode", "path"), &GdUnit4CoverageRunner::remove_session_mode, DEFVAL(godot::String()));
	godot::ClassDB::bind_method(godot::D_METHOD("build_arguments"), &GdUnit4CoverageRunner::build_arguments);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_gdunit_event", "event"), &GdUnit4CoverageRunner::_on_gdunit_event);
	// User-facing problem reports, severity is a MessageSeverity.
	ADD_SIGNAL(godot::MethodInfo("runner_message",
			godot::PropertyInfo(godot::Variant::INT, "severity"),
			godot::PropertyInfo(godot::Variant::STRING, "message")));
	// The gdcov runner was spawned for the given number of tests.
	ADD_SIGNAL(godot::MethodInfo("run_started",
			godot::PropertyInfo(godot::Variant::INT, "test_count"),
			godot::PropertyInfo(godot::Variant::BOOL, "partial")));
}

} // namespace gdunit4_coverage
