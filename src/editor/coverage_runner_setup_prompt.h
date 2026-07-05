// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Startup prompt for the gdcov runner download: when
// the editor plugin activates and no gdcov binary is configured/present, it
// pops this dialog instead of silently failing the first time a coverage run
// is attempted. Confirming reuses GdUnit4CoverageRunnerDownloader and shows
// its progress; the same dialog is also reused by the manual "Setup Coverage
// Runner" command entries (tool menu, Command Palette) for re-installs or
// platforms with no automatic download.

#ifndef GDUNIT4_COVERAGE_COVERAGE_RUNNER_SETUP_PROMPT_H
#define GDUNIT4_COVERAGE_COVERAGE_RUNNER_SETUP_PROMPT_H

#include <godot_cpp/classes/confirmation_dialog.hpp>
#include <godot_cpp/classes/progress_bar.hpp>
#include <godot_cpp/classes/rich_text_label.hpp>
#include <godot_cpp/core/class_db.hpp>

namespace gdunit4_coverage {

class GdUnit4CoverageRunnerDownloader;

/// Confirm-then-progress popup wrapping GdUnit4CoverageRunnerDownloader.
class GdUnit4CoverageRunnerSetupPrompt : public godot::ConfirmationDialog {
	GDCLASS(GdUnit4CoverageRunnerSetupPrompt, godot::ConfirmationDialog)

public:
	/// Builds the (initially hidden) dialog UI; called once by the owning
	/// plugin after creation.
	void build_ui();
	/// Shows the confirm step for the given downloader/version/platform and
	/// pops up centered. The downloader is not touched until the user
	/// confirms.
	void prompt_for_download(GdUnit4CoverageRunnerDownloader *p_downloader, const godot::String &p_godot_version, const godot::String &p_platform_arch);

	void _on_confirmed();
	void _on_setup_progress(int64_t p_downloaded, int64_t p_total);
	void _on_setup_message(int64_t p_severity, const godot::String &p_message);
	void _on_setup_finished(bool p_success);
	/// Opens a [url]...[/url] BBCode link clicked in message_label in the
	/// user's default browser.
	void _on_meta_clicked(const godot::Variant &p_meta);

protected:
	static void _bind_methods();

private:
	// ConfirmationDialog re-fires "confirmed" on every OK press whatever the
	// button says, so the handler needs the step to tell "Download" from
	// "Close".
	enum class Step {
		CONFIRM,
		IN_PROGRESS,
		RESULT,
	};

	void enter_confirm_state();
	void enter_progress_state();
	void enter_result_state();
	static godot::String human_readable_bytes(int64_t p_bytes);

	Step step = Step::CONFIRM;
	godot::RichTextLabel *message_label = nullptr;
	godot::ProgressBar *progress_bar = nullptr;
	GdUnit4CoverageRunnerDownloader *downloader = nullptr;
	// Last error-severity setup_message text, shown verbatim in the result
	// step instead of a generic "see the Output panel" pointer.
	godot::String last_error_message;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_RUNNER_SETUP_PROMPT_H
