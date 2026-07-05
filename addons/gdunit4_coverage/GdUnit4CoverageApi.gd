class_name GdUnit4CoverageApi
extends RefCounted
## Public GDScript API of the gdUnit4-Coverage GDExtension.
##
## All calls are forwarded to the native GdUnit4Coverage engine singleton
## provided by the C++ GDExtension. When the extension is not loaded, all
## methods are safe no-ops and is_available() returns false.
##
## This is a stateless static-style API - call it as
## GdUnit4CoverageApi.get_summary(), never instantiate it.

const SINGLETON_NAME := &"GdUnit4Coverage"


## Returns true if the native coverage extension is loaded.
static func is_available() -> bool:
	return Engine.has_singleton(SINGLETON_NAME)


## Returns the version of the native coverage extension, or an empty string when unavailable.
static func get_version() -> String:
	var instance := _instance()
	return instance.call("get_version") if instance else ""


## Clears all collected coverage data.
static func reset() -> void:
	var instance := _instance()
	if instance:
		instance.call("reset")


## Returns the coverage summary containing lines_found, lines_hit,
## coverage_percent and per-script details under scripts.
## Coverage data exists only in the process of a coverage run: called there
## (e.g. from a test suite) it includes the lines executed so far, in any
## other process it reports nothing measured.
## Empty when the extension is unavailable.
static func get_summary() -> Dictionary:
	var instance := _instance()
	return instance.call("get_summary") if instance else {}


## Returns the per-line coverage of a single script as a mapping of line
## number to execution count. Empty when unknown or unavailable.
static func get_script_coverage(script_path: String) -> Dictionary:
	var instance := _instance()
	return instance.call("get_script_coverage", script_path) if instance else {}


## Exports the collected coverage data as an LCOV tracefile.
##
## path: the target file path, supports res:// and user://.
## Returns OK on success.
static func export_lcov(path: String) -> Error:
	var instance := _instance()
	return instance.call("export_lcov", path) if instance else ERR_UNAVAILABLE


## Merges the collected data of a partial run into the LCOV tracefile at the
## given path. Scripts hit this session merge line by line: each line keeps
## the higher hit count of both runs, and a branch arm taken earlier stays
## taken. Untouched scripts keep the file's existing record verbatim. A script
## whose executable lines changed since the file's record is measured from
## scratch. A missing file behaves like export_lcov().
##
## path: the tracefile path, supports res:// and user://.
## Returns OK on success.
static func export_lcov_merged(path: String) -> Error:
	var instance := _instance()
	return instance.call("export_lcov_merged", path) if instance else ERR_UNAVAILABLE


## Loads an LCOV tracefile back into per-file coverage keyed by res:// script
## path. Each entry contains "lines" (line number to execution count),
## "functions" (name to {"line", "calls"}) and "branches" (branch line to an
## array of per-arm taken counts).
##
## path: the tracefile path, supports res:// and user://.
## Returns the parsed report, empty when unreadable or the extension is unavailable.
static func load_lcov(path: String) -> Dictionary:
	var instance := _instance()
	return instance.call("load_lcov", path) if instance else {}


static func _instance() -> Object:
	return Engine.get_singleton(SINGLETON_NAME) if Engine.has_singleton(SINGLETON_NAME) else null
