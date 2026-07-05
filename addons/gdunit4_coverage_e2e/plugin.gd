@tool
extends EditorPlugin
## Editor plugin entry point of the gdUnit4-Coverage end-to-end test harness.
##
## Inert during normal editor sessions: only when the environment variable
## GDUNIT4_COVERAGE_E2E is set to "1" (done by rune2e.cmd) it adds the E2E
## driver node, which executes the "Run Inspector Tests with Coverage" command
## against the real editor and quits it with the test result as exit code.
##
## An env-gated plugin is the only scriptable editor entry point: Godot's
## --script option requires a MainLoop subclass even in --editor mode, so an
## EditorScript cannot be started from the command line (main/main.cpp).

const E2E_ENV_FLAG := "GDUNIT4_COVERAGE_E2E"
# The driver lives inside this plugin (NOT under tests/): gdUnit4's test
# scanner loads every script in the test lookup folder, and this editor-only
# script does not compile on the gdcov template runner - it would abort the
# whole test discovery there.
const CoverageE2EDriver := preload("res://addons/gdunit4_coverage_e2e/coverage_e2e_driver.gd")


func _enter_tree() -> void:
	# Deferred so the gdUnit4 and coverage plugins finish their setup first
	# (the driver additionally polls for their late, deferred registrations).
	if OS.get_environment(E2E_ENV_FLAG) == "1":
		_start_driver.call_deferred(CoverageE2EDriver, "gdUnit4 Coverage E2E")


func _start_driver(driver_script: Script, label: String) -> void:
	print("%s: driver started." % label)
	EditorInterface.get_base_control().add_child(driver_script.new())
