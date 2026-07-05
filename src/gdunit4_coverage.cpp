// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// GDExtension entry point. Registers the GdUnit4Coverage class and exposes it
// as an engine singleton. The editor classes are only registered: the addon's
// GDScript plugin hosts GdUnit4CoverageEditorIntegration while it is enabled.
// The editor, runner, downloader and test support classes are built into the
// debug library only (GDUNIT4_COVERAGE_TOOLS, see SConstruct): the editor and
// the test runs load that one, an exported release game needs none of them.

#include "gdunit4_coverage.h"

#include "integration/coverage_singleton.h"
#include "integration/line_hit_recorder.h"

#ifdef GDUNIT4_COVERAGE_TOOLS
#include "editor/coverage_commands.h"
#include "editor/coverage_editor_integration.h"
#include "editor/coverage_report_panel.h"
#include "editor/coverage_runner_downloader.h"
#include "editor/coverage_runner_setup_prompt.h"
#include "editor/coverage_script_decorator.h"
#include "editor/coverage_settings_dialog.h"
#include "integration/coverage_runner.h"
#include "integration/test_support.h"
#endif

#include <gdextension_interface.h>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

using namespace godot;

static gdunit4_coverage::GdUnit4Coverage *coverage_singleton = nullptr;

void initialize_gdunit4_coverage_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
#ifdef GDUNIT4_COVERAGE_TOOLS
		// Editor integration: coverage gutter + report panel.
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageSettingsDialog>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageRunnerSetupPrompt>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageReportPanel>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageCommands>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageScriptEditorContextMenu>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageFileSystemContextMenu>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageScriptDecorator>();
		ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageEditorIntegration>();
#endif
		return;
	}
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	ClassDB::register_class<gdunit4_coverage::GdUnit4Coverage>();
#ifdef GDUNIT4_COVERAGE_TOOLS
	// Internal: entry points of this project's own test suites.
	ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageTestSupport>();
	// SCENE level (not editor-only): the runner needs no editor APIs, so the
	// headless test suite can construct and exercise it directly.
	ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageRunner>();
	// Its static manifest/hash helpers are pure and unit-tested headlessly;
	// the Node itself (HTTPRequest child) only actually runs inside the editor.
	ClassDB::register_class<gdunit4_coverage::GdUnit4CoverageRunnerDownloader>();
#endif
	coverage_singleton = memnew(gdunit4_coverage::GdUnit4Coverage);
	Engine::get_singleton()->register_singleton("GdUnit4Coverage", coverage_singleton);
	// The debugger is set up before SCENE-level extensions, scripts start
	// later: a runner started by a coverage command records everything a
	// script runs. Any other process returns after an argument check.
	coverage_singleton->arm_at_engine_start();
}

void uninitialize_gdunit4_coverage_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	if (coverage_singleton != nullptr) {
		Engine::get_singleton()->unregister_singleton("GdUnit4Coverage");
		memdelete(coverage_singleton);
		coverage_singleton = nullptr;
	}
	// The engine must not call into the library once it is unloaded.
	gdunit4_coverage::LineHitRecorder::shutdown();
}

extern "C" {
// Library entry point, referenced by the .gdextension manifest.
GDExtensionBool GDE_EXPORT gdunit4_coverage_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, const GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	godot::GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

	init_obj.register_initializer(initialize_gdunit4_coverage_module);
	init_obj.register_terminator(uninitialize_gdunit4_coverage_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

	return init_obj.init();
}
}
