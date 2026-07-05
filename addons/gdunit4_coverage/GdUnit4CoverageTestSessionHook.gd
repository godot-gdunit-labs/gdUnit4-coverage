extends GdUnitTestSessionHook
## gdUnit4 test session hook of gdUnit4-Coverage.
##
## Thin GDScript shim - gdUnit4 requires session hooks to be GDScript classes
## inheriting GdUnitTestSessionHook, the implementation lives in the native
## extension singleton (hook_startup/hook_shutdown are not part of the public
## GdUnit4CoverageApi).
##
## startup: does nothing unless a coverage command started the run (user
## argument '-- --gdunit4-coverage'), so plain and debug test runs execute no
## coverage code - also where the native extension is not available. In a
## coverage run it reports the in-process line tracking, which requires the
## gdcov coverage runner launched with -d.
##
## shutdown: collects the recorded hits from the runner, disarms tracking and
## exports the LCOV report.

## User argument of the coverage commands (settings::COVERAGE_RUN_ARGUMENT).
const COVERAGE_RUN_ARGUMENT := "--gdunit4-coverage"


func _init() -> void:
	super("GdUnit4CoverageHook", "Collects code coverage during the test session and exports an LCOV report.")


func startup(session: GdUnitTestSession) -> GdUnitResult:
	if not OS.get_cmdline_user_args().has(COVERAGE_RUN_ARGUMENT):
		return GdUnitResult.success()
	var coverage := _coverage()
	if coverage == null:
		return GdUnitResult.error("gdUnit4 Coverage: native extension 'GdUnit4Coverage' is not loaded.")

	# Returns at once with an empty message unless coverage commands started the run.
	var result: Dictionary = coverage.call("hook_startup")
	if not str(result["message"]).is_empty():
		session.send_message(str(result["message"]))
	return GdUnitResult.success()


func shutdown(session: GdUnitTestSession) -> GdUnitResult:
	var coverage := _coverage()
	if coverage == null or not coverage.call("is_armed"):
		return GdUnitResult.success()

	var result: Dictionary = coverage.call("hook_shutdown")
	if not result["success"]:
		return GdUnitResult.error("gdUnit4 Coverage: %s" % result["error"])
	session.send_message(str(result["message"]))
	return GdUnitResult.success()


func _coverage() -> Object:
	return GdUnit4CoverageApi._instance()
