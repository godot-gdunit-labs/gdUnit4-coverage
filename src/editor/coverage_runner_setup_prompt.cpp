// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_runner_setup_prompt.h"

#include "coverage_runner_downloader.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

void GdUnit4CoverageRunnerSetupPrompt::build_ui() {
	set_name("GdUnit4CoverageRunnerSetupPrompt");
	set_title("gdUnit4 Coverage: Runner Setup");
	set_hide_on_ok(false);
	// Not exclusive: the editor parents its own ProgressDialog and load error
	// dialog under the last exclusive window, so an open exclusive prompt
	// would adopt them and free them with itself in the plugin's _exit_tree -
	// EditorNode then frees them again at shutdown.
	set_exclusive(false);
	connect("confirmed", godot::Callable(this, "_on_confirmed"));

	godot::VBoxContainer *vbox = memnew(godot::VBoxContainer);
	add_child(vbox);

	message_label = memnew(godot::RichTextLabel);
	// A fixed minimum width gives autowrap something to wrap against
	// immediately - without it the label reports its unwrapped (single-line)
	// natural width as its minimum size on the same frame popup_centered()
	// runs, before layout has a chance to recompute it, making the dialog
	// balloon out to the width of the longest message.
	message_label->set_custom_minimum_size(godot::Vector2(400, 0));
	message_label->set_autowrap_mode(godot::TextServer::AUTOWRAP_WORD_SMART);
	// fit_content grows the label's height to match wrapped text instead of
	// scrolling inside a fixed box - there's no separate scroll area to fit.
	message_label->set_fit_content(true);
	message_label->set_use_bbcode(true);
	message_label->set_scroll_active(false);
	message_label->connect("meta_clicked", godot::Callable(this, "_on_meta_clicked"));
	vbox->add_child(message_label);

	progress_bar = memnew(godot::ProgressBar);
	progress_bar->set_min(0);
	progress_bar->set_max(1);
	progress_bar->set_value(0);
	progress_bar->set_show_percentage(false);
	progress_bar->hide();
	vbox->add_child(progress_bar);
}

void GdUnit4CoverageRunnerSetupPrompt::prompt_for_download(GdUnit4CoverageRunnerDownloader *p_downloader, const godot::String &p_godot_version, const godot::String &p_platform_arch) {
	downloader = p_downloader;
	enter_confirm_state();
	message_label->set_text(godot::vformat(
			"The gdcov coverage runner is not installed for Godot %s (%s).\n\n"
			"Download and install it now?\n\n"
			"You can always trigger this later via the \"Setup Coverage "
			"Runner\" command (tool menu, Command Palette).",
			p_godot_version, p_platform_arch));
	// Clamped, not plain popup_centered(): caps the dialog at a fraction of
	// the editor's own window size so a long message can never make it
	// bigger than the editor itself.
	popup_centered_clamped(godot::Vector2i(420, 0), 0.6f);
}

void GdUnit4CoverageRunnerSetupPrompt::_on_confirmed() {
	if (step != Step::CONFIRM) {
		// Result step: OK now means "Close", already handled by hide_on_ok.
		return;
	}
	if (downloader == nullptr) {
		enter_result_state();
		message_label->set_text("gdUnit4 Coverage: the runner downloader is not available.");
		return;
	}
	last_error_message = godot::String();
	if (!downloader->is_connected("setup_progress", godot::Callable(this, "_on_setup_progress"))) {
		downloader->connect("setup_progress", godot::Callable(this, "_on_setup_progress"));
	}
	if (!downloader->is_connected("setup_message", godot::Callable(this, "_on_setup_message"))) {
		downloader->connect("setup_message", godot::Callable(this, "_on_setup_message"));
	}
	if (!downloader->is_connected("setup_finished", godot::Callable(this, "_on_setup_finished"))) {
		downloader->connect("setup_finished", godot::Callable(this, "_on_setup_finished"));
	}
	enter_progress_state();
	downloader->start();
}

void GdUnit4CoverageRunnerSetupPrompt::_on_setup_progress(int64_t p_downloaded, int64_t p_total) {
	if (p_total > 0) {
		progress_bar->show();
		progress_bar->set_max(double(p_total));
		progress_bar->set_value(double(p_downloaded));
		message_label->set_text(godot::vformat("Downloading gdcov... %s / %s", human_readable_bytes(p_downloaded), human_readable_bytes(p_total)));
	} else {
		progress_bar->hide();
		message_label->set_text(godot::vformat("Downloading gdcov... %s", human_readable_bytes(p_downloaded)));
	}
}

void GdUnit4CoverageRunnerSetupPrompt::_on_setup_message(int64_t p_severity, const godot::String &p_message) {
	if (p_severity == MESSAGE_ERROR) {
		last_error_message = p_message;
	}
}

void GdUnit4CoverageRunnerSetupPrompt::_on_setup_finished(bool p_success) {
	if (downloader != nullptr) {
		downloader->disconnect("setup_progress", godot::Callable(this, "_on_setup_progress"));
		downloader->disconnect("setup_message", godot::Callable(this, "_on_setup_message"));
		downloader->disconnect("setup_finished", godot::Callable(this, "_on_setup_finished"));
	}
	enter_result_state();
	// Icons are UTF-8 byte escapes (\xE2... = U+2713/U+26A0/U+2717) wrapped in
	// String::utf8() rather than relying on String's plain const char*
	// constructor (which converts byte-for-byte, not as UTF-8) - vformat's
	// first argument is a String, so an implicit conversion there would
	// otherwise reinterpret these bytes as Latin-1 and corrupt them.
	if (p_success) {
		message_label->set_text(godot::vformat(
				godot::String::utf8(
						"[color=#4EC96C]\xE2\x9C\x93 gdcov installed successfully.[/color] Coverage runs are ready to use.\n\n"
						"[color=#FFC94A][font_size=20]\xE2\x9A\xA0[/font_size][/color] Note: on first run, antivirus/security "
						"software may flag or block gdcov - see "
						"[color=#5DA9F2][url=%s]Troubleshooting[/url][/color] if that happens."),
				GdUnit4CoverageRunnerDownloader::SECURITY_SOFTWARE_HINT_URL));
	} else {
		message_label->set_text(godot::vformat(godot::String::utf8("[color=#E56767]\xE2\x9C\x97 %s[/color]"),
				!last_error_message.is_empty()
						? last_error_message
						: "gdcov installation failed - see the editor Output panel for the full error."));
	}
}

void GdUnit4CoverageRunnerSetupPrompt::enter_confirm_state() {
	step = Step::CONFIRM;
	set_ok_button_text("Download");
	get_ok_button()->show();
	get_cancel_button()->show();
	progress_bar->hide();
	set_hide_on_ok(false);
}

void GdUnit4CoverageRunnerSetupPrompt::enter_progress_state() {
	step = Step::IN_PROGRESS;
	get_ok_button()->hide();
	get_cancel_button()->hide();
	progress_bar->set_value(0);
	progress_bar->show();
}

void GdUnit4CoverageRunnerSetupPrompt::enter_result_state() {
	step = Step::RESULT;
	progress_bar->hide();
	set_ok_button_text("Close");
	set_hide_on_ok(true);
	get_ok_button()->show();
	get_cancel_button()->hide();
}

void GdUnit4CoverageRunnerSetupPrompt::_on_meta_clicked(const godot::Variant &p_meta) {
	godot::OS::get_singleton()->shell_open(p_meta);
}

godot::String GdUnit4CoverageRunnerSetupPrompt::human_readable_bytes(int64_t p_bytes) {
	const double mb = double(p_bytes) / (1024.0 * 1024.0);
	return godot::vformat("%.1f MB", mb);
}

void GdUnit4CoverageRunnerSetupPrompt::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("_on_confirmed"), &GdUnit4CoverageRunnerSetupPrompt::_on_confirmed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_setup_progress", "downloaded", "total"), &GdUnit4CoverageRunnerSetupPrompt::_on_setup_progress);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_setup_message", "severity", "message"), &GdUnit4CoverageRunnerSetupPrompt::_on_setup_message);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_setup_finished", "success"), &GdUnit4CoverageRunnerSetupPrompt::_on_setup_finished);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_meta_clicked", "meta"), &GdUnit4CoverageRunnerSetupPrompt::_on_meta_clicked);
}

} // namespace gdunit4_coverage
