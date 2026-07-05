// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Single choke point for every gdUnit4 GDScript API the native command layer
// touches. All access is reflection (loaded script resources +
// call-by-name), so this class validates the expected methods at load time
// and degrades with one clear warning when the installed gdUnit4 version no
// longer matches, instead of failing silently at each scattered call site.
//
// Deliberately NOT part of this reflection layer: GdUnitCommandHandler and the
// GdUnitBaseCommand hierarchy - the native commands self-register in the
// editor Command Palette and track the session state via gdUnit4's signals,
// so those private internals are no longer touched at all.

#ifndef GDUNIT4_COVERAGE_GDUNIT4_REFLECTION_H
#define GDUNIT4_COVERAGE_GDUNIT4_REFLECTION_H

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace gdunit4_coverage {

/// Reflection layer over gdUnit4's GDScript API. One instance is owned by
/// GdUnit4CoverageCommands; load() resolves and validates all touched
/// scripts, every accessor no-ops safely when gdUnit4 is not available.
class GdUnit4Reflection {
public:
	/// Loads and validates the gdUnit4 scripts. Returns the availability;
	/// pushes a single warning listing everything that failed to resolve.
	bool load();
	bool is_available() const { return available; }

	/// GdUnitTestDiscoverer.run(): full project discovery. Returns the
	/// coroutine state object (connect to its "completed" signal) or, should
	/// a future gdUnit4 version complete synchronously, the result Array.
	godot::Variant discover_all_tests() const;
	/// GdUnitTestDiscoverer.discover_tests(script, sink): synchronous
	/// per-script discovery, the sink callable receives each GdUnitTestCase.
	void discover_tests(const godot::Variant &p_script, const godot::Callable &p_sink) const;
	/// GdUnitTestDiscoverSink.discover(test_case): feeds the discovered test
	/// into gdUnit4's inspector tree.
	void sink_discover(const godot::Variant &p_test_case) const;
	void console_log_discover_results(const godot::Array &p_tests) const;

	/// Expands the given paths into test-suite scripts: directories are
	/// scanned recursively (GdUnitTestSuiteScanner.scan_directory), plain
	/// gd/cs files are included when they are test suites.
	godot::Array scan_test_suites(const godot::PackedStringArray &p_paths) const;
	bool is_test_suite(const godot::Variant &p_script) const;
	/// True when the path is a directory or a gd/cs test-suite script -
	/// the FileSystem dock visibility filter.
	bool is_directory_or_test_suite(const godot::String &p_path) const;

	/// A typed Array[GdUnitTestCase] - gdUnit4's typed-array parameters
	/// (GdUnit4CoverageRunner::execute, console_log_discover_results) reject plain
	/// arrays.
	godot::Array new_test_case_array() const;

	/// Emits GdUnitEventTestDiscoverStart/End on the gdunit_event signal
	/// (populates/refreshes the inspector tree during partial discovery).
	void emit_discover_start() const;
	void emit_discover_end() const;
	/// Emits GdUnitSessionClose on the gdunit_event signal: ends the
	/// inspector's session state after a run was killed before it closed its
	/// session (as GdUnitCommandTestSession._do_stop does).
	void emit_session_close() const;

	/// The GdUnitSignals singleton instance, or nullptr while gdUnit4 has
	/// not created it yet (it is created lazily, never by this extension -
	/// gdUnit4 owns its disposal).
	static godot::Object *gdunit_signals();
	/// The gdUnit4 inspector main panel, or nullptr when not present.
	static godot::Object *inspector();
	/// The stop button of the gdUnit4 inspector toolbar, or nullptr when not
	/// present.
	static godot::Object *inspector_stop_button();
	/// The tests selected in the inspector tree. r_has_selection reports
	/// whether a tree item was selected at all (an empty result with a
	/// selection means the selection contains no tests).
	godot::Array collect_inspector_selection(bool &r_has_selection) const;

private:
	godot::Ref<godot::Script> load_and_validate(const godot::String &p_path,
			const godot::PackedStringArray &p_methods, godot::PackedStringArray &r_missing) const;
	static bool has_script_method(const godot::Ref<godot::Script> &p_script, const godot::String &p_method);

	godot::Ref<godot::Script> discoverer_script;
	godot::Ref<godot::Script> scanner_script;
	godot::Ref<godot::Script> sink_script;
	godot::Ref<godot::Script> test_case_script;
	godot::Ref<godot::Script> discover_start_script;
	godot::Ref<godot::Script> discover_end_script;
	godot::Ref<godot::Script> session_close_script;
	bool available = false;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_GDUNIT4_REFLECTION_H
