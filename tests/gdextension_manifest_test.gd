extends GdUnitTestSuite
## Tests of the extension's .gdextension manifest.

const MANIFEST := "res://addons/gdunit4_coverage/gdunit4_coverage.gdextension"


func test_extension_is_not_reloadable() -> void:
	var manifest := ConfigFile.new()
	assert_int(manifest.load(MANIFEST)).is_equal(OK)

	assert_bool(manifest.get_value("configuration", "reloadable", false)).is_false()
