extends GdUnitTestSuite
## Unit tests of the native [GdUnit4CoverageRunnerDownloader]'s pure/static
## helpers (src/editor/coverage_runner_downloader.*, "Setup
## Coverage Runner"). The actual HTTP download flow needs a live editor +
## network and is exercised manually per the manual test plan; these tests
## cover the deterministic manifest lookup and checksum logic without any
## network access.


func test_resolve_manifest_entry_match() -> void:
	var manifest := {
		"schema": 1,
		"gdcov": {
			"4.7-stable": {
				"windows-x86_64": {
					"asset": "gdcov-4.7-stable-windows-x86_64.exe",
					"url": "https://example.invalid/gdcov-4.7-stable-windows-x86_64.exe",
					"sha256": "abc123",
				},
			},
		},
	}
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry(manifest, "4.7-stable", "windows-x86_64")
	assert_bool(result["ok"]).is_true()
	assert_str(result["asset"]).is_equal("gdcov-4.7-stable-windows-x86_64.exe")
	assert_str(result["url"]).is_equal("https://example.invalid/gdcov-4.7-stable-windows-x86_64.exe")
	assert_str(result["sha256"]).is_equal("abc123")


func test_resolve_manifest_entry_unknown_godot_version() -> void:
	var manifest := { "gdcov": { "4.7-stable": { "windows-x86_64": { "asset": "a", "url": "u", "sha256": "s" } } } }
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry(manifest, "4.6-stable", "windows-x86_64")
	assert_bool(result["ok"]).is_false()
	assert_str(result["error"]).contains("4.6-stable")


func test_resolve_manifest_entry_unknown_platform() -> void:
	var manifest := { "gdcov": { "4.7-stable": { "windows-x86_64": { "asset": "a", "url": "u", "sha256": "s" } } } }
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry(manifest, "4.7-stable", "macos-x86_64")
	assert_bool(result["ok"]).is_false()
	assert_str(result["error"]).contains("macos-x86_64")


func test_resolve_manifest_entry_malformed_entry() -> void:
	var manifest := { "gdcov": { "4.7-stable": { "windows-x86_64": { "asset": "", "url": "", "sha256": "" } } } }
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry(manifest, "4.7-stable", "windows-x86_64")
	assert_bool(result["ok"]).is_false()


func test_resolve_manifest_entry_rejects_non_https_url() -> void:
	var manifest := { "gdcov": { "4.7-stable": { "windows-x86_64": {
		"asset": "a.zip", "url": "http://example.invalid/a.zip", "sha256": "s" } } } }
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry(manifest, "4.7-stable", "windows-x86_64")
	assert_bool(result["ok"]).is_false()
	assert_str(result["error"]).contains("non-https")


func test_resolve_manifest_entry_rejects_asset_names_leaving_the_install_dir(
		asset: String,
		_test_parameters := [["../evil.zip"], ["..\\evil.zip"], ["sub/a.zip"], ["C:a.zip"], [".."]]
) -> void:
	var manifest := { "gdcov": { "4.7-stable": { "windows-x86_64": {
		"asset": asset, "url": "https://example.invalid/a.zip", "sha256": "s" } } } }
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry(manifest, "4.7-stable", "windows-x86_64")
	assert_bool(result["ok"]).is_false()
	assert_str(result["error"]).contains("invalid asset name")


func test_resolve_manifest_entry_missing_gdcov_key() -> void:
	var result: Dictionary = GdUnit4CoverageRunnerDownloader.resolve_manifest_entry({}, "4.7-stable", "windows-x86_64")
	assert_bool(result["ok"]).is_false()


func test_verify_sha256_match() -> void:
	# echo -n "hello world" | sha256sum
	var bytes := "hello world".to_utf8_buffer()
	var expected := "b94d27b9934d3e08a52e52d7da7dabfac484efe37a5380ee9088f7ace2efcde9"
	assert_bool(GdUnit4CoverageRunnerDownloader.verify_sha256(bytes, expected)).is_true()
	# case-insensitive
	assert_bool(GdUnit4CoverageRunnerDownloader.verify_sha256(bytes, expected.to_upper())).is_true()


func test_verify_sha256_mismatch() -> void:
	var bytes := "hello world".to_utf8_buffer()
	assert_bool(GdUnit4CoverageRunnerDownloader.verify_sha256(bytes, "0".repeat(64))).is_false()


func test_verify_file_sha256() -> void:
	var path := "user://coverage_runner_downloader_test.bin"
	# Larger than one hash chunk (1 MiB), so the chunked read is exercised.
	var bytes := PackedByteArray()
	bytes.resize(1024 * 1024 + 17)
	for i in bytes.size():
		bytes[i] = i % 251
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.store_buffer(bytes)
	file.close()
	var context := HashingContext.new()
	context.start(HashingContext.HASH_SHA256)
	context.update(bytes)
	var expected := context.finish().hex_encode()

	assert_bool(GdUnit4CoverageRunnerDownloader.verify_file_sha256(path, expected)).is_true()
	assert_bool(GdUnit4CoverageRunnerDownloader.verify_file_sha256(path, "0".repeat(64))).is_false()
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))


func test_verify_file_sha256_missing_file() -> void:
	assert_bool(GdUnit4CoverageRunnerDownloader.verify_file_sha256("user://missing.bin", "0".repeat(64))).is_false()


func test_platform_arch_key_is_supported_on_ci_platforms() -> void:
	# Windows, Linux and macOS are the currently supported/tested platforms.
	# CI's macOS runners are Apple Silicon, so this always sees "macos-arm64"
	# there - never empty on a recognized platform.
	var key := GdUnit4CoverageRunnerDownloader.platform_arch_key()
	if OS.get_name() in ["Windows", "Linux", "macOS"]:
		assert_str(key).is_not_empty()
		assert_bool(key.begins_with("windows-") or key.begins_with("linux-") or key.begins_with("macos-")).is_true()


func test_godot_version_key_matches_running_engine() -> void:
	var version_info := Engine.get_version_info()
	var version := "%d.%d" % [version_info["major"], version_info["minor"]]
	if version_info["patch"] > 0:
		version += ".%d" % version_info["patch"]
	var expected := "%s-%s" % [version, version_info["status"]]
	assert_str(GdUnit4CoverageRunnerDownloader.godot_version_key()).is_equal(expected)


func test_select_manifest_version_exact_match() -> void:
	var manifest := { "gdcov": { "4.7.2-stable": {}, "4.8-rc1": {}, "4.8-rc2": {} } }
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.8-rc1")).is_equal("4.8-rc1")
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.7.2-stable")).is_equal("4.7.2-stable")


func test_select_manifest_version_takes_newest_stable_patch_of_same_minor() -> void:
	var manifest := { "gdcov": { "4.7.2-stable": {}, "4.7.10-stable": {}, "4.7-rc1": {}, "4.8-rc1": {} } }
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.7-stable")).is_equal("4.7.10-stable")
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.7.1-stable")).is_equal("4.7.10-stable")


func test_select_manifest_version_prefers_stable_over_release_candidate() -> void:
	var manifest := { "gdcov": { "4.8-rc2": {}, "4.8-stable": {} } }
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.8-rc1")).is_equal("4.8-stable")


func test_select_manifest_version_falls_back_to_newest_release_candidate() -> void:
	var manifest := { "gdcov": { "4.7.2-stable": {}, "4.8-rc1": {}, "4.8-rc10": {}, "4.8-rc2": {} } }
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.8-beta5")).is_equal("4.8-rc10")


func test_select_manifest_version_unknown_minor() -> void:
	var manifest := { "gdcov": { "4.7.2-stable": {}, "4.8-rc1": {}, "4.17-stable": {} } }
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.9-rc1")).is_empty()
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version(manifest, "4.1-stable")).is_empty()
	assert_str(GdUnit4CoverageRunnerDownloader.select_manifest_version({}, "4.7-stable")).is_empty()
