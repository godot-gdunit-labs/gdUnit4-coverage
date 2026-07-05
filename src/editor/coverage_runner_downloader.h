// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// "Setup Coverage Runner" download command: fetches manifest.json
// (the settings::MANIFEST_URL editor setting), resolves the entry matching this editor's Godot
// minor and the current platform/arch, downloads the matching gdcov asset -
// a zip containing the binary plus Godot's LICENSE.txt/COPYRIGHT.txt (MIT
// requires those to accompany copies of Godot Engine, which
// gdcov is a compiled substantial portion of) - verifies the zip's sha256
// against the manifest and extracts all three into the editor's data directory
// (GdcovRunnerSetting::install_dir(), shared by all projects), pointing the
// gdcov editor setting at the installed binary. Nothing lands in the project.
//
// The manifest host is the gdUnit4-coverage GitHub releases - public
// release assets download with a plain URL, no auth,
// so there is no token/credential involved anywhere in this flow. The sha256
// in the manifest guards against corrupted downloads; it comes from the same
// release as the asset, so it does not prove who published the asset - the
// HTTPS connection to the release host (TLS-verified by HTTPRequest) is the
// trust anchor, and asset URLs other than https:// are rejected.

#ifndef GDUNIT4_COVERAGE_COVERAGE_RUNNER_DOWNLOADER_H
#define GDUNIT4_COVERAGE_COVERAGE_RUNNER_DOWNLOADER_H

#include "message_severity.h"

#include <godot_cpp/classes/http_request.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/zip_reader.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

namespace gdunit4_coverage {

/// Downloads and installs the gdcov runner binary matching this editor's
/// Godot minor. Reports progress/problems via the "setup_message" signal
/// (severity: MessageSeverity, message), download byte progress
/// via "setup_progress" (downloaded, total - total is -1 while unknown, e.g.
/// before the response headers arrive) and completion via "setup_finished"
/// (success).
class GdUnit4CoverageRunnerDownloader : public godot::Node {
	GDCLASS(GdUnit4CoverageRunnerDownloader, godot::Node)

public:
	/// docs/TROUBLESHOOTING.md "Coverage Window Opens, Then Hangs Forever" -
	/// antivirus/HIPS software commonly sandboxes or blocks
	/// an unrecognized gdcov binary on its first run, which looks like a hang
	/// with no error message.
	static constexpr const char *SECURITY_SOFTWARE_HINT_URL =
			"https://github.com/godot-gdunit-labs/gdUnit4-coverage/blob/main/docs/TROUBLESHOOTING.md"
			"#coverage-window-opens-then-hangs-forever";
	/// Plain-text version of the hint (console/Output panel log line) - the
	/// setup prompt UI builds its own BBCode-linked variant instead of using
	/// this verbatim, since a raw URL isn't clickable there.
	static constexpr const char *SECURITY_SOFTWARE_HINT =
			"Note: on first run, antivirus/security software may flag or block gdcov - see "
			"https://github.com/godot-gdunit-labs/gdUnit4-coverage/blob/main/docs/TROUBLESHOOTING.md"
			"#coverage-window-opens-then-hangs-forever if that happens.";

	/// Starts the fetch/download/install flow. No-op (with a warning) while
	/// already busy.
	void start();
	bool is_busy() const { return state != State::IDLE; }

	/// "<platform>-<arch>" key matching scripts/build_gdcov_manifest.py's
	/// manifest keys, e.g. "windows-x86_64", "macos-arm64" or "macos-x86_64".
	/// Never empty on a recognized platform - a platform without a published
	/// build surfaces as a clear "no build for this platform" error from
	/// resolve_manifest_entry() instead.
	static godot::String platform_arch_key();
	/// Version of the running engine in Godot's release naming, e.g.
	/// "4.7-stable", "4.7.2-stable" or "4.8-rc1", matching the
	/// gdcov-<version> release tags.
	static godot::String godot_version_key();
	/// The manifest version to install for p_godot_version: the exact key,
	/// else the newest stable build of the same minor, else the newest release
	/// candidate of that minor (gdcov must match the Godot minor only, see
	/// GdUnit4CoverageRunner::is_gdcov_version_compatible). Empty when the
	/// minor has no build at all.
	static godot::String select_manifest_version(const godot::Dictionary &p_manifest, const godot::String &p_godot_version);
	/// Looks up p_godot_version/p_platform_arch in a parsed manifest.json
	/// Dictionary. Returns {"ok": true, "asset", "url", "sha256"} on a match,
	/// or {"ok": false, "error": <message>} otherwise - also for an asset url
	/// that is not https://. Pure/static so it is unit-testable without any
	/// network access.
	static godot::Dictionary resolve_manifest_entry(const godot::Dictionary &p_manifest,
			const godot::String &p_godot_version, const godot::String &p_platform_arch);
	/// True when the SHA-256 of p_bytes matches p_expected_hex
	/// (case-insensitive hex). Pure/static so it is unit-testable.
	static bool verify_sha256(const godot::PackedByteArray &p_bytes, const godot::String &p_expected_hex);
	/// True when the SHA-256 of the file at p_path matches p_expected_hex.
	/// Reads the file in chunks, so a large download is never held in memory.
	static bool verify_file_sha256(const godot::String &p_path, const godot::String &p_expected_hex);

	void _on_request_completed(int64_t p_result, int64_t p_response_code, const godot::PackedStringArray &p_headers, const godot::PackedByteArray &p_body);

	void _ready() override;
	/// Polls HTTPRequest's byte counters while an asset download is in
	/// flight and emits "setup_progress" - HTTPRequest has no progress
	/// signal of its own. Cancels a download that received nothing for
	/// DOWNLOAD_STALL_TIMEOUT_SEC.
	void _process(double p_delta) override;

protected:
	static void _bind_methods();

private:
	enum class State {
		IDLE,
		FETCHING_MANIFEST,
		DOWNLOADING_ASSET,
	};

	void report(MessageSeverity p_severity, const godot::String &p_message);
	/// Reports an error and resets back to IDLE.
	void fail(const godot::String &p_message);
	void handle_manifest_response(const godot::PackedByteArray &p_body);
	/// Verifies the downloaded zip's sha256, extracts the gdcov binary
	/// (fatal if missing/unwritable) and Godot's LICENSE.txt/COPYRIGHT.txt
	/// (best-effort, an older zip without them or a write
	/// failure just logs a warning rather than failing setup) into bin_dir.
	void handle_asset_response();
	/// Extracts p_entry_name from p_zip to p_dest_path. Returns false (with
	/// no message of its own) on a missing entry or write failure - the
	/// caller decides whether that is fatal.
	bool extract_zip_entry(const godot::Ref<godot::ZIPReader> &p_zip, const godot::String &p_entry_name, const godot::String &p_dest_path);

	godot::HTTPRequest *http = nullptr;
	State state = State::IDLE;
	godot::String expected_sha256;
	godot::String asset_name;
	godot::String download_tmp_path;
	godot::String final_path;
	/// GdcovRunnerSetting::install_dir() - set once the manifest resolves,
	/// reused as the extraction target for the whole zip (binary + license
	/// notices).
	godot::String bin_dir;
	/// URL of the in-flight request, kept only so failure messages can name
	/// exactly what 404'd/timed out - a bare "HTTP 404" is not diagnosable.
	godot::String current_url;
	/// Stall detection of the asset download: the byte count last seen and
	/// how long it has not changed.
	int64_t stall_bytes = -1;
	double stall_time_sec = 0.0;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_RUNNER_DOWNLOADER_H
