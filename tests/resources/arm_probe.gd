extends SceneTree
## Started by tests/coverage_runner_test.gd in a gdcov process of its own:
## prints whether coverage is armed, how many lines of this script were
## recorded (all of them run before any gdUnit4 session exists) and what the
## session hook startup reports.


func _init() -> void:
	var coverage := Engine.get_singleton("GdUnit4Coverage")
	var armed: bool = coverage.call("is_armed")
	var hits := GdUnit4CoverageTestSupport.get_recorded_line_hits("res://tests/resources/arm_probe.gd")
	var hook: Dictionary = coverage.call("hook_startup")
	print("ARM_PROBE ", JSON.stringify({ "armed": armed, "hits": hits.size(), "hook_active": hook["active"], "hook_message": hook["message"] }))
	quit(0)
