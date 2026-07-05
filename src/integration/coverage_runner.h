// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Executes gdUnit4 tests with coverage on the configured gdcov runner binary.
//
// The coverage counterpart of gdUnit4's GdUnitCommandTestSession: it
// reproduces gdUnit4's editor test run (GdUnitTestRunner.tscn streaming its
// events back over gdUnit4's TCP server) but launches the gdcov binary with
// the coverage activation flags instead of the editor's own binary.
//
// Registered at SCENE level (not editor-only): the runner itself needs no
// editor APIs, so the headless test suite (tests/coverage_runner_test.gd)
// can construct and exercise it directly. The gdUnit4 access is reflection
// (loaded script resources), resolved lazily per call.

#ifndef GDUNIT4_COVERAGE_COVERAGE_RUNNER_H
#define GDUNIT4_COVERAGE_COVERAGE_RUNNER_H

#include "gdunit4_contract.h"
#include "message_severity.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace gdunit4_coverage {

/// Spawns the gdcov runner on a test selection and terminates it again
/// after the streamed SESSION_CLOSE (with the same 0.5 s flush grace period
/// gdUnit4's own session command uses).
///
/// User-facing problems (missing gdcov path, no active test server, ...)
/// are reported via the "runner_message" signal instead of push_error -
/// the editor command layer shows them as a toast plus a plain Output line,
/// keeping the error log clean. Without a connected listener (bare CLI use)
/// the messages fall back to push_warning/push_error so they are never silent.
class GdUnit4CoverageRunner : public godot::RefCounted {
	GDCLASS(GdUnit4CoverageRunner, godot::RefCounted)

public:
	/// True while a spawned coverage run is still in progress.
	bool is_running() const;
	/// Terminates a running coverage run (mirrors GdUnitCommandTestSession.stop).
	void stop();

	/// Runs the given tests (Array[GdUnitTestCase]) with coverage on the
	/// configured gdcov runner. The spawned runner streams its events back
	/// over gdUnit4's TCP server, so the inspector and console update like a
	/// normal editor test run. p_partial marks a selection run as opposed to
	/// an overall run of all discovered tests - the spawned runner reads it
	/// back via the session-mode file to decide how the exported report is
	/// applied.
	void execute(const godot::Array &p_tests, bool p_partial);

	/// The gdcov runner binary to spawn (absolute or res:// path). The editor
	/// sets it from its editor setting before every run.
	void set_gdcov_path(const godot::String &p_path) { gdcov_path = p_path; }
	godot::String get_gdcov_path() const { return gdcov_path; }

	/// Validates the preconditions and returns the gdcov runner path as an OS
	/// path, or an empty string (with a reported error message) when a
	/// coverage run cannot start.
	godot::String resolve_gdcov_runner();

	/// Compares the version encoded in the gdcov binary's own FILENAME (see
	/// parse_gdcov_filename_version) against the running engine's Godot
	/// minor - gdcov's engine parses and runs the project's scripts, so the
	/// minor must match exactly, or a mismatch would otherwise surface as
	/// opaque script errors inside the spawned runner. Deliberately reads no
	/// file content and executes nothing: a version check must not need more
	/// from the operating system than the coverage run it guards, and a
	/// filename comparison needs nothing from it at all. The "Setup Coverage
	/// Runner" download command names the binary accordingly; a manually
	/// placed or renamed file without a version in its name is rejected with
	/// a message explaining why, rather than silently trusted or probed.
	/// Reports a clear error and returns false on any problem.
	bool is_gdcov_version_compatible(const godot::String &p_gdcov_path);

	/// The tests gdcov can run: GDScript test suites only. gdcov is a build
	/// without .NET, and gdUnit4 aborts the whole session at the first suite
	/// it cannot load.
	static godot::Array filter_gdscript_tests(const godot::Array &p_tests);

	/// Saves the runner config (test list + the editor's TCP server port)
	/// that the spawned GdUnitTestRunner reads to connect back and stream
	/// its events. An empty path uses GdUnitRunnerConfig.CONFIG_FILE.
	bool save_runner_config(const godot::Array &p_tests, const godot::String &p_path = godot::String());

	/// Writes the one-shot session-mode file the native hook consumes inside
	/// the spawned runner (deleted there on startup, so it never outlives one
	/// run). An empty path uses settings::SESSION_MODE_FILE.
	bool save_session_mode(bool p_partial, const godot::String &p_path = godot::String());
	/// Deletes the session-mode file again when the runner did not start. An
	/// empty path uses settings::SESSION_MODE_FILE.
	void remove_session_mode(const godot::String &p_path = godot::String());

	/// Mirrors GdUnitCommandTestSession's non-debug arguments, plus the
	/// coverage activation flags: -d activates the EngineDebugger (the
	/// in-process coverage path requires it), --ignore-error-breaks keeps
	/// gdUnit4's editor-only scripts from breaking on the local debugger.
	godot::PackedStringArray build_arguments() const;

	/// gdUnit4 'gdunit_event' handler: terminates the spawned runner shortly
	/// after the streamed SESSION_CLOSE (it never quits by itself).
	void _on_gdunit_event(const godot::Variant &p_event);

	/// Parses a gdcov filename of the form "gdcov-<major>.<minor>..." (e.g.
	/// "gdcov-4.7-stable.exe" -> "4.7") into "major.minor", or an empty
	/// string when the filename carries no leading gdcov-<version> prefix.
	static godot::String parse_gdcov_filename_version(const godot::String &p_filename);

protected:
	static void _bind_methods();

private:
	/// Emits "runner_message" (severity, message); falls back to
	/// push_warning/push_error when no listener is connected.
	void report(MessageSeverity p_severity, const godot::String &p_message);
	void connect_gdunit_event();
	godot::Ref<godot::Script> runner_config_script();
	godot::Ref<godot::Script> test_case_script();

	godot::String gdcov_path;
	godot::Ref<godot::Script> config_script;
	godot::Ref<godot::Script> case_script;
	int64_t runner_pid = -1;
	int64_t event_type_session_close = gdunit4::DEFAULT_EVENT_SESSION_CLOSE;
	bool event_type_loaded = false;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_RUNNER_H
