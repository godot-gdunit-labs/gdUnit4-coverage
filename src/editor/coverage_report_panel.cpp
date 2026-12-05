// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_report_panel.h"

#include "coverage/lcov_parser.h"
#include "coverage_settings.h"
#include "coverage_settings_dialog.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/confirmation_dialog.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/grid_container.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/input_event_mouse_button.hpp>
#include <godot_cpp/classes/input_event_mouse_motion.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/scene_tree_timer.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/style_box_empty.hpp>
#include <godot_cpp/classes/style_box_flat.hpp>
#include <godot_cpp/classes/text_line.hpp>
#include <godot_cpp/classes/text_server.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace gdunit4_coverage {

namespace {

constexpr int COLUMN_SOURCE = 0;
constexpr int COLUMN_LINES = 1;
constexpr int COLUMN_LINE_PERCENT = 2;
constexpr int COLUMN_BRANCHES = 3;
constexpr int COLUMN_BRANCH_PERCENT = 4;
constexpr int COLUMN_COUNT = 5;

constexpr const char *COLUMN_TITLES[COLUMN_COUNT] = { "Source", "Lines", "Line %", "Branches", "Branch %" };
// UTF-8 encoded up/down triangles marking the sorted column.
constexpr const char *SORT_MARKER_ASCENDING = " \xE2\x96\xB2";
constexpr const char *SORT_MARKER_DESCENDING = " \xE2\x96\xBC";

godot::String format_percent(double p_percent) {
	if (p_percent < 0.0) {
		// UTF-8 encoded en dash.
		return godot::String::utf8("\xE2\x80\x93");
	}
	return godot::vformat("%.1f%%", p_percent);
}

godot::String format_ratio(int64_t p_covered, int64_t p_total) {
	return godot::vformat("%d/%d", p_covered, p_total);
}

// Pixel metrics are authored at 100% editor scale.
constexpr float PERCENT_BAR_WIDTH = 56.0f;
constexpr float PERCENT_BAR_HEIGHT = 5.0f;
constexpr float CELL_MARGIN = 6.0f;
// Space a fitted column keeps beyond its content and the Tree's own cell
// insets, so text shaping differences never trigger the ellipsis.
constexpr float TEXT_CELL_PADDING = 4.0f;
constexpr float SOURCE_MIN_WIDTH = 160.0f;
constexpr float COLUMN_MIN_WIDTH = 40.0f;
constexpr float GRIP_WIDTH = 6.0f;

// A finished or stopped banner hides itself after this time.
constexpr double BANNER_HIDE_SEC = 20.0;
// Frame time of the running banner's spinner (editor icons Progress1..8).
constexpr double SPINNER_FRAME_SEC = 0.1;
constexpr int SPINNER_FRAMES = 8;
// Opacity of the summary cards while they show the previous report.
constexpr float PREVIOUS_CARDS_ALPHA = 0.7f;
// Card text sizes relative to the editor's main font size.
constexpr float SMALL_TEXT_FACTOR = 0.86f;
constexpr float VALUE_TEXT_FACTOR = 1.6f;
// Share of the state color in the banner background, and its left stripe.
constexpr float BANNER_TINT_WEIGHT = 0.3f;
constexpr int BANNER_STRIPE_WIDTH = 4;
// Size of the run progress bar at 100% editor scale.
constexpr float RUN_PROGRESS_WIDTH = 220.0f;
constexpr float RUN_PROGRESS_HEIGHT = 10.0f;

godot::String title_separator() {
	// UTF-8 encoded middle dot.
	return godot::String::utf8("  \xC2\xB7  ");
}

float editor_scale() {
	godot::EditorInterface *editor = godot::EditorInterface::get_singleton();
	return editor != nullptr ? static_cast<float>(editor->get_editor_scale()) : 1.0f;
}

} // namespace

void GdUnit4CoverageReportPanel::build_ui() {
	// Stable node name so tooling (editor E2E test) can locate the panel.
	set_name("GdUnit4CoverageReportPanel");
	set_custom_minimum_size(godot::Vector2(0, 240));

	// Toolbar: icon buttons + filter + report stamp + settings. The editor
	// icons are theme-dependent and applied by apply_theme().
	godot::HBoxContainer *toolbar = memnew(godot::HBoxContainer);
	add_child(toolbar);
	reload_button = memnew(godot::Button);
	reload_button->set_flat(true);
	reload_button->set_tooltip_text("Reload the coverage report");
	reload_button->connect("pressed", godot::Callable(this, "reload_report"));
	toolbar->add_child(reload_button);
	clear_button = memnew(godot::Button);
	clear_button->set_flat(true);
	clear_button->set_tooltip_text("Clear the coverage report (deletes the report file and restarts the accumulation)");
	clear_button->connect("pressed", godot::Callable(this, "_on_clear_pressed"));
	toolbar->add_child(clear_button);

	clear_confirmation = memnew(godot::ConfirmationDialog);
	clear_confirmation->set_title("Clear Coverage Report");
	clear_confirmation->set_text("Delete the coverage report? The coverage accumulated by partial runs is lost.");
	clear_confirmation->set_ok_button_text("Delete");
	// Not exclusive, for the same reason as the settings dialog.
	clear_confirmation->set_exclusive(false);
	clear_confirmation->connect("confirmed", godot::Callable(this, "clear_report"));
	add_child(clear_confirmation);
	scope_button = memnew(godot::Button);
	scope_button->set_flat(true);
	scope_button->connect("pressed", godot::Callable(this, "_on_scope_pressed"));
	toolbar->add_child(scope_button);
	filter_edit = memnew(godot::LineEdit);
	filter_edit->set_placeholder("Filter sources...");
	filter_edit->set_clear_button_enabled(true);
	filter_edit->set_custom_minimum_size(godot::Vector2(200, 0));
	filter_edit->connect("text_changed", godot::Callable(this, "_on_filter_changed"));
	toolbar->add_child(filter_edit);
	report_stamp = memnew(godot::Label);
	report_stamp->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	report_stamp->set_horizontal_alignment(godot::HORIZONTAL_ALIGNMENT_RIGHT);
	toolbar->add_child(report_stamp);
	settings_dialog = memnew(GdUnit4CoverageSettingsDialog);
	settings_dialog->build_ui();
	add_child(settings_dialog);
	settings_button = memnew(godot::Button);
	settings_button->set_flat(true);
	settings_button->set_tooltip_text("Coverage settings");
	settings_button->connect("pressed", godot::Callable(settings_dialog, "popup_settings"));
	toolbar->add_child(settings_button);
	version_label = memnew(godot::Label);
	version_label->set_text(godot::vformat("v%s", settings::version()));
	version_label->set_tooltip_text("gdUnit4 Coverage");
	toolbar->add_child(version_label);

	build_run_banner();

	// Summary cards.
	godot::GridContainer *summary = memnew(godot::GridContainer);
	summary->set_columns(4);
	add_child(summary);
	card_overall = make_summary_card(summary, "Overall Coverage");
	card_lines = make_summary_card(summary, "Line Coverage");
	card_branches = make_summary_card(summary, "Branch Coverage");
	card_functions = make_summary_card(summary, "Functions");

	// Source tree.
	tree = memnew(godot::Tree);
	tree->set_v_size_flags(godot::Control::SIZE_EXPAND_FILL);
	tree->set_columns(COLUMN_COUNT);
	tree->set_column_titles_visible(true);
	// A click on any cell selects the whole row.
	tree->set_select_mode(godot::Tree::SELECT_ROW);
	update_sort_indicators();
	// Clipped cells never widen their column (no horizontal scrollbar); text
	// longer than the cell is cut off. fit_columns() sizes the fixed columns.
	for (int column = 0; column < COLUMN_COUNT; column++) {
		tree->set_column_expand(column, column == COLUMN_SOURCE);
		tree->set_column_clip_content(column, true);
	}
	tree->set_column_custom_minimum_width(COLUMN_SOURCE, static_cast<int32_t>(SOURCE_MIN_WIDTH * editor_scale()));
	tree->set_hide_root(true);
	tree->connect("item_activated", godot::Callable(this, "_on_item_activated"));
	tree->connect("column_title_clicked", godot::Callable(this, "_on_column_title_clicked"));
	// Also on resize: a window macOS does not redraw (in the background, or
	// on a CI runner) never emits "draw", leaving the grips unsized.
	tree->connect("draw", godot::Callable(this, "_update_column_grips"));
	tree->connect("resized", godot::Callable(this, "_update_column_grips"));
	add_child(tree);

	// Godot's Tree cannot resize columns by dragging - overlay grips on the
	// header borders instead.
	for (int column = COLUMN_LINES; column < COLUMN_COUNT; column++) {
		godot::Control *grip = memnew(godot::Control);
		grip->set_mouse_filter(godot::Control::MOUSE_FILTER_PASS);
		grip->set_default_cursor_shape(godot::Control::CURSOR_HSIZE);
		godot::Array grip_arguments;
		grip_arguments.push_back(column);
		grip->connect("gui_input", godot::Callable(this, "_on_column_grip_input").bindv(grip_arguments));
		tree->add_child(grip);
		column_grips.push_back(grip);
	}

	show_empty_report();
}

void GdUnit4CoverageReportPanel::_notification(int p_what) {
	if (p_what != NOTIFICATION_THEME_CHANGED || card_overall.panel == nullptr) {
		return;
	}
	apply_theme();
}

void GdUnit4CoverageReportPanel::apply_theme() {
	// Toolbar icons from the editor theme (original Godot editor icons).
	godot::Control *base_control = godot::EditorInterface::get_singleton()->get_base_control();
	reload_button->set_button_icon(base_control->get_theme_icon("Reload", "EditorIcons"));
	clear_button->set_button_icon(base_control->get_theme_icon("Clear", "EditorIcons"));
	settings_button->set_button_icon(base_control->get_theme_icon("Tools", "EditorIcons"));
	filter_edit->set_right_icon(base_control->get_theme_icon("Search", "EditorIcons"));
	update_scope_button();

	const godot::Color secondary = secondary_font_color();
	report_stamp->add_theme_color_override("font_color", secondary);
	version_label->add_theme_color_override("font_color", secondary);
	// Text sizes follow the editor font size (Editor Settings > Interface >
	// Editor > Main Font Size, already scaled by the editor scale).
	const int32_t main_size = get_theme_font_size("main_size", "EditorFonts");
	const int32_t small_size = static_cast<int32_t>(std::round(main_size * SMALL_TEXT_FACTOR));
	version_label->add_theme_font_size_override("font_size", small_size);
	for (SummaryCard *card : { &card_overall, &card_lines, &card_branches, &card_functions }) {
		card->panel->add_theme_stylebox_override("panel", card_style());
		card->title->add_theme_color_override("font_color", secondary);
		card->detail->add_theme_color_override("font_color", get_theme_color("font_color", "Editor"));
		card->title->add_theme_font_size_override("font_size", small_size);
		card->value->add_theme_font_size_override("font_size", static_cast<int32_t>(std::round(main_size * VALUE_TEXT_FACTOR)));
		card->detail->add_theme_font_size_override("font_size", main_size);
		// Re-applies the bar styles with the current theme's track color.
		update_summary_card(*card, card->percent, card->detail_text);
	}
	run_banner_title->add_theme_color_override("font_color", get_theme_color("font_color", "Editor"));
	run_progress_text->add_theme_color_override("font_color", get_theme_color("font_color", "Editor"));
	run_stop_button->set_button_icon(base_control->get_theme_icon("Stop", "EditorIcons"));
	run_close_button->set_button_icon(base_control->get_theme_icon("Close", "EditorIcons"));
	update_run_banner();
	fit_columns();
}

godot::Ref<godot::StyleBox> GdUnit4CoverageReportPanel::card_style() const {
	godot::Ref<godot::StyleBoxFlat> style;
	style.instantiate();
	// Slightly lifted from the dock background (like the mock's cards) so the
	// card reads as a surface in both editor themes.
	const godot::Color base = get_theme_color("base_color", "Editor");
	style->set_bg_color(base.lightened(base.get_luminance() < 0.5f ? 0.04f : -0.03f));
	style->set_border_color(get_theme_color("contrast_color_1", "Editor"));
	style->set_border_width_all(1);
	style->set_corner_radius_all(3);
	style->set_content_margin_all(10);
	return style;
}

// Dimmed but guaranteed-readable secondary text color for card titles/details.
godot::Color GdUnit4CoverageReportPanel::secondary_font_color() const {
	godot::Color color = get_theme_color("font_color", "Editor");
	color.a *= 0.82f;
	return color;
}

GdUnit4CoverageReportPanel::SummaryCard GdUnit4CoverageReportPanel::make_summary_card(godot::Control *p_parent, const godot::String &p_title) {
	godot::PanelContainer *panel = memnew(godot::PanelContainer);
	panel->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	p_parent->add_child(panel);
	godot::VBoxContainer *box = memnew(godot::VBoxContainer);
	panel->add_child(box);

	SummaryCard card;
	card.panel = panel;
	card.title_text = p_title.to_upper();
	card.title = memnew(godot::Label);
	card.title->set_text(card.title_text);
	box->add_child(card.title);
	card.value = memnew(godot::Label);
	box->add_child(card.value);
	card.detail = memnew(godot::Label);
	box->add_child(card.detail);
	card.bar = memnew(godot::ProgressBar);
	card.bar->set_min(0);
	card.bar->set_max(100);
	card.bar->set_show_percentage(false);
	card.bar->set_custom_minimum_size(godot::Vector2(0, 6));
	box->add_child(card.bar);
	return card;
}

void GdUnit4CoverageReportPanel::update_summary_card(SummaryCard &p_card, double p_percent, const godot::String &p_detail) {
	p_card.percent = p_percent;
	p_card.detail_text = p_detail;
	const godot::Color color = percent_color(p_percent);
	p_card.value->set_text(format_percent(p_percent));
	p_card.value->add_theme_color_override("font_color", color);
	p_card.detail->set_text(p_detail);
	p_card.bar->set_value(godot::Math::max(p_percent, 0.0));
	// Explicit fill/track styles - the bar color must be exactly the
	// percentage text color (modulate would multiply the theme fill color).
	godot::Ref<godot::StyleBoxFlat> fill;
	fill.instantiate();
	fill->set_bg_color(color);
	fill->set_corner_radius_all(2);
	p_card.bar->add_theme_stylebox_override("fill", fill);
	godot::Ref<godot::StyleBoxFlat> track;
	track.instantiate();
	track->set_bg_color(get_theme_color("dark_color_2", "Editor"));
	track->set_corner_radius_all(2);
	p_card.bar->add_theme_stylebox_override("background", track);
}

godot::Color GdUnit4CoverageReportPanel::percent_color(double p_percent) const {
	if (p_percent < 0.0) {
		return get_theme_color("disabled_font_color", "Editor");
	}
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	const double good = double(project_settings->get_setting(settings::REPORT_THRESHOLD_GOOD, settings::DEFAULT_REPORT_THRESHOLD_GOOD));
	const double warn = double(project_settings->get_setting(settings::REPORT_THRESHOLD_WARN, settings::DEFAULT_REPORT_THRESHOLD_WARN));
	if (p_percent >= good) {
		return project_settings->get_setting(settings::COLOR_COVERED, settings::DEFAULT_COLOR_COVERED);
	}
	if (p_percent >= warn) {
		return project_settings->get_setting(settings::COLOR_PARTIAL, settings::DEFAULT_COLOR_PARTIAL);
	}
	return project_settings->get_setting(settings::COLOR_UNCOVERED, settings::DEFAULT_COLOR_UNCOVERED);
}

void GdUnit4CoverageReportPanel::reload_report() {
	const godot::String report_path = godot::ProjectSettings::get_singleton()->get_setting(settings::LCOV_PATH, settings::DEFAULT_LCOV_PATH);
	if (!godot::FileAccess::file_exists(report_path)) {
		show_empty_report();
		return;
	}
	current_report = LcovParser::parse_file(report_path);

	const godot::Array scripts = current_report.keys();
	const uint64_t modified = godot::FileAccess::get_modified_time(report_path);
	report_time = godot::Time::get_singleton()->get_datetime_string_from_unix_time(modified, true);
	report_stamp->set_text(godot::vformat("%s  |  %s  |  %d scripts", report_path, report_time, scripts.size()));

	update_summary(filter_edit->get_text());
	fit_columns();
}

void GdUnit4CoverageReportPanel::clear_report() {
	// Clear restarts the coverage accumulation: partial runs merge
	// into the on-disk running total, so the file must go too - otherwise
	// Reload (or the next partial run) brings the old data right back.
	const godot::String report_path = godot::ProjectSettings::get_singleton()->get_setting(settings::LCOV_PATH, settings::DEFAULT_LCOV_PATH);
	if (godot::FileAccess::file_exists(report_path)) {
		godot::DirAccess::remove_absolute(godot::ProjectSettings::get_singleton()->globalize_path(report_path));
	}
	show_empty_report();
}

void GdUnit4CoverageReportPanel::_on_clear_pressed() {
	clear_confirmation->popup_centered();
}

void GdUnit4CoverageReportPanel::show_empty_report() {
	current_report = godot::Dictionary();
	report_time = godot::String();
	last_run_scripts = godot::PackedStringArray();
	show_last_run = false;
	update_scope_button();
	update_summary_card(card_overall, 0.0, "no report loaded");
	update_summary_card(card_lines, 0.0, "-");
	update_summary_card(card_branches, 0.0, "-");
	update_summary_card(card_functions, 0.0, "-");
	report_stamp->set_text(run_state == RUN_RUNNING ? "no coverage report yet - the first coverage run is in progress"
													: "no coverage report - run the tests with coverage first");
	tree->clear();
	tree->create_item();
	fit_columns();
	// The editor plugin listens and removes the coverage gutter and line
	// colors from the open script editors - a cleared report must not keep
	// stale visualization around.
	emit_signal("report_cleared");
}

void GdUnit4CoverageReportPanel::reload_after_session() {
	// A partial run leaves a one-shot list of the scripts it covered, offered
	// as the last-run scope. Consumed here, so an editor restart has none.
	last_run_scripts = godot::PackedStringArray();
	if (godot::FileAccess::file_exists(settings::TOUCHED_SCRIPTS_FILE)) {
		last_run_scripts = godot::FileAccess::get_file_as_string(settings::TOUCHED_SCRIPTS_FILE).split("\n", false);
		godot::DirAccess::remove_absolute(godot::ProjectSettings::get_singleton()->globalize_path(settings::TOUCHED_SCRIPTS_FILE));
	}
	update_scope_button();
	reload_report();
}

void GdUnit4CoverageReportPanel::build_run_banner() {
	run_banner = memnew(godot::PanelContainer);
	run_banner->set_name("RunBanner");
	run_banner->set_visible(false);
	add_child(run_banner);
	godot::HBoxContainer *row = memnew(godot::HBoxContainer);
	row->add_theme_constant_override("separation", 10);
	run_banner->add_child(row);

	run_banner_icon = memnew(godot::TextureRect);
	run_banner_icon->set_stretch_mode(godot::TextureRect::STRETCH_KEEP_CENTERED);
	run_banner_icon->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	row->add_child(run_banner_icon);

	godot::VBoxContainer *texts = memnew(godot::VBoxContainer);
	texts->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	texts->add_theme_constant_override("separation", 0);
	row->add_child(texts);
	run_banner_title = memnew(godot::Label);
	texts->add_child(run_banner_title);
	run_banner_detail = memnew(godot::RichTextLabel);
	run_banner_detail->set_use_bbcode(true);
	run_banner_detail->set_fit_content(true);
	run_banner_detail->set_scroll_active(false);
	run_banner_detail->set_autowrap_mode(godot::TextServer::AUTOWRAP_OFF);
	// Plain text on the banner, without the RichTextLabel's own box.
	const godot::Ref<godot::StyleBoxEmpty> no_box = memnew(godot::StyleBoxEmpty);
	run_banner_detail->add_theme_stylebox_override("normal", no_box);
	run_banner_detail->add_theme_stylebox_override("focus", no_box);
	run_banner_title->add_theme_stylebox_override("normal", no_box);
	texts->add_child(run_banner_detail);

	run_progress = memnew(godot::ProgressBar);
	run_progress->set_show_percentage(false);
	run_progress->set_custom_minimum_size(godot::Vector2(RUN_PROGRESS_WIDTH * editor_scale(), RUN_PROGRESS_HEIGHT * editor_scale()));
	run_progress->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	row->add_child(run_progress);
	run_progress_text = memnew(godot::Label);
	run_progress_text->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	row->add_child(run_progress_text);

	run_stop_button = memnew(godot::Button);
	run_stop_button->set_name("StopRunButton");
	run_stop_button->set_text("Stop");
	run_stop_button->set_tooltip_text("Stop the coverage run - the report stays unchanged");
	run_stop_button->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	run_stop_button->connect("pressed", godot::Callable(this, "_on_stop_pressed"));
	row->add_child(run_stop_button);
	run_close_button = memnew(godot::Button);
	run_close_button->set_flat(true);
	run_close_button->set_tooltip_text("Hide");
	run_close_button->set_v_size_flags(godot::Control::SIZE_SHRINK_CENTER);
	run_close_button->connect("pressed", godot::Callable(this, "_on_banner_close_pressed"));
	row->add_child(run_close_button);
}

void GdUnit4CoverageReportPanel::begin_run(int64_t p_test_count, bool p_partial) {
	run_state = RUN_RUNNING;
	run_partial = p_partial;
	run_report_updated = false;
	run_test_count = p_test_count;
	run_tests_done = 0;
	run_has_baseline = !current_report.is_empty();
	run_baseline = report_total();
	run_baseline_stamp = run_has_baseline ? report_time : godot::String();
	banner_generation++;
	if (!run_has_baseline) {
		report_stamp->set_text("no coverage report yet - the first coverage run is in progress");
	}
	set_cards_previous(run_has_baseline);
	spinner_time_sec = 0.0;
	spinner_frame = 0;
	set_process(true);
	update_run_banner();
}

void GdUnit4CoverageReportPanel::advance_run() {
	if (run_state != RUN_RUNNING) {
		return;
	}
	run_tests_done = godot::Math::min(run_tests_done + 1, run_test_count);
	update_run_banner();
}

void GdUnit4CoverageReportPanel::finish_run(bool p_report_updated) {
	if (run_state != RUN_RUNNING) {
		return;
	}
	run_state = RUN_FINISHED;
	run_report_updated = p_report_updated;
	set_process(false);
	set_cards_previous(false);
	if (current_report.is_empty()) {
		show_empty_report();
		if (run_report_updated) {
			// Stays after the banner hides itself.
			report_stamp->set_text("empty coverage report - no script was tracked, the filters exclude every script (Project Settings > Gdunit4 Coverage > Filter)");
			godot::UtilityFunctions::print(godot::vformat("gdUnit4 Coverage: %s", settings::no_tracked_scripts_hint()));
		}
	}
	update_run_banner();
	schedule_banner_hide();
}

void GdUnit4CoverageReportPanel::cancel_run() {
	if (run_state != RUN_RUNNING) {
		return;
	}
	run_state = RUN_STOPPED;
	set_process(false);
	set_cards_previous(false);
	if (current_report.is_empty()) {
		show_empty_report();
	}
	update_run_banner();
	schedule_banner_hide();
}

godot::String GdUnit4CoverageReportPanel::get_run_state() const {
	switch (run_state) {
		case RUN_RUNNING:
			return "running";
		case RUN_FINISHED:
			return "finished";
		case RUN_STOPPED:
			return "stopped";
		default:
			return "idle";
	}
}

godot::String GdUnit4CoverageReportPanel::get_run_banner_text() const {
	if (!run_banner->is_visible()) {
		return godot::String();
	}
	return run_banner_title->get_text() + "\n" + run_banner_detail->get_parsed_text();
}

void GdUnit4CoverageReportPanel::_on_stop_pressed() {
	emit_signal("stop_requested");
}

void GdUnit4CoverageReportPanel::_on_banner_close_pressed() {
	banner_generation++;
	run_banner->set_visible(false);
}

void GdUnit4CoverageReportPanel::_on_banner_hide_timeout(int64_t p_generation) {
	if (p_generation == banner_generation && run_state != RUN_RUNNING) {
		run_banner->set_visible(false);
	}
}

void GdUnit4CoverageReportPanel::schedule_banner_hide() {
	banner_generation++;
	godot::SceneTree *scene_tree = get_tree();
	if (scene_tree == nullptr) {
		return;
	}
	godot::Ref<godot::SceneTreeTimer> timer = scene_tree->create_timer(BANNER_HIDE_SEC);
	timer->connect("timeout", godot::Callable(this, "_on_banner_hide_timeout").bind(banner_generation), godot::Object::CONNECT_ONE_SHOT);
}

void GdUnit4CoverageReportPanel::_process(double p_delta) {
	if (run_state != RUN_RUNNING || !is_inside_tree()) {
		return;
	}
	spinner_time_sec += p_delta;
	if (spinner_time_sec < SPINNER_FRAME_SEC) {
		return;
	}
	spinner_time_sec = 0.0;
	spinner_frame = (spinner_frame + 1) % SPINNER_FRAMES;
	godot::Control *base_control = godot::EditorInterface::get_singleton()->get_base_control();
	run_banner_icon->set_texture(base_control->get_theme_icon(godot::vformat("Progress%d", spinner_frame + 1), "EditorIcons"));
}

void GdUnit4CoverageReportPanel::update_run_banner() {
	if (run_banner == nullptr) {
		return;
	}
	if (run_state == RUN_IDLE) {
		run_banner->set_visible(false);
		return;
	}
	const bool running = run_state == RUN_RUNNING;
	run_progress->set_visible(running);
	run_progress_text->set_visible(running);
	run_stop_button->set_visible(running);
	run_close_button->set_visible(!running);

	godot::String icon = "StatusSuccess";
	godot::Color tint = get_theme_color("accent_color", "Editor");
	const godot::String secondary = secondary_font_color().to_html();
	if (running) {
		icon = godot::vformat("Progress%d", spinner_frame + 1);
		run_banner_title->set_text(godot::vformat("Coverage run in progress%s%s run", title_separator(), run_partial ? "partial" : "overall"));
		run_banner_detail->set_text(run_has_baseline
						? godot::vformat("[color=#%s]Showing the report of %s - the values update when the run has finished.[/color]", secondary, run_baseline_stamp)
						: godot::vformat("[color=#%s]No report yet - it appears when the run has finished.[/color]", secondary));
		run_progress->set_max(static_cast<double>(godot::Math::max<int64_t>(run_test_count, 1)));
		run_progress->set_value(static_cast<double>(run_tests_done));
		run_progress_text->set_text(godot::vformat("%d / %d tests", run_tests_done, run_test_count));
		style_run_progress();
	} else if (run_state == RUN_STOPPED) {
		icon = "Stop";
		tint = get_theme_color("disabled_font_color", "Editor");
		run_banner_title->set_text("Coverage run stopped");
		run_banner_detail->set_text(godot::vformat("[color=#%s]No report was written - the previous report is unchanged.[/color]", secondary));
	} else if (run_report_updated && current_report.is_empty()) {
		icon = "StatusWarning";
		tint = get_theme_color("warning_color", "Editor");
		run_banner_title->set_text("Coverage run finished with an empty report");
		run_banner_detail->set_text(godot::vformat("[color=#%s]No script was tracked - the filters exclude every script.\nChange them in Project Settings > Gdunit4 Coverage > Filter, the Output panel lists the active filters.[/color]", secondary));
	} else if (!run_report_updated) {
		icon = "StatusWarning";
		tint = get_theme_color("warning_color", "Editor");
		run_banner_title->set_text("Coverage run finished without a new report");
		run_banner_detail->set_text(godot::vformat("[color=#%s]The previous report is unchanged - see the Output panel for details.[/color]", secondary));
	} else {
		tint = godot::ProjectSettings::get_singleton()->get_setting(settings::COLOR_COVERED, settings::DEFAULT_COLOR_COVERED);
		const godot::String time = godot::Time::get_singleton()->get_time_string_from_system();
		run_banner_title->set_text(godot::vformat("Coverage report updated%s%s", title_separator(), time));
		run_banner_detail->set_text(run_result_text());
	}
	if (is_inside_tree()) {
		godot::Control *base_control = godot::EditorInterface::get_singleton()->get_base_control();
		run_banner_icon->set_texture(base_control->get_theme_icon(icon, "EditorIcons"));
		// The gray spinner frames take the banner's accent color.
		run_banner_icon->set_self_modulate(running ? tint.lightened(0.2f) : godot::Color(1.0f, 1.0f, 1.0f));
		godot::Ref<godot::StyleBoxFlat> style;
		style.instantiate();
		style->set_corner_radius_all(3);
		style->set_border_width_all(1);
		style->set_content_margin_all(10);
		// Opaque blend over the dock background: a translucent tint reads gray.
		style->set_bg_color(get_theme_color("base_color", "Editor").lerp(tint, BANNER_TINT_WEIGHT));
		style->set_border_color(tint);
		style->set_border_width(godot::SIDE_LEFT, static_cast<int32_t>(BANNER_STRIPE_WIDTH * editor_scale()));
		style->set_content_margin(godot::SIDE_TOP, 6);
		style->set_content_margin(godot::SIDE_BOTTOM, 6);
		run_banner->add_theme_stylebox_override("panel", style);
	}
	run_banner->set_visible(true);
}

godot::String GdUnit4CoverageReportPanel::run_result_text() const {
	const CoverageAggregate after = report_total();
	struct Metric {
		const char *name;
		double before;
		double now;
	};
	const Metric metrics[] = {
		{ "Overall", run_baseline.overall_percent(), after.overall_percent() },
		{ "Lines", run_baseline.line_percent(), after.line_percent() },
		{ "Branches", run_baseline.branch_percent(), after.branch_percent() },
		{ "Functions", run_baseline.function_percent(), after.function_percent() },
	};
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	const godot::Color increased = project_settings->get_setting(settings::COLOR_COVERED, settings::DEFAULT_COLOR_COVERED);
	const godot::Color decreased = project_settings->get_setting(settings::COLOR_UNCOVERED, settings::DEFAULT_COLOR_UNCOVERED);
	const godot::String secondary = secondary_font_color().to_html();
	godot::PackedStringArray parts;
	for (const Metric &metric : metrics) {
		godot::String part = godot::vformat("%s [b]%s[/b]", metric.name, format_percent(metric.now));
		const godot::String delta = run_has_baseline ? CoverageAggregate::format_delta(metric.before, metric.now) : godot::String();
		if (!delta.is_empty()) {
			const godot::String color = delta.begins_with("+") ? increased.to_html() : delta.begins_with("-") ? decreased.to_html()
																											  : secondary;
			part += godot::vformat(" [color=#%s](%s)[/color]", color, delta);
		}
		parts.push_back(part);
	}
	godot::String text = godot::String("    ").join(parts);
	if (!run_has_baseline) {
		text += godot::vformat("    [color=#%s]first report[/color]", secondary);
	}
	return text;
}

void GdUnit4CoverageReportPanel::style_run_progress() {
	if (!is_inside_tree()) {
		return;
	}
	const godot::Color fill_color = get_theme_color("accent_color", "Editor");
	const int32_t radius = static_cast<int32_t>(RUN_PROGRESS_HEIGHT * editor_scale() / 2.0f);
	godot::Ref<godot::StyleBoxFlat> fill;
	fill.instantiate();
	fill->set_bg_color(fill_color);
	fill->set_corner_radius_all(radius);
	// A lighter top edge lifts the fill off the track.
	fill->set_border_width(godot::SIDE_TOP, 1);
	fill->set_border_color(fill_color.lightened(0.3f));
	run_progress->add_theme_stylebox_override("fill", fill);
	godot::Ref<godot::StyleBoxFlat> track;
	track.instantiate();
	track->set_bg_color(get_theme_color("dark_color_2", "Editor"));
	track->set_corner_radius_all(radius);
	track->set_border_width_all(1);
	track->set_border_color(get_theme_color("contrast_color_1", "Editor"));
	run_progress->add_theme_stylebox_override("background", track);
}

void GdUnit4CoverageReportPanel::set_cards_previous(bool p_previous) {
	for (SummaryCard *card : { &card_overall, &card_lines, &card_branches, &card_functions }) {
		card->panel->set_modulate(godot::Color(1.0f, 1.0f, 1.0f, p_previous ? PREVIOUS_CARDS_ALPHA : 1.0f));
		card->title->set_text(p_previous ? card->title_text + " (PREVIOUS)" : card->title_text);
	}
}

CoverageAggregate GdUnit4CoverageReportPanel::report_total() const {
	CoverageAggregate total;
	const godot::Array scripts = current_report.keys();
	for (int64_t i = 0; i < scripts.size(); i++) {
		total.add(script_aggregate(current_report[scripts[i]]));
	}
	return total;
}

void GdUnit4CoverageReportPanel::_on_filter_changed(const godot::String &p_text) {
	update_summary(p_text);
}

void GdUnit4CoverageReportPanel::_on_scope_pressed() {
	if (last_run_scripts.is_empty()) {
		return;
	}
	show_last_run = !show_last_run;
	update_scope_button();
	update_summary(filter_edit->get_text());
}

void GdUnit4CoverageReportPanel::update_scope_button() {
	if (scope_button == nullptr) {
		return;
	}
	const bool last_run = is_showing_last_run();
	scope_button->set_disabled(last_run_scripts.is_empty());
	if (last_run) {
		scope_button->set_tooltip_text(godot::vformat("Showing the %d scripts the last partial run covered.\nClick to show all tracked scripts.",
				last_run_scripts.size()));
	} else if (last_run_scripts.is_empty()) {
		scope_button->set_tooltip_text("Showing all tracked scripts.\nAfter a partial run, click to show only the scripts it covered.");
	} else {
		scope_button->set_tooltip_text(godot::vformat("Showing all tracked scripts.\nClick to show only the %d scripts the last partial run covered.",
				last_run_scripts.size()));
	}
	if (is_inside_tree()) {
		godot::Control *base_control = godot::EditorInterface::get_singleton()->get_base_control();
		scope_button->set_button_icon(base_control->get_theme_icon(last_run ? "History" : "Filesystem", "EditorIcons"));
	}
}

bool GdUnit4CoverageReportPanel::matches_filter(const godot::String &p_path, const godot::String &p_filter_lower) const {
	if (is_showing_last_run() && !last_run_scripts.has(p_path)) {
		return false;
	}
	return p_filter_lower.is_empty() || p_path.to_lower().contains(p_filter_lower);
}

void GdUnit4CoverageReportPanel::update_summary(const godot::String &p_filter) {
	const godot::String filter = p_filter.to_lower();
	CoverageAggregate total;
	const godot::Array scripts = current_report.keys();
	for (int64_t i = 0; i < scripts.size(); i++) {
		const godot::String path = scripts[i];
		if (!matches_filter(path, filter)) {
			continue;
		}
		total.add(script_aggregate(current_report[path]));
	}
	godot::PackedStringArray qualifiers;
	if (is_showing_last_run()) {
		qualifiers.push_back(godot::vformat("last partial run: %d scripts", last_run_scripts.size()));
	}
	if (!p_filter.is_empty()) {
		qualifiers.push_back(godot::vformat("filtered: \"%s\"", p_filter));
	}
	godot::String scope = "lines + branch arms combined";
	if (!qualifiers.is_empty()) {
		scope += " (" + godot::String(", ").join(qualifiers) + ")";
	}
	update_summary_card(card_overall, total.overall_percent(), scope);
	update_summary_card(card_lines, total.line_percent(), godot::vformat("%d of %d lines", total.lines_covered, total.lines_total));
	update_summary_card(card_branches, total.branch_percent(), godot::vformat("%d of %d branch arms", total.arms_taken, total.arms_total));
	update_summary_card(card_functions, total.function_percent(), godot::vformat("%d of %d called", total.functions_called, total.functions_total));

	populate_tree(current_report, p_filter);
}

void GdUnit4CoverageReportPanel::_on_item_activated() {
	godot::TreeItem *item = tree->get_selected();
	if (item == nullptr) {
		return;
	}
	const godot::Dictionary metadata = item->get_metadata(COLUMN_SOURCE);
	if (!metadata.has("path")) {
		return;
	}
	const godot::Ref<godot::Script> script = godot::ResourceLoader::get_singleton()->load(metadata["path"]);
	if (script.is_valid()) {
		godot::EditorInterface::get_singleton()->edit_script(script, int32_t(metadata.get("line", 0)), 0);
	}
}

void GdUnit4CoverageReportPanel::populate_tree(const godot::Dictionary &p_report, const godot::String &p_filter) {
	tree->clear();
	godot::TreeItem *root = tree->create_item();

	// Deterministic order: sorted script paths, nested by real directory
	// hierarchy (apply_sort() re-orders by the active column afterwards).
	godot::Array paths = p_report.keys();
	paths.sort();
	const godot::String filter = p_filter.to_lower();

	std::map<godot::String, godot::TreeItem *> directory_items;
	std::map<godot::String, CoverageAggregate> directory_totals;

	for (int64_t i = 0; i < paths.size(); i++) {
		const godot::String path = paths[i];
		if (!matches_filter(path, filter)) {
			continue;
		}
		godot::TreeItem *current_directory = directory_item(root, path.get_base_dir(), directory_items);

		const godot::Dictionary script_data = p_report[path];
		const CoverageAggregate aggregate = script_aggregate(script_data);
		// Directory rows aggregate their whole subtree - roll the script up
		// into every ancestor directory.
		for (godot::String ancestor = path.get_base_dir();; ancestor = ancestor.get_base_dir()) {
			directory_totals[ancestor].add(aggregate);
			if (ancestor == "res://" || ancestor == ancestor.get_base_dir()) {
				break;
			}
		}

		godot::TreeItem *script_item = tree->create_item(current_directory);
		script_item->set_text(COLUMN_SOURCE, path.get_file());
		script_item->set_icon(COLUMN_SOURCE, get_theme_icon("GDScript", "EditorIcons"));
		godot::Dictionary script_metadata;
		script_metadata["path"] = path;
		script_item->set_metadata(COLUMN_SOURCE, script_metadata);
		set_row_values(script_item, aggregate);
		script_item->set_collapsed(true);

		// Function rows: line/branch slice = [declaration line, next declaration).
		const godot::Dictionary functions = script_data.get("functions", godot::Dictionary());
		const godot::Dictionary lines = script_data.get("lines", godot::Dictionary());
		const godot::Dictionary branches = script_data.get("branches", godot::Dictionary());
		std::vector<std::pair<int64_t, godot::String>> ordered;
		const godot::Array function_names = functions.keys();
		for (int64_t f = 0; f < function_names.size(); f++) {
			const godot::Dictionary function = functions[function_names[f]];
			ordered.emplace_back(int64_t(function.get("line", 0)), function_names[f]);
		}
		std::sort(ordered.begin(), ordered.end());

		for (size_t f = 0; f < ordered.size(); f++) {
			const godot::String name = ordered[f].second;
			const godot::Dictionary function = functions[name];
			const int64_t from_line = ordered[f].first;
			const int64_t to_line = f + 1 < ordered.size() ? ordered[f + 1].first : INT64_MAX;

			CoverageAggregate slice;
			slice.functions_total = 1;
			slice.functions_called = int64_t(function.get("calls", 0)) > 0 ? 1 : 0;
			const godot::Array line_numbers = lines.keys();
			for (int64_t l = 0; l < line_numbers.size(); l++) {
				const int64_t line = line_numbers[l];
				if (line >= from_line && line < to_line) {
					slice.lines_total++;
					slice.lines_covered += int64_t(lines[line]) > 0 ? 1 : 0;
				}
			}
			const godot::Array branch_lines = branches.keys();
			for (int64_t b = 0; b < branch_lines.size(); b++) {
				const int64_t line = branch_lines[b];
				if (line < from_line || line >= to_line) {
					continue;
				}
				const godot::PackedInt64Array taken = branches[line];
				slice.arms_total += taken.size();
				for (int64_t arm = 0; arm < taken.size(); arm++) {
					slice.arms_taken += taken[arm] > 0 ? 1 : 0;
				}
			}

			godot::TreeItem *function_item = tree->create_item(script_item);
			function_item->set_text(COLUMN_SOURCE, godot::vformat("%s()  -  %d calls", name, int64_t(function.get("calls", 0))));
			function_item->set_icon(COLUMN_SOURCE, get_theme_icon("MemberMethod", "EditorIcons"));
			function_item->set_custom_color(COLUMN_SOURCE, secondary_font_color());
			godot::Dictionary function_metadata;
			function_metadata["path"] = path;
			function_metadata["line"] = from_line;
			function_item->set_metadata(COLUMN_SOURCE, function_metadata);
			set_row_values(function_item, slice);
		}
	}
	for (const auto &entry : directory_items) {
		set_row_values(entry.second, directory_totals[entry.first]);
	}
	apply_sort();
}

godot::TreeItem *GdUnit4CoverageReportPanel::directory_item(godot::TreeItem *p_root, const godot::String &p_directory,
		std::map<godot::String, godot::TreeItem *> &r_directory_items) {
	const auto found = r_directory_items.find(p_directory);
	if (found != r_directory_items.end()) {
		return found->second;
	}
	const godot::String parent_directory = p_directory.get_base_dir();
	const bool is_top_level = p_directory == "res://" || parent_directory == p_directory;
	godot::TreeItem *parent = is_top_level ? p_root : directory_item(p_root, parent_directory, r_directory_items);
	godot::TreeItem *item = tree->create_item(parent);
	item->set_text(COLUMN_SOURCE, is_top_level ? p_directory : p_directory.get_file() + "/");
	item->set_icon(COLUMN_SOURCE, get_theme_icon("Folder", "EditorIcons"));
	r_directory_items[p_directory] = item;
	return item;
}

void GdUnit4CoverageReportPanel::_on_column_title_clicked(int64_t p_column, int64_t p_mouse_button_index) {
	if (p_mouse_button_index != godot::MOUSE_BUTTON_LEFT) {
		return;
	}
	if (sort_column == int(p_column)) {
		sort_ascending = !sort_ascending;
	} else {
		sort_column = int(p_column);
		sort_ascending = true;
	}
	update_sort_indicators();
	apply_sort();
}

void GdUnit4CoverageReportPanel::update_sort_indicators() {
	for (int column = 0; column < COLUMN_COUNT; column++) {
		godot::String title = COLUMN_TITLES[column];
		if (column == sort_column) {
			title += godot::String::utf8(sort_ascending ? SORT_MARKER_ASCENDING : SORT_MARKER_DESCENDING);
		}
		tree->set_column_title(column, title);
	}
}

void GdUnit4CoverageReportPanel::apply_sort() {
	godot::TreeItem *root = tree->get_root();
	if (root != nullptr) {
		sort_children(root);
	}
}

void GdUnit4CoverageReportPanel::sort_children(godot::TreeItem *p_parent) {
	std::vector<godot::TreeItem *> children;
	for (godot::TreeItem *child = p_parent->get_first_child(); child != nullptr; child = child->get_next()) {
		children.push_back(child);
	}
	if (children.size() > 1) {
		std::stable_sort(children.begin(), children.end(), [this](godot::TreeItem *p_first, godot::TreeItem *p_second) {
			// Directories always stay on top, regardless of column and
			// direction - the sort direction applies within each group.
			const int64_t first_rank = godot::Dictionary(p_first->get_metadata(COLUMN_SOURCE)).is_empty() ? 0 : 1;
			const int64_t second_rank = godot::Dictionary(p_second->get_metadata(COLUMN_SOURCE)).is_empty() ? 0 : 1;
			if (first_rank != second_rank) {
				return first_rank < second_rank;
			}
			const int64_t compared = compare_rows(p_first, p_second);
			return sort_ascending ? compared < 0 : compared > 0;
		});
		// Chain the sorted order behind the new first item - every other
		// child is pulled after it, so the chain ends up in exactly this order.
		for (size_t i = 1; i < children.size(); i++) {
			children[i]->move_after(children[i - 1]);
		}
	}
	for (godot::TreeItem *child : children) {
		sort_children(child);
	}
}

int64_t GdUnit4CoverageReportPanel::compare_rows(godot::TreeItem *p_first, godot::TreeItem *p_second) const {
	if (sort_column == COLUMN_SOURCE) {
		const godot::Dictionary first_metadata = p_first->get_metadata(COLUMN_SOURCE);
		const godot::Dictionary second_metadata = p_second->get_metadata(COLUMN_SOURCE);
		// Function rows order by their declaration line.
		if (first_metadata.has("line") && second_metadata.has("line")) {
			return int64_t(first_metadata["line"]) - int64_t(second_metadata["line"]);
		}
		return p_first->get_text(COLUMN_SOURCE).naturalnocasecmp_to(p_second->get_text(COLUMN_SOURCE));
	}
	// Metric columns: Lines/Branches by their total count, the percent
	// columns by the percentage value (see set_row_values' sort keys).
	const double first_value = p_first->get_metadata(sort_column);
	const double second_value = p_second->get_metadata(sort_column);
	if (first_value != second_value) {
		return first_value < second_value ? -1 : 1;
	}
	return p_first->get_text(COLUMN_SOURCE).naturalnocasecmp_to(p_second->get_text(COLUMN_SOURCE));
}

void GdUnit4CoverageReportPanel::set_row_values(godot::TreeItem *p_item, const CoverageAggregate &p_aggregate) {
	p_item->set_text(COLUMN_LINES, format_ratio(p_aggregate.lines_covered, p_aggregate.lines_total));
	p_item->set_text(COLUMN_BRANCHES, format_ratio(p_aggregate.arms_taken, p_aggregate.arms_total));
	// The default ellipsis mode skips text under 6 characters ("16/16"), so a
	// narrow count column would cut it off without dots.
	for (const int column : { COLUMN_SOURCE, COLUMN_LINES, COLUMN_BRANCHES }) {
		p_item->set_text_overrun_behavior(column, godot::TextServer::OVERRUN_TRIM_ELLIPSIS_FORCE);
	}
	p_item->set_text_alignment(COLUMN_LINES, godot::HORIZONTAL_ALIGNMENT_RIGHT);
	p_item->set_text_alignment(COLUMN_BRANCHES, godot::HORIZONTAL_ALIGNMENT_RIGHT);
	// Sort keys of the ratio columns (the line/branch count).
	p_item->set_metadata(COLUMN_LINES, double(p_aggregate.lines_total));
	p_item->set_metadata(COLUMN_BRANCHES, double(p_aggregate.arms_total));
	// Percent columns render as custom cells: colored percentage + slim bar.
	// The Tree calls the callback with (item, rect); the bound column follows.
	for (const int column : { COLUMN_LINE_PERCENT, COLUMN_BRANCH_PERCENT }) {
		p_item->set_cell_mode(column, godot::TreeItem::CELL_MODE_CUSTOM);
		p_item->set_custom_draw_callback(column, godot::Callable(this, "_draw_percent_cell").bind(column));
	}
	p_item->set_metadata(COLUMN_LINE_PERCENT, p_aggregate.line_percent());
	p_item->set_metadata(COLUMN_BRANCH_PERCENT, p_aggregate.branch_percent());
}

void GdUnit4CoverageReportPanel::_draw_percent_cell(godot::TreeItem *p_item, const godot::Rect2 &p_rect, int64_t p_column) {
	const double percent = p_item->get_metadata(static_cast<int32_t>(p_column));
	const godot::Color color = percent_color(percent);

	const godot::Ref<godot::Font> font = tree->get_theme_font("font");
	const int32_t font_size = tree->get_theme_font_size("font_size");
	if (font.is_null()) {
		return;
	}
	const float scale = editor_scale();
	const float margin = CELL_MARGIN * scale;
	const godot::String text = format_percent(percent);
	const float text_width = font->get_string_size(text, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;

	// Tree's canvas item for custom cells is drawn above the selection
	// highlight; the Tree's own canvas item lies below it.
	const godot::RID canvas = tree->get_custom_drawing_canvas_item();
	godot::RenderingServer *rendering_server = godot::RenderingServer::get_singleton();

	// Everything stays inside the cell: in a narrow cell the bar is dropped
	// first so the number stays readable, then the text itself is cut off.
	const float bar_width = PERCENT_BAR_WIDTH * scale;
	const bool show_bar = p_rect.size.x >= text_width + bar_width + 3.0f * margin;
	float text_right = p_rect.position.x + p_rect.size.x - margin;
	if (show_bar) {
		const godot::Rect2 track(
				godot::Vector2(p_rect.position.x + p_rect.size.x - bar_width - margin,
						p_rect.position.y + (p_rect.size.y - PERCENT_BAR_HEIGHT * scale) / 2.0f),
				godot::Vector2(bar_width, PERCENT_BAR_HEIGHT * scale));
		rendering_server->canvas_item_add_rect(canvas, track, get_theme_color("dark_color_2", "Editor"));
		godot::Rect2 fill = track;
		fill.size.x = static_cast<float>(track.size.x * godot::Math::clamp(percent, 0.0, 100.0) / 100.0);
		rendering_server->canvas_item_add_rect(canvas, fill, color);
		text_right = track.position.x - margin;
	}

	const float text_left = p_rect.position.x + margin;
	const float available = text_right - text_left;
	if (available <= 0.0f) {
		return;
	}
	// Same forced ellipsis as the text cells (the plain mode skips short text).
	godot::Ref<godot::TextLine> line;
	line.instantiate();
	line->add_string(text, font, font_size);
	line->set_width(available);
	line->set_horizontal_alignment(godot::HORIZONTAL_ALIGNMENT_RIGHT);
	line->set_text_overrun_behavior(godot::TextServer::OVERRUN_TRIM_ELLIPSIS_FORCE);
	line->draw(canvas, godot::Vector2(text_left, p_rect.position.y + (p_rect.size.y - line->get_size().y) / 2.0f), color);
}

void GdUnit4CoverageReportPanel::fit_columns() {
	// Outside the editor tree the theme lookups return the default font and
	// size instead of the editor's; NOTIFICATION_THEME_CHANGED refits once
	// the panel is in the tree and whenever the editor font or scale changes.
	if (tree == nullptr || !tree->is_inside_tree()) {
		return;
	}
	const godot::Ref<godot::Font> font = tree->get_theme_font("font");
	const int32_t font_size = tree->get_theme_font_size("font_size");
	const godot::Ref<godot::Font> title_font = tree->get_theme_font("title_button_font");
	const int32_t title_font_size = tree->get_theme_font_size("title_button_font_size");
	if (font.is_null() || title_font.is_null()) {
		return;
	}
	const float scale = editor_scale();

	float widths[COLUMN_COUNT] = {};
	for (int column = COLUMN_LINES; column < COLUMN_COUNT; column++) {
		const godot::String title = godot::String(COLUMN_TITLES[column]) + godot::String::utf8(SORT_MARKER_DESCENDING);
		widths[column] = title_font->get_string_size(title, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, title_font_size).x;
	}
	godot::TreeItem *root = tree->get_root();
	godot::TreeItem *item = root != nullptr ? root->get_first_child() : nullptr;
	for (; item != nullptr; item = item->get_next_in_tree()) {
		for (const int column : { COLUMN_LINES, COLUMN_BRANCHES }) {
			widths[column] = std::max(widths[column], font->get_string_size(item->get_text(column), godot::HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x);
		}
		for (const int column : { COLUMN_LINE_PERCENT, COLUMN_BRANCH_PERCENT }) {
			const float text_width = font->get_string_size(format_percent(item->get_metadata(column)), godot::HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;
			widths[column] = std::max(widths[column], text_width + (PERCENT_BAR_WIDTH + 3.0f * CELL_MARGIN) * scale);
		}
	}
	// Tree draws a cell's content inside the column minus these theme insets;
	// they depend on the editor theme and its spacing settings.
	const float cell_insets = static_cast<float>(tree->get_theme_constant("h_separation") +
			tree->get_theme_constant("inner_item_margin_left") + tree->get_theme_constant("inner_item_margin_right"));
	for (int column = COLUMN_LINES; column < COLUMN_COUNT; column++) {
		tree->set_column_custom_minimum_width(column, static_cast<int32_t>(std::ceil(widths[column] + cell_insets + TEXT_CELL_PADDING * scale)));
	}
	_update_column_grips();
}

void GdUnit4CoverageReportPanel::resize_column(int p_column, int p_width) {
	const float scale = editor_scale();
	int other_columns = 0;
	for (int column = COLUMN_LINES; column < COLUMN_COUNT; column++) {
		if (column != p_column) {
			other_columns += tree->get_column_width(column);
		}
	}
	const int minimum = static_cast<int>(COLUMN_MIN_WIDTH * scale);
	// A dock too narrow to give the Source column its minimum never forces a
	// column below its width at drag start.
	const int available = static_cast<int>(tree->get_size().x - SOURCE_MIN_WIDTH * scale) - other_columns;
	const int maximum = std::max({ minimum, available, drag_start_width });
	tree->set_column_custom_minimum_width(p_column, std::clamp(p_width, minimum, maximum));
}

void GdUnit4CoverageReportPanel::_on_column_grip_input(const godot::Ref<godot::InputEvent> &p_event, int64_t p_column) {
	// The grips pass events on (the mouse wheel must still scroll the tree), so
	// the drag itself has to be accepted explicitly.
	const godot::InputEventMouseButton *button = godot::Object::cast_to<godot::InputEventMouseButton>(p_event.ptr());
	if (button != nullptr) {
		if (button->get_button_index() == godot::MOUSE_BUTTON_LEFT) {
			dragging_column = button->is_pressed() ? static_cast<int>(p_column) : -1;
			drag_start_x = button->get_global_position().x;
			drag_start_width = tree->get_column_width(static_cast<int>(p_column));
			column_grips[p_column - COLUMN_LINES]->accept_event();
		}
		return;
	}
	const godot::InputEventMouseMotion *motion = godot::Object::cast_to<godot::InputEventMouseMotion>(p_event.ptr());
	if (motion != nullptr && dragging_column == p_column) {
		// A column grows towards the left: the Source column absorbs the change.
		const float delta = motion->get_global_position().x - drag_start_x;
		resize_column(static_cast<int>(p_column), drag_start_width - static_cast<int>(delta));
		_update_column_grips();
		column_grips[p_column - COLUMN_LINES]->accept_event();
	}
}

void GdUnit4CoverageReportPanel::_update_column_grips() {
	// The tree can resize before build_ui() has created the grips.
	if (column_grips.size() != static_cast<size_t>(COLUMN_COUNT - COLUMN_LINES)) {
		return;
	}
	const godot::Ref<godot::StyleBox> panel_style = tree->get_theme_stylebox("panel");
	const float scale = editor_scale();
	// The columns start behind the tree's own panel margin. The grips reach
	// over the whole table, centered on the column borders.
	float border = panel_style.is_valid() ? panel_style->get_offset().x : 0.0f;
	for (int column = COLUMN_LINES; column < COLUMN_COUNT; column++) {
		border += static_cast<float>(tree->get_column_width(column - 1));
		godot::Control *grip = column_grips[column - COLUMN_LINES];
		const godot::Vector2 position(border - GRIP_WIDTH * scale / 2.0f, 0.0f);
		const godot::Vector2 size(GRIP_WIDTH * scale, tree->get_size().y);
		if (grip->get_position() != position) {
			grip->set_position(position);
		}
		if (grip->get_size() != size) {
			grip->set_size(size);
		}
	}
}

CoverageAggregate GdUnit4CoverageReportPanel::script_aggregate(const godot::Dictionary &p_script_data) {
	CoverageAggregate aggregate;
	const godot::Dictionary lines = p_script_data.get("lines", godot::Dictionary());
	const godot::Array line_values = lines.values();
	aggregate.lines_total = line_values.size();
	for (int64_t i = 0; i < line_values.size(); i++) {
		aggregate.lines_covered += int64_t(line_values[i]) > 0 ? 1 : 0;
	}
	const godot::Dictionary branches = p_script_data.get("branches", godot::Dictionary());
	const godot::Array branch_values = branches.values();
	for (int64_t i = 0; i < branch_values.size(); i++) {
		const godot::PackedInt64Array taken = branch_values[i];
		aggregate.arms_total += taken.size();
		for (int64_t arm = 0; arm < taken.size(); arm++) {
			aggregate.arms_taken += taken[arm] > 0 ? 1 : 0;
		}
	}
	const godot::Dictionary functions = p_script_data.get("functions", godot::Dictionary());
	const godot::Array function_values = functions.values();
	aggregate.functions_total = function_values.size();
	for (int64_t i = 0; i < function_values.size(); i++) {
		const godot::Dictionary function = function_values[i];
		aggregate.functions_called += int64_t(function.get("calls", 0)) > 0 ? 1 : 0;
	}
	return aggregate;
}

void GdUnit4CoverageReportPanel::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("reload_report"), &GdUnit4CoverageReportPanel::reload_report);
	godot::ClassDB::bind_method(godot::D_METHOD("clear_report"), &GdUnit4CoverageReportPanel::clear_report);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_clear_pressed"), &GdUnit4CoverageReportPanel::_on_clear_pressed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_filter_changed", "text"), &GdUnit4CoverageReportPanel::_on_filter_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_scope_pressed"), &GdUnit4CoverageReportPanel::_on_scope_pressed);
	godot::ClassDB::bind_method(godot::D_METHOD("is_showing_last_run"), &GdUnit4CoverageReportPanel::is_showing_last_run);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_item_activated"), &GdUnit4CoverageReportPanel::_on_item_activated);
	godot::ClassDB::bind_method(godot::D_METHOD("_draw_percent_cell", "item", "rect", "column"), &GdUnit4CoverageReportPanel::_draw_percent_cell);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_column_title_clicked", "column", "mouse_button_index"), &GdUnit4CoverageReportPanel::_on_column_title_clicked);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_column_grip_input", "event", "column"), &GdUnit4CoverageReportPanel::_on_column_grip_input);
	godot::ClassDB::bind_method(godot::D_METHOD("_update_column_grips"), &GdUnit4CoverageReportPanel::_update_column_grips);
	godot::ClassDB::bind_method(godot::D_METHOD("begin_run", "test_count", "partial"), &GdUnit4CoverageReportPanel::begin_run);
	godot::ClassDB::bind_method(godot::D_METHOD("advance_run"), &GdUnit4CoverageReportPanel::advance_run);
	godot::ClassDB::bind_method(godot::D_METHOD("finish_run", "report_updated"), &GdUnit4CoverageReportPanel::finish_run);
	godot::ClassDB::bind_method(godot::D_METHOD("cancel_run"), &GdUnit4CoverageReportPanel::cancel_run);
	godot::ClassDB::bind_method(godot::D_METHOD("is_run_in_progress"), &GdUnit4CoverageReportPanel::is_run_in_progress);
	godot::ClassDB::bind_method(godot::D_METHOD("get_run_state"), &GdUnit4CoverageReportPanel::get_run_state);
	godot::ClassDB::bind_method(godot::D_METHOD("get_run_banner_text"), &GdUnit4CoverageReportPanel::get_run_banner_text);
	godot::ClassDB::bind_method(godot::D_METHOD("get_run_test_count"), &GdUnit4CoverageReportPanel::get_run_test_count);
	godot::ClassDB::bind_method(godot::D_METHOD("get_run_tests_done"), &GdUnit4CoverageReportPanel::get_run_tests_done);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_stop_pressed"), &GdUnit4CoverageReportPanel::_on_stop_pressed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_banner_close_pressed"), &GdUnit4CoverageReportPanel::_on_banner_close_pressed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_banner_hide_timeout", "generation"), &GdUnit4CoverageReportPanel::_on_banner_hide_timeout);
	ADD_SIGNAL(godot::MethodInfo("report_cleared"));
	// The banner's Stop button.
	ADD_SIGNAL(godot::MethodInfo("stop_requested"));
}

} // namespace gdunit4_coverage
