// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_runner_downloader.h"

#include "coverage_settings.h"
#include "gdcov_runner_setting.h"
#include "godot_version.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/hashing_context.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

namespace {

#if defined(_WIN32)
constexpr const char *PLATFORM_ARCH = "windows-x86_64";
constexpr const char *GDCOV_EXTENSION = ".exe";
#elif defined(__linux__)
constexpr const char *PLATFORM_ARCH = "linux-x86_64";
constexpr const char *GDCOV_EXTENSION = "";
#elif defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
constexpr const char *PLATFORM_ARCH = "macos-arm64";
constexpr const char *GDCOV_EXTENSION = "";
#elif defined(__APPLE__)
constexpr const char *PLATFORM_ARCH = "macos-x86_64";
constexpr const char *GDCOV_EXTENSION = "";
#else
constexpr const char *PLATFORM_ARCH = "";
constexpr const char *GDCOV_EXTENSION = "";
#endif

// Matches the entry names build-coverage-runner.yml zips the notices under.
// Installed alongside the binary with a "godot-" prefix so
// they read as "this is Godot's notice, not the plugin's".
constexpr const char *LICENSE_ENTRY = "LICENSE.txt";
constexpr const char *LICENSE_INSTALLED_NAME = "godot-LICENSE.txt";
constexpr const char *COPYRIGHT_ENTRY = "COPYRIGHT.txt";
constexpr const char *COPYRIGHT_INSTALLED_NAME = "godot-COPYRIGHT.txt";

constexpr int64_t HASH_CHUNK_SIZE = 1024 * 1024;

// The manifest is a few hundred bytes: a request that takes longer hangs.
constexpr double MANIFEST_TIMEOUT_SEC = 30.0;
// The asset download has no total timeout (slow connections are fine), only
// a stall timeout: no new bytes for this long cancels it.
constexpr double DOWNLOAD_STALL_TIMEOUT_SEC = 60.0;

bool matches_hex(const godot::PackedByteArray &p_digest, const godot::String &p_expected_hex) {
	return p_digest.hex_encode().nocasecmp_to(p_expected_hex.strip_edges()) == 0;
}

} // namespace

void GdUnit4CoverageRunnerDownloader::_ready() {
	http = memnew(godot::HTTPRequest);
	add_child(http);
	http->connect("request_completed", godot::Callable(this, "_on_request_completed"));
	set_process(false);
}

void GdUnit4CoverageRunnerDownloader::_process(double p_delta) {
	if (state != State::DOWNLOADING_ASSET) {
		set_process(false);
		return;
	}
	const int64_t downloaded = http->get_downloaded_bytes();
	if (downloaded != stall_bytes) {
		stall_bytes = downloaded;
		stall_time_sec = 0.0;
	} else {
		stall_time_sec += p_delta;
		if (stall_time_sec >= DOWNLOAD_STALL_TIMEOUT_SEC) {
			http->cancel_request();
			fail(godot::vformat("gdUnit4 Coverage: the gdcov download from '%s' stalled (no data for %d s), cancelled.", current_url,
					int64_t(DOWNLOAD_STALL_TIMEOUT_SEC)));
			return;
		}
	}
	emit_signal("setup_progress", downloaded, int64_t(http->get_body_size()));
}

godot::String GdUnit4CoverageRunnerDownloader::platform_arch_key() {
	return PLATFORM_ARCH;
}

godot::String GdUnit4CoverageRunnerDownloader::godot_version_key() {
	const godot::Dictionary version_info = godot::Engine::get_singleton()->get_version_info();
	const int64_t patch = version_info.get("patch", 0);
	const godot::String version = patch > 0 ? godot::vformat("%s.%d", godot_minor_version(), patch) : godot_minor_version();
	return version + godot::String("-") + godot::String(version_info.get("status", "stable"));
}

namespace {

// "4.7.2-stable" -> "4.7"
godot::String version_minor(const godot::String &p_version) {
	const godot::PackedStringArray numbers = p_version.get_slice("-", 0).split(".");
	return numbers.size() >= 2 ? numbers[0] + godot::String(".") + numbers[1] : godot::String();
}

} // namespace

godot::String GdUnit4CoverageRunnerDownloader::select_manifest_version(const godot::Dictionary &p_manifest, const godot::String &p_godot_version) {
	const godot::Dictionary gdcov = p_manifest.get("gdcov", godot::Dictionary());
	if (gdcov.has(p_godot_version)) {
		return p_godot_version;
	}
	const godot::String minor = version_minor(p_godot_version);
	godot::String newest_stable;
	godot::String newest_candidate;
	const godot::Array versions = gdcov.keys();
	for (int64_t i = 0; i < versions.size(); i++) {
		const godot::String version = versions[i];
		if (minor.is_empty() || version_minor(version) != minor) {
			continue;
		}
		godot::String &newest = version.ends_with("-stable") ? newest_stable : newest_candidate;
		if (newest.is_empty() || version.naturalnocasecmp_to(newest) > 0) {
			newest = version;
		}
	}
	return newest_stable.is_empty() ? newest_candidate : newest_stable;
}

godot::Dictionary GdUnit4CoverageRunnerDownloader::resolve_manifest_entry(const godot::Dictionary &p_manifest,
		const godot::String &p_godot_version, const godot::String &p_platform_arch) {
	godot::Dictionary result;
	const godot::Dictionary gdcov = p_manifest.get("gdcov", godot::Dictionary());
	if (!gdcov.has(p_godot_version)) {
		result["ok"] = false;
		result["error"] = godot::vformat("no gdcov build published for Godot %s.", p_godot_version);
		return result;
	}
	const godot::Dictionary by_platform = gdcov[p_godot_version];
	if (!by_platform.has(p_platform_arch)) {
		result["ok"] = false;
		result["error"] = godot::vformat("no gdcov build published for Godot %s on %s.", p_godot_version, p_platform_arch);
		return result;
	}
	const godot::Dictionary entry = by_platform[p_platform_arch];
	const godot::String url = entry.get("url", godot::String());
	const godot::String sha256 = entry.get("sha256", godot::String());
	const godot::String asset = entry.get("asset", godot::String());
	if (url.is_empty() || sha256.is_empty() || asset.is_empty()) {
		result["ok"] = false;
		result["error"] = godot::vformat("manifest entry for Godot %s on %s is malformed (missing url/sha256/asset).", p_godot_version, p_platform_arch);
		return result;
	}
	// The asset name becomes a file name in the install directory.
	if (!asset.is_valid_filename() || asset.begins_with(".")) {
		result["ok"] = false;
		result["error"] = godot::vformat("manifest entry for Godot %s on %s has an invalid asset name '%s'.", p_godot_version, p_platform_arch, asset);
		return result;
	}
	if (!url.begins_with("https://")) {
		result["ok"] = false;
		result["error"] = godot::vformat("manifest entry for Godot %s on %s has a non-https url '%s'.", p_godot_version, p_platform_arch, url);
		return result;
	}
	result["ok"] = true;
	result["url"] = url;
	result["sha256"] = sha256;
	result["asset"] = asset;
	return result;
}

bool GdUnit4CoverageRunnerDownloader::verify_sha256(const godot::PackedByteArray &p_bytes, const godot::String &p_expected_hex) {
	godot::Ref<godot::HashingContext> context;
	context.instantiate();
	context->start(godot::HashingContext::HASH_SHA256);
	context->update(p_bytes);
	return matches_hex(context->finish(), p_expected_hex);
}

bool GdUnit4CoverageRunnerDownloader::verify_file_sha256(const godot::String &p_path, const godot::String &p_expected_hex) {
	const godot::Ref<godot::FileAccess> file = godot::FileAccess::open(p_path, godot::FileAccess::READ);
	if (file.is_null()) {
		return false;
	}
	godot::Ref<godot::HashingContext> context;
	context.instantiate();
	context->start(godot::HashingContext::HASH_SHA256);
	while (file->get_position() < file->get_length()) {
		const godot::PackedByteArray chunk = file->get_buffer(HASH_CHUNK_SIZE);
		if (chunk.is_empty()) {
			return false;
		}
		context->update(chunk);
	}
	return matches_hex(context->finish(), p_expected_hex);
}

void GdUnit4CoverageRunnerDownloader::start() {
	if (http == nullptr) {
		report(MESSAGE_ERROR, "gdUnit4 Coverage: the runner downloader is not ready yet (not inside the scene tree).");
		return;
	}
	if (state != State::IDLE) {
		report(MESSAGE_WARNING, "gdUnit4 Coverage: a runner download is already in progress.");
		return;
	}
	const godot::String platform_arch = platform_arch_key();
	if (platform_arch.is_empty()) {
		report(MESSAGE_ERROR, "gdUnit4 Coverage: no automatic gdcov download for this platform yet - set 'Editor Settings > Gdunit4 Coverage > Runner > Gdcov Path' manually.");
		return;
	}
	const godot::String manifest_url = GdcovRunnerSetting::get_manifest_url();
	if (!manifest_url.begins_with("https://")) {
		report(MESSAGE_ERROR, godot::vformat("gdUnit4 Coverage: 'Editor Settings > Gdunit4 Coverage > Runner > Manifest Url' must be an https:// url, not '%s'.", manifest_url));
		return;
	}
	state = State::FETCHING_MANIFEST;
	current_url = manifest_url;
	http->set_download_file(godot::String());
	http->set_timeout(MANIFEST_TIMEOUT_SEC);
	const godot::Error result = http->request(manifest_url);
	if (result != godot::OK) {
		fail(godot::vformat("gdUnit4 Coverage: could not start the manifest request for '%s' (error %d).", manifest_url, result));
	}
}

void GdUnit4CoverageRunnerDownloader::_on_request_completed(int64_t p_result, int64_t p_response_code, const godot::PackedStringArray & /*p_headers*/, const godot::PackedByteArray &p_body) {
	if (state == State::IDLE) {
		return;
	}
	if (p_result != godot::HTTPRequest::RESULT_SUCCESS) {
		fail(godot::vformat("gdUnit4 Coverage: request to '%s' failed (HTTPRequest result %d).", current_url, p_result));
		return;
	}
	if (p_response_code < 200 || p_response_code >= 300) {
		fail(godot::vformat("gdUnit4 Coverage: request to '%s' failed (HTTP %d).", current_url, p_response_code));
		return;
	}
	if (state == State::FETCHING_MANIFEST) {
		handle_manifest_response(p_body);
	} else {
		handle_asset_response();
	}
}

void GdUnit4CoverageRunnerDownloader::handle_manifest_response(const godot::PackedByteArray &p_body) {
	const godot::Variant parsed = godot::JSON::parse_string(p_body.get_string_from_utf8());
	if (parsed.get_type() != godot::Variant::DICTIONARY) {
		fail("gdUnit4 Coverage: manifest.json is not valid JSON.");
		return;
	}
	const godot::String engine_version = godot_version_key();
	const godot::String gdcov_version = select_manifest_version(parsed, engine_version);
	if (gdcov_version.is_empty()) {
		fail(godot::vformat("gdUnit4 Coverage: no gdcov build published for Godot %s.", engine_version));
		return;
	}
	if (gdcov_version != engine_version) {
		report(MESSAGE_INFO, godot::vformat("gdUnit4 Coverage: no gdcov build for Godot %s, using the %s build of the same minor.", engine_version, gdcov_version));
	}
	const godot::Dictionary entry = resolve_manifest_entry(parsed, gdcov_version, platform_arch_key());
	if (!bool(entry.get("ok", false))) {
		fail(godot::vformat("gdUnit4 Coverage: %s", godot::String(entry.get("error", "manifest lookup failed."))));
		return;
	}
	expected_sha256 = entry["sha256"];
	asset_name = entry["asset"];

	bin_dir = GdcovRunnerSetting::install_dir();
	if (bin_dir.is_empty() || godot::DirAccess::make_dir_recursive_absolute(bin_dir) != godot::OK) {
		fail(godot::vformat("gdUnit4 Coverage: could not create the install directory '%s'.", bin_dir));
		return;
	}
	// Matches the entry name build-coverage-runner.yml stages inside the zip -
	// GdUnit4CoverageRunner verifies gdcov by this filename alone.
	final_path = bin_dir + "gdcov-" + gdcov_version + godot::String(GDCOV_EXTENSION);
	download_tmp_path = bin_dir + asset_name + godot::String(".download");

	state = State::DOWNLOADING_ASSET;
	current_url = entry["url"];
	http->set_download_file(download_tmp_path);
	http->set_timeout(0.0);
	stall_bytes = -1;
	stall_time_sec = 0.0;
	const godot::Error result = http->request(current_url);
	if (result != godot::OK) {
		fail(godot::vformat("gdUnit4 Coverage: could not start the gdcov download from '%s' (error %d).", current_url, result));
		return;
	}
	set_process(true);
}

bool GdUnit4CoverageRunnerDownloader::extract_zip_entry(const godot::Ref<godot::ZIPReader> &p_zip, const godot::String &p_entry_name, const godot::String &p_dest_path) {
	if (!p_zip->file_exists(p_entry_name)) {
		return false;
	}
	const godot::PackedByteArray bytes = p_zip->read_file(p_entry_name);
	godot::Ref<godot::FileAccess> file = godot::FileAccess::open(p_dest_path, godot::FileAccess::WRITE);
	if (file.is_null()) {
		return false;
	}
	const bool stored = file->store_buffer(bytes);
	file->close();
	return stored;
}

void GdUnit4CoverageRunnerDownloader::handle_asset_response() {
	http->set_download_file(godot::String());
	if (!godot::FileAccess::file_exists(download_tmp_path) || godot::FileAccess::get_size(download_tmp_path) == 0) {
		fail(godot::vformat("gdUnit4 Coverage: downloaded gdcov file '%s' is missing or empty.", download_tmp_path));
		return;
	}
	if (!verify_file_sha256(download_tmp_path, expected_sha256)) {
		godot::DirAccess::remove_absolute(download_tmp_path);
		fail(godot::vformat("gdUnit4 Coverage: sha256 mismatch for '%s' - download corrupted or tampered with, removed.", asset_name));
		return;
	}

	godot::Ref<godot::ZIPReader> zip;
	zip.instantiate();
	if (zip->open(download_tmp_path) != godot::OK) {
		godot::DirAccess::remove_absolute(download_tmp_path);
		fail(godot::vformat("gdUnit4 Coverage: could not open '%s' as a zip archive.", asset_name));
		return;
	}
	// Extracted next to the target first: a failed write must not destroy a
	// working runner from an earlier setup.
	const godot::String gdcov_entry_name = final_path.get_file();
	const godot::String partial_path = final_path + ".partial";
	if (!extract_zip_entry(zip, gdcov_entry_name, partial_path)) {
		zip->close();
		godot::DirAccess::remove_absolute(partial_path);
		fail(godot::vformat("gdUnit4 Coverage: '%s' in '%s' is missing or could not be written to '%s'.", gdcov_entry_name, asset_name, partial_path));
		return;
	}
	if (godot::FileAccess::file_exists(final_path) && godot::DirAccess::remove_absolute(final_path) != godot::OK) {
		zip->close();
		godot::DirAccess::remove_absolute(partial_path);
		fail(godot::vformat("gdUnit4 Coverage: could not replace '%s' - is a gdcov run still active?", final_path));
		return;
	}
	if (godot::DirAccess::rename_absolute(partial_path, final_path) != godot::OK) {
		zip->close();
		godot::DirAccess::remove_absolute(partial_path);
		fail(godot::vformat("gdUnit4 Coverage: could not move the runner to '%s'.", final_path));
		return;
	}
#if !defined(_WIN32)
	const godot::Error permission_error = godot::FileAccess::set_unix_permissions(final_path,
			godot::FileAccess::UNIX_READ_OWNER | godot::FileAccess::UNIX_WRITE_OWNER | godot::FileAccess::UNIX_EXECUTE_OWNER |
					godot::FileAccess::UNIX_READ_GROUP | godot::FileAccess::UNIX_EXECUTE_GROUP |
					godot::FileAccess::UNIX_READ_OTHER | godot::FileAccess::UNIX_EXECUTE_OTHER);
	if (permission_error != godot::OK) {
		zip->close();
		fail(godot::vformat("gdUnit4 Coverage: could not make '%s' executable: %s", final_path, godot::UtilityFunctions::error_string(permission_error)));
		return;
	}
#endif

	// Godot's MIT license requires its copyright + permission notice to
	// accompany copies of the engine - gdcov is a compiled substantial
	// portion of it. Best-effort: the binary above is already
	// installed and usable, so an older zip (missing these
	// entries) or a write failure here just warns rather than failing setup.
	if (!extract_zip_entry(zip, LICENSE_ENTRY, bin_dir + godot::String(LICENSE_INSTALLED_NAME))) {
		report(MESSAGE_WARNING, godot::vformat("gdUnit4 Coverage: '%s' not found in '%s', skipped.", LICENSE_ENTRY, asset_name));
	}
	if (!extract_zip_entry(zip, COPYRIGHT_ENTRY, bin_dir + godot::String(COPYRIGHT_INSTALLED_NAME))) {
		report(MESSAGE_WARNING, godot::vformat("gdUnit4 Coverage: '%s' not found in '%s', skipped.", COPYRIGHT_ENTRY, asset_name));
	}
	zip->close();
	godot::DirAccess::remove_absolute(download_tmp_path);

	GdcovRunnerSetting::set_path(final_path);

	state = State::IDLE;
	report(MESSAGE_INFO, godot::vformat("gdUnit4 Coverage: installed %s to '%s'.", asset_name, final_path));
	report(MESSAGE_INFO, godot::vformat("gdUnit4 Coverage: %s", SECURITY_SOFTWARE_HINT));
	emit_signal("setup_finished", true);
}

void GdUnit4CoverageRunnerDownloader::fail(const godot::String &p_message) {
	http->set_download_file(godot::String());
	if (!download_tmp_path.is_empty() && godot::FileAccess::file_exists(download_tmp_path)) {
		godot::DirAccess::remove_absolute(download_tmp_path);
	}
	state = State::IDLE;
	report(MESSAGE_ERROR, p_message);
	emit_signal("setup_finished", false);
}

void GdUnit4CoverageRunnerDownloader::report(MessageSeverity p_severity, const godot::String &p_message) {
	// With a listener attached, GdUnit4CoverageCommands::show_toast logs the
	// message - logging here as well would duplicate every line.
	if (get_signal_connection_list("setup_message").is_empty()) {
		if (p_severity == MESSAGE_ERROR) {
			godot::UtilityFunctions::push_error(p_message);
		} else if (p_severity == MESSAGE_WARNING) {
			godot::UtilityFunctions::push_warning(p_message);
		} else {
			godot::UtilityFunctions::print(p_message);
		}
		return;
	}
	emit_signal("setup_message", p_severity, p_message);
}

void GdUnit4CoverageRunnerDownloader::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("start"), &GdUnit4CoverageRunnerDownloader::start);
	godot::ClassDB::bind_method(godot::D_METHOD("is_busy"), &GdUnit4CoverageRunnerDownloader::is_busy);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunnerDownloader", godot::D_METHOD("platform_arch_key"), &GdUnit4CoverageRunnerDownloader::platform_arch_key);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunnerDownloader", godot::D_METHOD("godot_version_key"), &GdUnit4CoverageRunnerDownloader::godot_version_key);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunnerDownloader", godot::D_METHOD("select_manifest_version", "manifest", "godot_version"), &GdUnit4CoverageRunnerDownloader::select_manifest_version);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunnerDownloader", godot::D_METHOD("resolve_manifest_entry", "manifest", "godot_version", "platform_arch"), &GdUnit4CoverageRunnerDownloader::resolve_manifest_entry);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunnerDownloader", godot::D_METHOD("verify_sha256", "bytes", "expected_hex"), &GdUnit4CoverageRunnerDownloader::verify_sha256);
	godot::ClassDB::bind_static_method("GdUnit4CoverageRunnerDownloader", godot::D_METHOD("verify_file_sha256", "path", "expected_hex"), &GdUnit4CoverageRunnerDownloader::verify_file_sha256);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_request_completed", "result", "response_code", "headers", "body"), &GdUnit4CoverageRunnerDownloader::_on_request_completed);
	// Severity is a MessageSeverity.
	ADD_SIGNAL(godot::MethodInfo("setup_message",
			godot::PropertyInfo(godot::Variant::INT, "severity"),
			godot::PropertyInfo(godot::Variant::STRING, "message")));
	ADD_SIGNAL(godot::MethodInfo("setup_progress",
			godot::PropertyInfo(godot::Variant::INT, "downloaded"),
			godot::PropertyInfo(godot::Variant::INT, "total")));
	ADD_SIGNAL(godot::MethodInfo("setup_finished",
			godot::PropertyInfo(godot::Variant::BOOL, "success")));
}

} // namespace gdunit4_coverage
