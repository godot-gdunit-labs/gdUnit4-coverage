// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_settings_dialog.h"

#include "coverage_settings.h"
#include "gdcov_runner_setting.h"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <cmath>

namespace gdunit4_coverage {

namespace {

// Section headers: dimmed, and smaller than the editor's main font size.
constexpr float SECTION_HEADER_ALPHA = 0.6f;
constexpr float SECTION_HEADER_TEXT_FACTOR = 0.8f;

godot::Variant setting_value(const char *p_setting, const godot::Variant &p_default = godot::Variant()) {
	return godot::ProjectSettings::get_singleton()->get_setting(p_setting, p_default);
}

void set_setting(const godot::String &p_setting, const godot::Variant &p_value) {
	godot::ProjectSettings::get_singleton()->set_setting(p_setting, p_value);
}

godot::String join_paths(const godot::PackedStringArray &p_paths) {
	return godot::String(", ").join(p_paths);
}

} // namespace

void GdUnit4CoverageSettingsDialog::build_ui() {
	set_name("GdUnit4CoverageSettingsDialog");
	set_title("GdUnit Coverage Settings");
	set_ok_button_text("Close");
	// Not exclusive, for the same reason as the runner setup prompt: an open
	// exclusive dialog would adopt the editor's ProgressDialog and free it
	// with the report panel.
	set_exclusive(false);
	connect("visibility_changed", godot::Callable(this, "_on_visibility_changed"));

	godot::GridContainer *grid = memnew(godot::GridContainer);
	grid->set_columns(2);
	grid->add_theme_constant_override("h_separation", 12);
	grid->add_theme_constant_override("v_separation", 6);
	add_child(grid);

	add_section(grid, "Report");
	lcov_path_edit = add_string_row(grid, "LCOV Report Path", settings::LCOV_PATH, false);
	threshold_good_spin = add_threshold_row(grid, "Good Threshold", settings::REPORT_THRESHOLD_GOOD);
	threshold_warn_spin = add_threshold_row(grid, "Warn Threshold", settings::REPORT_THRESHOLD_WARN);

	add_section(grid, "Runner");
	add_row_label(grid, "gdcov Binary Path");
	gdcov_path_edit = memnew(godot::LineEdit);
	gdcov_path_edit->set_custom_minimum_size(godot::Vector2(340, 0));
	gdcov_path_edit->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	gdcov_path_edit->set_tooltip_text("Editor setting of this machine, shared by all projects - not stored in the project.");
	gdcov_path_edit->connect("text_changed", godot::Callable(this, "_on_gdcov_path_changed"));
	grid->add_child(gdcov_path_edit);

	add_section(grid, "Filter");
	include_paths_edit = add_string_row(grid, "Include Paths", settings::INCLUDE_PATHS, true);
	include_paths_edit->set_placeholder("res://src/, ... (empty = all)");
	exclude_paths_edit = add_string_row(grid, "Exclude Paths", settings::EXCLUDE_PATHS, true);
	exclude_paths_edit->set_placeholder("res://addons/, ...");

	add_section(grid, "Visualization");
	show_gutter_check = add_bool_row(grid, "Show Coverage Gutter", settings::SHOW_COVERAGE_GUTTER);
	show_hit_counts_check = add_bool_row(grid, "Show Hit Counts", settings::SHOW_HIT_COUNTS);

	add_row_label(grid, "View Mode");
	view_mode_option = memnew(godot::OptionButton);
	const godot::PackedStringArray modes = godot::String(settings::VIEW_MODE_HINT).split(",");
	for (int64_t i = 0; i < modes.size(); i++) {
		view_mode_option->add_item(modes[i]);
	}
	view_mode_option->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	view_mode_option->connect("item_selected", godot::Callable(this, "_on_view_mode_selected"));
	grid->add_child(view_mode_option);

	color_covered_picker = add_color_row(grid, "Covered Color", settings::COLOR_COVERED);
	color_partial_picker = add_color_row(grid, "Partial Color", settings::COLOR_PARTIAL);
	color_uncovered_picker = add_color_row(grid, "Uncovered Color", settings::COLOR_UNCOVERED);
}

void GdUnit4CoverageSettingsDialog::popup_settings() {
	// The setters below do not emit change signals - only user edits do.
	lcov_path_edit->set_text(setting_value(settings::LCOV_PATH, settings::DEFAULT_LCOV_PATH));
	gdcov_path_edit->set_text(GdcovRunnerSetting::get_path());
	include_paths_edit->set_text(join_paths(setting_value(settings::INCLUDE_PATHS, godot::PackedStringArray())));
	exclude_paths_edit->set_text(join_paths(setting_value(settings::EXCLUDE_PATHS, godot::PackedStringArray())));
	show_gutter_check->set_pressed_no_signal(setting_value(settings::SHOW_COVERAGE_GUTTER, true));
	show_hit_counts_check->set_pressed_no_signal(setting_value(settings::SHOW_HIT_COUNTS, false));
	view_mode_option->select(setting_value(settings::VIEW_MODE, settings::VIEW_MODE_GUTTER_ONLY));
	color_covered_picker->set_pick_color(setting_value(settings::COLOR_COVERED, settings::DEFAULT_COLOR_COVERED));
	color_partial_picker->set_pick_color(setting_value(settings::COLOR_PARTIAL, settings::DEFAULT_COLOR_PARTIAL));
	color_uncovered_picker->set_pick_color(setting_value(settings::COLOR_UNCOVERED, settings::DEFAULT_COLOR_UNCOVERED));
	threshold_good_spin->set_value_no_signal(setting_value(settings::REPORT_THRESHOLD_GOOD, settings::DEFAULT_REPORT_THRESHOLD_GOOD));
	threshold_warn_spin->set_value_no_signal(setting_value(settings::REPORT_THRESHOLD_WARN, settings::DEFAULT_REPORT_THRESHOLD_WARN));
	popup_centered();
}

void GdUnit4CoverageSettingsDialog::add_section(godot::GridContainer *p_grid, const godot::String &p_title) {
	godot::Label *header = memnew(godot::Label);
	header->set_text(p_title);
	p_grid->add_child(header);
	section_headers.push_back(header);
	// Filler for the second grid column.
	p_grid->add_child(memnew(godot::Control));
}

godot::Label *GdUnit4CoverageSettingsDialog::add_row_label(godot::GridContainer *p_grid, const godot::String &p_label) {
	godot::Label *label = memnew(godot::Label);
	label->set_text(p_label);
	p_grid->add_child(label);
	return label;
}

godot::LineEdit *GdUnit4CoverageSettingsDialog::add_string_row(godot::GridContainer *p_grid, const godot::String &p_label,
		const char *p_setting, bool p_paths) {
	add_row_label(p_grid, p_label);
	godot::LineEdit *edit = memnew(godot::LineEdit);
	edit->set_custom_minimum_size(godot::Vector2(340, 0));
	edit->set_h_size_flags(godot::Control::SIZE_EXPAND_FILL);
	edit->connect("text_changed",
			godot::Callable(this, p_paths ? "_on_paths_setting_changed" : "_on_string_setting_changed").bind(godot::String(p_setting)));
	p_grid->add_child(edit);
	return edit;
}

godot::CheckBox *GdUnit4CoverageSettingsDialog::add_bool_row(godot::GridContainer *p_grid, const godot::String &p_label, const char *p_setting) {
	add_row_label(p_grid, p_label);
	godot::CheckBox *check = memnew(godot::CheckBox);
	check->connect("toggled", godot::Callable(this, "_on_bool_setting_toggled").bind(godot::String(p_setting)));
	p_grid->add_child(check);
	return check;
}

godot::ColorPickerButton *GdUnit4CoverageSettingsDialog::add_color_row(godot::GridContainer *p_grid, const godot::String &p_label,
		const char *p_setting) {
	add_row_label(p_grid, p_label);
	godot::ColorPickerButton *picker = memnew(godot::ColorPickerButton);
	picker->set_custom_minimum_size(godot::Vector2(80, 0));
	picker->set_h_size_flags(godot::Control::SIZE_SHRINK_BEGIN);
	picker->connect("color_changed", godot::Callable(this, "_on_color_setting_changed").bind(godot::String(p_setting)));
	p_grid->add_child(picker);
	return picker;
}

godot::SpinBox *GdUnit4CoverageSettingsDialog::add_threshold_row(godot::GridContainer *p_grid, const godot::String &p_label, const char *p_setting) {
	add_row_label(p_grid, p_label);
	godot::SpinBox *spin = memnew(godot::SpinBox);
	spin->set_min(0);
	spin->set_max(100);
	spin->set_step(1);
	spin->set_suffix("%");
	spin->set_h_size_flags(godot::Control::SIZE_SHRINK_BEGIN);
	spin->connect("value_changed", godot::Callable(this, "_on_threshold_changed").bind(godot::String(p_setting)));
	p_grid->add_child(spin);
	return spin;
}

void GdUnit4CoverageSettingsDialog::_on_string_setting_changed(const godot::String &p_value, const godot::String &p_setting) {
	set_setting(p_setting, p_value);
}

void GdUnit4CoverageSettingsDialog::_on_gdcov_path_changed(const godot::String &p_value) {
	GdcovRunnerSetting::set_path(p_value.strip_edges());
}

void GdUnit4CoverageSettingsDialog::_on_paths_setting_changed(const godot::String &p_value, const godot::String &p_setting) {
	godot::PackedStringArray paths;
	const godot::PackedStringArray parts = p_value.split(",", false);
	for (int64_t i = 0; i < parts.size(); i++) {
		const godot::String path = parts[i].strip_edges();
		if (!path.is_empty()) {
			paths.push_back(path);
		}
	}
	set_setting(p_setting, paths);
}

void GdUnit4CoverageSettingsDialog::_on_bool_setting_toggled(bool p_pressed, const godot::String &p_setting) {
	set_setting(p_setting, p_pressed);
}

void GdUnit4CoverageSettingsDialog::_on_view_mode_selected(int32_t p_index) {
	set_setting(settings::VIEW_MODE, p_index);
}

void GdUnit4CoverageSettingsDialog::_on_color_setting_changed(const godot::Color &p_color, const godot::String &p_setting) {
	set_setting(p_setting, p_color);
}

void GdUnit4CoverageSettingsDialog::_on_threshold_changed(double p_value, const godot::String &p_setting) {
	set_setting(p_setting, p_value);
}

void GdUnit4CoverageSettingsDialog::_notification(int p_what) {
	// Theme lookups only resolve to the editor theme inside the tree, so the
	// section headers are styled here, not in build_ui().
	if (p_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	godot::Color secondary = get_theme_color("font_color", "Editor");
	secondary.a *= SECTION_HEADER_ALPHA;
	const int32_t font_size = static_cast<int32_t>(std::round(get_theme_font_size("main_size", "EditorFonts") * SECTION_HEADER_TEXT_FACTOR));
	for (godot::Label *header : section_headers) {
		header->add_theme_color_override("font_color", secondary);
		header->add_theme_font_size_override("font_size", font_size);
	}
}

void GdUnit4CoverageSettingsDialog::_on_visibility_changed() {
	if (!is_visible()) {
		godot::ProjectSettings::get_singleton()->save();
	}
}

void GdUnit4CoverageSettingsDialog::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("popup_settings"), &GdUnit4CoverageSettingsDialog::popup_settings);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_string_setting_changed", "value", "setting"), &GdUnit4CoverageSettingsDialog::_on_string_setting_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_gdcov_path_changed", "value"), &GdUnit4CoverageSettingsDialog::_on_gdcov_path_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_paths_setting_changed", "value", "setting"), &GdUnit4CoverageSettingsDialog::_on_paths_setting_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_bool_setting_toggled", "pressed", "setting"), &GdUnit4CoverageSettingsDialog::_on_bool_setting_toggled);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_view_mode_selected", "index"), &GdUnit4CoverageSettingsDialog::_on_view_mode_selected);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_color_setting_changed", "color", "setting"), &GdUnit4CoverageSettingsDialog::_on_color_setting_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_threshold_changed", "value", "setting"), &GdUnit4CoverageSettingsDialog::_on_threshold_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_visibility_changed"), &GdUnit4CoverageSettingsDialog::_on_visibility_changed);
}

} // namespace gdunit4_coverage
