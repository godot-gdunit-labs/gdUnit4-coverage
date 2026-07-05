// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "gdunit4_reflection.h"

#include "gdunit4_contract.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

namespace {

godot::PackedStringArray make_methods(std::initializer_list<const char *> p_names) {
	godot::PackedStringArray methods;
	for (const char *name : p_names) {
		methods.push_back(name);
	}
	return methods;
}

} // namespace

bool GdUnit4Reflection::load() {
	godot::PackedStringArray missing;
	discoverer_script = load_and_validate(gdunit4::DISCOVERER_SCRIPT,
			make_methods({ "run", "discover_tests", "console_log_discover_results" }), missing);
	scanner_script = load_and_validate(gdunit4::SCANNER_SCRIPT,
			make_methods({ "scan_directory", "load_with_disabled_warnings", "is_test_suite" }), missing);
	sink_script = load_and_validate(gdunit4::SINK_SCRIPT, make_methods({ "discover" }), missing);
	test_case_script = load_and_validate(gdunit4::TEST_CASE_SCRIPT, godot::PackedStringArray(), missing);
	discover_start_script = load_and_validate(gdunit4::DISCOVER_START_SCRIPT, godot::PackedStringArray(), missing);
	discover_end_script = load_and_validate(gdunit4::DISCOVER_END_SCRIPT, godot::PackedStringArray(), missing);
	session_close_script = load_and_validate(gdunit4::SESSION_CLOSE_SCRIPT, godot::PackedStringArray(), missing);
	// The native runner drives these two itself; validated here so a gdUnit4
	// mismatch disables the commands up front instead of failing mid-run.
	load_and_validate(gdunit4::RUNNER_CONFIG_SCRIPT,
			make_methods({ "set_server_port", "add_test_cases", "save_config" }), missing);
	load_and_validate(gdunit4::SIGNALS_SCRIPT, make_methods({ "instance" }), missing);

	available = missing.is_empty();
	if (!available) {
		godot::UtilityFunctions::push_warning(godot::vformat(
				"gdUnit4 Coverage: the installed gdUnit4 version does not match the expected API, coverage commands are disabled. Missing: %s",
				godot::String(", ").join(missing)));
	}
	return available;
}

godot::Ref<godot::Script> GdUnit4Reflection::load_and_validate(const godot::String &p_path,
		const godot::PackedStringArray &p_methods, godot::PackedStringArray &r_missing) const {
	const godot::Ref<godot::Script> script = godot::ResourceLoader::get_singleton()->load(p_path);
	if (script.is_null()) {
		r_missing.push_back(p_path);
		return script;
	}
	for (int64_t i = 0; i < p_methods.size(); i++) {
		if (!has_script_method(script, p_methods[i])) {
			r_missing.push_back(godot::vformat("%s.%s()", p_path.get_file(), p_methods[i]));
		}
	}
	return script;
}

bool GdUnit4Reflection::has_script_method(const godot::Ref<godot::Script> &p_script, const godot::String &p_method) {
	// Object::has_method() on a Script reports the Script resource's own
	// methods - the declared (static and instance) methods live in the
	// script method list.
	godot::TypedArray<godot::Dictionary> methods = p_script->get_script_method_list();
	for (int64_t i = 0; i < methods.size(); i++) {
		const godot::Dictionary method = methods[i];
		if (godot::String(method.get("name", godot::String())) == p_method) {
			return true;
		}
	}
	return false;
}

godot::Variant GdUnit4Reflection::discover_all_tests() const {
	if (!available) {
		return godot::Variant();
	}
	// Static coroutine - the caller deals with the returned function state.
	return discoverer_script->call("run");
}

void GdUnit4Reflection::discover_tests(const godot::Variant &p_script, const godot::Callable &p_sink) const {
	if (available) {
		discoverer_script->call("discover_tests", p_script, p_sink);
	}
}

void GdUnit4Reflection::sink_discover(const godot::Variant &p_test_case) const {
	if (available) {
		sink_script->call("discover", p_test_case);
	}
}

void GdUnit4Reflection::console_log_discover_results(const godot::Array &p_tests) const {
	if (available) {
		discoverer_script->call("console_log_discover_results", p_tests);
	}
}

godot::Array GdUnit4Reflection::scan_test_suites(const godot::PackedStringArray &p_paths) const {
	godot::Array scripts;
	if (!available) {
		return scripts;
	}
	// scan_directory is an instance method - one scanner serves all paths.
	godot::Variant scanner = scanner_script->call("new");
	godot::Object *scanner_instance = scanner;
	if (scanner_instance == nullptr) {
		godot::UtilityFunctions::push_warning("gdUnit4 Coverage: could not create a GdUnitTestSuiteScanner instance.");
		return scripts;
	}
	for (int64_t i = 0; i < p_paths.size(); i++) {
		const godot::String path = p_paths[i];
		if (godot::DirAccess::dir_exists_absolute(path)) {
			scripts.append_array(scanner_instance->call("scan_directory", path));
			continue;
		}
		const godot::String extension = path.get_extension();
		if (extension == "gd" || extension == "cs") {
			const godot::Variant script = scanner_script->call("load_with_disabled_warnings", path);
			if (is_test_suite(script)) {
				scripts.push_back(script);
			}
		}
	}
	return scripts;
}

bool GdUnit4Reflection::is_test_suite(const godot::Variant &p_script) const {
	if (!available || p_script.get_type() != godot::Variant::OBJECT) {
		return false;
	}
	return scanner_script->call("is_test_suite", p_script);
}

bool GdUnit4Reflection::is_directory_or_test_suite(const godot::String &p_path) const {
	if (godot::DirAccess::dir_exists_absolute(p_path)) {
		return true;
	}
	const godot::String extension = p_path.get_extension();
	if (extension != "gd" && extension != "cs") {
		return false;
	}
	return is_test_suite(scanner_script->call("load_with_disabled_warnings", p_path));
}

godot::Array GdUnit4Reflection::new_test_case_array() const {
	godot::Array tests;
	if (available) {
		// Array[GdUnitTestCase]: GdUnitTestCase extends RefCounted.
		tests.set_typed(godot::Variant::OBJECT, "RefCounted", test_case_script);
	}
	return tests;
}

void GdUnit4Reflection::emit_discover_start() const {
	godot::Object *signals = gdunit_signals();
	if (available && signals != nullptr) {
		signals->emit_signal("gdunit_event", discover_start_script->call("new"));
	}
}

void GdUnit4Reflection::emit_discover_end() const {
	godot::Object *signals = gdunit_signals();
	if (available && signals != nullptr) {
		signals->emit_signal("gdunit_event", discover_end_script->call("new", 0, 0));
	}
}

void GdUnit4Reflection::emit_session_close() const {
	godot::Object *signals = gdunit_signals();
	if (available && signals != nullptr) {
		signals->emit_signal("gdunit_event", session_close_script->call("new"));
	}
}

godot::Object *GdUnit4Reflection::gdunit_signals() {
	godot::Engine *engine = godot::Engine::get_singleton();
	if (!engine->has_meta(gdunit4::SIGNALS_META)) {
		return nullptr;
	}
	return engine->get_meta(gdunit4::SIGNALS_META);
}

godot::Object *GdUnit4Reflection::inspector() {
	godot::Control *base_control = godot::EditorInterface::get_singleton()->get_base_control();
	if (base_control == nullptr || !base_control->has_meta(gdunit4::INSPECTOR_META)) {
		return nullptr;
	}
	return base_control->get_meta(gdunit4::INSPECTOR_META);
}

godot::Object *GdUnit4Reflection::inspector_stop_button() {
	// The toolbar sits next to the inspector main panel in the gdUnit4 dock
	// scene, the panel's owner.
	godot::Node *panel = godot::Object::cast_to<godot::Node>(inspector());
	godot::Node *dock = panel != nullptr ? panel->get_owner() : nullptr;
	if (dock == nullptr) {
		return nullptr;
	}
	const godot::TypedArray<godot::Node> buttons = dock->find_children("*", "Button", true, false);
	for (int64_t i = 0; i < buttons.size(); i++) {
		godot::Object *button = buttons[i];
		if (button->has_meta(gdunit4::TOOLBAR_COMMAND_META) && godot::String(button->get_meta(gdunit4::TOOLBAR_COMMAND_META)) == gdunit4::STOP_COMMAND_ID) {
			return button;
		}
	}
	return nullptr;
}

godot::Array GdUnit4Reflection::collect_inspector_selection(bool &r_has_selection) const {
	r_has_selection = false;
	godot::Object *inspector_panel = inspector();
	if (!available || inspector_panel == nullptr) {
		return new_test_case_array();
	}
	// The inspector's tree and its collect method are gdUnit4 internals
	// without a public API - report a mismatch instead of failing silently.
	godot::Object *tree = inspector_panel->get(gdunit4::INSPECTOR_TREE_PROPERTY);
	if (tree == nullptr || !inspector_panel->has_method(gdunit4::INSPECTOR_COLLECT_METHOD)) {
		godot::UtilityFunctions::push_warning(godot::vformat(
				"gdUnit4 Coverage: the gdUnit4 inspector has no '%s' tree or '%s()' method - the installed gdUnit4 version is not supported.",
				gdunit4::INSPECTOR_TREE_PROPERTY, gdunit4::INSPECTOR_COLLECT_METHOD));
		return new_test_case_array();
	}
	const godot::Variant selected_item = tree->call("get_selected");
	godot::Object *selected_object = selected_item;
	if (selected_object == nullptr) {
		return new_test_case_array();
	}
	r_has_selection = true;
	return inspector_panel->call(gdunit4::INSPECTOR_COLLECT_METHOD, selected_item);
}

} // namespace gdunit4_coverage
