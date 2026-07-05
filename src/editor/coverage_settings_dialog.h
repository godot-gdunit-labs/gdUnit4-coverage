// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Configuration dialog of the "GdUnit Coverage" bottom-dock panel: edits the
// gdunit4_coverage/* project settings and the gdcov runner editor setting in
// one place. Changes apply immediately (the editor plugin listens to
// ProjectSettings 'settings_changed' and refreshes the visualization); the
// project file is saved when the dialog closes.

#ifndef GDUNIT4_COVERAGE_COVERAGE_SETTINGS_DIALOG_H
#define GDUNIT4_COVERAGE_COVERAGE_SETTINGS_DIALOG_H

#include <godot_cpp/classes/accept_dialog.hpp>
#include <godot_cpp/classes/check_box.hpp>
#include <godot_cpp/classes/color_picker_button.hpp>
#include <godot_cpp/classes/grid_container.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/option_button.hpp>
#include <godot_cpp/classes/spin_box.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <vector>

namespace gdunit4_coverage {

/// Popup dialog editing the coverage settings.
class GdUnit4CoverageSettingsDialog : public godot::AcceptDialog {
	GDCLASS(GdUnit4CoverageSettingsDialog, godot::AcceptDialog)

public:
	/// Builds the dialog UI; called once by the report panel after creation.
	void build_ui();
	/// Loads the current setting values into the controls and pops up centered.
	void popup_settings();

	void _on_string_setting_changed(const godot::String &p_value, const godot::String &p_setting);
	/// The gdcov path is an editor setting (see GdcovRunnerSetting).
	void _on_gdcov_path_changed(const godot::String &p_value);
	/// Comma-separated path list -> PackedStringArray setting.
	void _on_paths_setting_changed(const godot::String &p_value, const godot::String &p_setting);
	void _on_bool_setting_toggled(bool p_pressed, const godot::String &p_setting);
	void _on_view_mode_selected(int32_t p_index);
	void _on_color_setting_changed(const godot::Color &p_color, const godot::String &p_setting);
	void _on_threshold_changed(double p_value, const godot::String &p_setting);
	/// Persists the project settings when the dialog is closed.
	void _on_visibility_changed();

protected:
	static void _bind_methods();
	void _notification(int p_what);

private:
	/// Section header row spanning both grid columns.
	void add_section(godot::GridContainer *p_grid, const godot::String &p_title);
	godot::Label *add_row_label(godot::GridContainer *p_grid, const godot::String &p_label);
	godot::LineEdit *add_string_row(godot::GridContainer *p_grid, const godot::String &p_label, const char *p_setting, bool p_paths);
	godot::CheckBox *add_bool_row(godot::GridContainer *p_grid, const godot::String &p_label, const char *p_setting);
	godot::ColorPickerButton *add_color_row(godot::GridContainer *p_grid, const godot::String &p_label, const char *p_setting);
	godot::SpinBox *add_threshold_row(godot::GridContainer *p_grid, const godot::String &p_label, const char *p_setting);

	std::vector<godot::Label *> section_headers;
	godot::LineEdit *lcov_path_edit = nullptr;
	godot::LineEdit *gdcov_path_edit = nullptr;
	godot::LineEdit *include_paths_edit = nullptr;
	godot::LineEdit *exclude_paths_edit = nullptr;
	godot::CheckBox *show_gutter_check = nullptr;
	godot::OptionButton *view_mode_option = nullptr;
	godot::CheckBox *show_hit_counts_check = nullptr;
	godot::ColorPickerButton *color_covered_picker = nullptr;
	godot::ColorPickerButton *color_partial_picker = nullptr;
	godot::ColorPickerButton *color_uncovered_picker = nullptr;
	godot::SpinBox *threshold_good_spin = nullptr;
	godot::SpinBox *threshold_warn_spin = nullptr;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_SETTINGS_DIALOG_H
