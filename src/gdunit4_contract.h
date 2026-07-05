// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Every gdUnit4 script path, scene and meta key the extension depends on.
// gdUnit4 is driven by reflection, so these names are the whole contract with
// the installed gdUnit4 version - keep them in this one place.

#ifndef GDUNIT4_COVERAGE_GDUNIT4_CONTRACT_H
#define GDUNIT4_COVERAGE_GDUNIT4_CONTRACT_H

#include <cstdint>

namespace gdunit4_coverage {
namespace gdunit4 {

inline constexpr const char *PLUGIN_CFG = "res://addons/gdUnit4/plugin.cfg";

inline constexpr const char *RUNNER_CONFIG_SCRIPT = "res://addons/gdUnit4/src/core/GdUnitRunnerConfig.gd";
inline constexpr const char *SIGNALS_SCRIPT = "res://addons/gdUnit4/src/core/GdUnitSignals.gd";
inline constexpr const char *SCANNER_SCRIPT = "res://addons/gdUnit4/src/core/GdUnitTestSuiteScanner.gd";
inline constexpr const char *DISCOVERER_SCRIPT = "res://addons/gdUnit4/src/core/discovery/GdUnitTestDiscoverer.gd";
inline constexpr const char *SINK_SCRIPT = "res://addons/gdUnit4/src/core/discovery/GdUnitTestDiscoverSink.gd";
inline constexpr const char *TEST_CASE_SCRIPT = "res://addons/gdUnit4/src/core/discovery/GdUnitTestCase.gd";
inline constexpr const char *EVENT_SCRIPT = "res://addons/gdUnit4/src/core/event/GdUnitEvent.gd";
inline constexpr const char *DISCOVER_START_SCRIPT = "res://addons/gdUnit4/src/core/event/GdUnitEventTestDiscoverStart.gd";
inline constexpr const char *DISCOVER_END_SCRIPT = "res://addons/gdUnit4/src/core/event/GdUnitEventTestDiscoverEnd.gd";
inline constexpr const char *SESSION_CLOSE_SCRIPT = "res://addons/gdUnit4/src/core/event/GdUnitSessionClose.gd";
// Editor-only UI, loaded dynamically: it does not compile on the (template)
// gdcov/CLI runner binaries.
inline constexpr const char *EDITOR_CONTROLS_SCRIPT = "res://addons/gdUnit4/src/ui/GdUnitScriptEditorControls.gd";
// gdUnit4's editor test runner scene.
inline constexpr const char *TEST_RUNNER_SCENE = "res://addons/gdUnit4/src/core/runners/GdUnitTestRunner.tscn";

// Engine meta: GdUnitSignals singleton and the TCP server port.
inline constexpr const char *SIGNALS_META = "GdUnitSignals";
inline constexpr const char *SERVER_PORT_META = "gdunit_server_port";
// Editor base control meta: the inspector main panel, and inside it the
// private tree member, its collect method and the tree context menu node.
inline constexpr const char *INSPECTOR_META = "GdUnit4Inspector";
inline constexpr const char *INSPECTOR_TREE_PROPERTY = "_tree";
inline constexpr const char *INSPECTOR_COLLECT_METHOD = "collect_test_cases";
inline constexpr const char *INSPECTOR_CONTEXT_MENU_NODE = "contextMenu";
// Meta of the inspector toolbar buttons naming the command they execute
// (GdUnitInspectorToolBar._init_button), and the id of the stop command
// (GdUnitCommandStopTestSession.ID).
inline constexpr const char *TOOLBAR_COMMAND_META = "GdUnitCommand";
inline constexpr const char *STOP_COMMAND_ID = "Stop Test Session";

// gdUnit4 project setting: the folder name its test suites live in
// (GdUnitSettings.TEST_LOOKUP_FOLDER), empty when suites sit next to the code.
inline constexpr const char *TEST_LOOKUP_FOLDER_SETTING = "gdunit4/settings/test/test_lookup_folder";
inline constexpr const char *DEFAULT_TEST_LOOKUP_FOLDER = "test";

// GdUnitEvent type ids of gdUnit4 v6, used until the installed GdUnitEvent
// script reports its own values.
inline constexpr int64_t DEFAULT_EVENT_TESTCASE_AFTER = 5;
inline constexpr int64_t DEFAULT_EVENT_SESSION_START = 8;
inline constexpr int64_t DEFAULT_EVENT_SESSION_CLOSE = 9;

} // namespace gdunit4
} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_GDUNIT4_CONTRACT_H
