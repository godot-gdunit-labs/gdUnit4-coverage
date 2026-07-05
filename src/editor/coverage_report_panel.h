// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// "GdUnit Coverage" bottom-dock panel: graphical coverage report inside the editor
// (summary cards + collapsible source tree), fed by the exported LCOV report.
// Registered next to the GdUnit Console by GdUnit4CoverageEditorIntegration.

#ifndef GDUNIT4_COVERAGE_COVERAGE_REPORT_PANEL_H
#define GDUNIT4_COVERAGE_COVERAGE_REPORT_PANEL_H

#include "coverage/coverage_aggregate.h"

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/confirmation_dialog.hpp>
#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/classes/input_event.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/line_edit.hpp>
#include <godot_cpp/classes/panel_container.hpp>
#include <godot_cpp/classes/progress_bar.hpp>
#include <godot_cpp/classes/rich_text_label.hpp>
#include <godot_cpp/classes/style_box.hpp>
#include <godot_cpp/classes/texture_rect.hpp>
#include <godot_cpp/classes/tree.hpp>
#include <godot_cpp/classes/tree_item.hpp>
#include <godot_cpp/classes/v_box_container.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <cstdint>
#include <map>
#include <vector>

namespace gdunit4_coverage {

class GdUnit4CoverageSettingsDialog;

/// The Coverage bottom-dock panel.
class GdUnit4CoverageReportPanel : public godot::VBoxContainer {
	GDCLASS(GdUnit4CoverageReportPanel, godot::VBoxContainer)

public:
	/// Builds the panel UI; called once by the editor plugin after creation.
	void build_ui();

	/// Parses the configured LCOV report and rebuilds summary and tree.
	void reload_report();
	/// SESSION_CLOSE refresh: consumes the one-shot touched-scripts list a
	/// partial run left behind (settings::TOUCHED_SCRIPTS_FILE) as the
	/// last-run scope the scope button offers, then reloads. The tree keeps
	/// its scope (all tracked scripts by default); without a list (overall
	/// run) it shows all tracked scripts.
	void reload_after_session();
	/// Empties the panel back to the "no report" state and deletes the
	/// on-disk report file - partial runs merge into that running total,
	/// so clearing only the view would resurrect the old data on
	/// the next reload or merge. Emits "report_cleared" so the editor plugin
	/// also removes the coverage gutter and line colors from the script
	/// editors. The Clear button asks first (_on_clear_pressed).
	void clear_report();
	void _on_clear_pressed();

	/// Filter box change handler - narrows the tree to matching paths
	/// within the active scope.
	void _on_filter_changed(const godot::String &p_text);
	/// Scope button handler - toggles the tree between the scripts the last
	/// partial run covered and all tracked scripts of the report.
	void _on_scope_pressed();
	/// True while the tree shows only the scripts of the last partial run.
	bool is_showing_last_run() const { return show_last_run && !last_run_scripts.is_empty(); }
	/// Tree row activation (double click) - opens the script at the row line.
	void _on_item_activated();
	/// Custom cell draw of the percent column p_column: colored percentage + bar.
	void _draw_percent_cell(godot::TreeItem *p_item, const godot::Rect2 &p_rect, int64_t p_column);
	/// Column-title click: sorts by that column, ascending first - a
	/// repeated click toggles the direction.
	void _on_column_title_clicked(int64_t p_column, int64_t p_mouse_button_index);
	/// Drag handler of a column grip: the grip on a column's left edge
	/// resizes that column (dragging left widens it).
	void _on_column_grip_input(const godot::Ref<godot::InputEvent> &p_event, int64_t p_column);
	/// Keeps the grips on the column borders of the header row.
	void _update_column_grips();

	/// Run status banner above the summary cards. The report stays visible
	/// and usable while a coverage run is in progress; the cards are marked
	/// as the previous values.
	void begin_run(int64_t p_test_count, bool p_partial);
	/// One test of the running coverage run has finished.
	void advance_run();
	/// The coverage run ended; call after reload_after_session(). With an
	/// updated report the banner shows the new values and their change.
	void finish_run(bool p_report_updated);
	/// The coverage run was stopped by the user; the report is unchanged.
	void cancel_run();
	bool is_run_in_progress() const { return run_state == RUN_RUNNING; }
	/// "idle", "running", "finished" or "stopped" (E2E checks).
	godot::String get_run_state() const;
	/// Title and detail text of the banner (E2E checks).
	godot::String get_run_banner_text() const;
	int64_t get_run_test_count() const { return run_test_count; }
	int64_t get_run_tests_done() const { return run_tests_done; }
	/// The banner's Stop button: emits "stop_requested".
	void _on_stop_pressed();
	void _on_banner_close_pressed();
	void _on_banner_hide_timeout(int64_t p_generation);
	void _process(double p_delta) override;

protected:
	static void _bind_methods();

private:
	/// Empties the view to the "no report" state without touching the file
	/// and emits "report_cleared".
	void show_empty_report();

	enum RunState {
		RUN_IDLE,
		RUN_RUNNING,
		RUN_FINISHED,
		RUN_STOPPED,
	};

	struct SummaryCard {
		godot::Control *panel = nullptr;
		godot::Label *title = nullptr;
		godot::String title_text;
		godot::Label *value = nullptr;
		godot::Label *detail = nullptr;
		godot::ProgressBar *bar = nullptr;
		// Last shown values, replayed by apply_theme() on theme switches.
		double percent = 0.0;
		godot::String detail_text;
	};

	/// Applies all theme-dependent styling (card backgrounds, secondary text
	/// colors). Theme lookups only resolve once the panel is inside the tree,
	/// so this runs on NOTIFICATION_THEME_CHANGED, not in build_ui().
	void apply_theme();
	void _notification(int p_what);

	SummaryCard make_summary_card(godot::Control *p_parent, const godot::String &p_title);
	void update_summary_card(SummaryCard &p_card, double p_percent, const godot::String &p_detail);
	/// Card background following the editor theme (lifted, rounded, border).
	godot::Ref<godot::StyleBox> card_style() const;
	/// Dimmed secondary text color derived from the editor font color.
	godot::Color secondary_font_color() const;
	/// Threshold color for a coverage percentage (covered/partial/uncovered).
	godot::Color percent_color(double p_percent) const;

	void build_run_banner();
	/// Shows the banner for the current run state.
	void update_run_banner();
	/// The finished banner's detail: each metric with its change since the
	/// run started (BBCode, the change colored by direction).
	godot::String run_result_text() const;
	/// Marks the summary cards as the previous report's values (dimmed).
	void set_cards_previous(bool p_previous);
	/// Totals of the whole report, independent of scope and filter.
	CoverageAggregate report_total() const;
	/// Fill and track of the run progress bar in the editor accent color.
	void style_run_progress();
	/// Hides a finished or stopped banner after a while.
	void schedule_banner_hide();

	/// True when the script path is in the active scope (in last-run mode one
	/// of last_run_scripts) and matches the text filter (case-insensitive
	/// substring; empty text matches everything).
	bool matches_filter(const godot::String &p_path, const godot::String &p_filter_lower) const;
	/// Icon, tooltip and enabled state of the scope button for the mode.
	void update_scope_button();
	/// Recomputes the summary cards over the scripts matching p_filter (case
	/// insensitive substring on path; empty = whole report).
	void update_summary(const godot::String &p_filter);
	/// Rebuilds the source tree from the parsed report; p_filter narrows by
	/// script path (case insensitive substring).
	void populate_tree(const godot::Dictionary &p_report, const godot::String &p_filter);
	/// Returns (creating on demand, incl. all ancestors) the tree item of the
	/// given directory path - scripts nest under their real hierarchy with
	/// "res://" as the single top-level node.
	godot::TreeItem *directory_item(godot::TreeItem *p_root, const godot::String &p_directory,
			std::map<godot::String, godot::TreeItem *> &r_directory_items);
	void set_row_values(godot::TreeItem *p_item, const CoverageAggregate &p_aggregate);
	static CoverageAggregate script_aggregate(const godot::Dictionary &p_script_data);

	/// Re-applies the active column sort to every tree level. Directories
	/// always stay on top (any column, any direction); Source sorts by name
	/// (functions by declaration line), Lines/Branches by their total count
	/// and the percent columns by the percentage value.
	void apply_sort();
	void sort_children(godot::TreeItem *p_parent);
	/// Three-way row comparison in ascending order of the active column
	/// (before direction is applied).
	int64_t compare_rows(godot::TreeItem *p_first, godot::TreeItem *p_second) const;
	/// Rewrites the column titles with the active sort direction marker.
	void update_sort_indicators();
	/// Sizes the count and percent columns to their widest content (titles
	/// included). Runs after a report load; manual resizing then overrides it
	/// until the next load. The Source column takes the remaining width.
	void fit_columns();
	/// Sets a column width by user drag, keeping the Source column usable.
	void resize_column(int p_column, int p_width);

	godot::Tree *tree = nullptr;
	/// Drag handles over the header row; entry i belongs to column i + 1.
	std::vector<godot::Control *> column_grips;
	int dragging_column = -1;
	float drag_start_x = 0.0f;
	int drag_start_width = 0;
	godot::Label *report_stamp = nullptr;
	godot::LineEdit *filter_edit = nullptr;
	godot::Button *scope_button = nullptr;
	godot::Button *reload_button = nullptr;
	godot::Button *clear_button = nullptr;
	godot::ConfirmationDialog *clear_confirmation = nullptr;
	godot::Button *settings_button = nullptr;
	godot::Label *version_label = nullptr;
	GdUnit4CoverageSettingsDialog *settings_dialog = nullptr;
	SummaryCard card_overall;
	SummaryCard card_lines;
	SummaryCard card_branches;
	SummaryCard card_functions;
	godot::Dictionary current_report;
	/// Modification time of the loaded report file, empty without a report.
	godot::String report_time;
	/// Exact script paths the last partial run covered; empty after an
	/// overall run, an editor restart and clear_report().
	godot::PackedStringArray last_run_scripts;
	/// Scope of the tree chosen with the scope button: the last partial run's
	/// scripts or all tracked ones (default). Kept across runs.
	bool show_last_run = false;
	godot::PanelContainer *run_banner = nullptr;
	godot::TextureRect *run_banner_icon = nullptr;
	godot::Label *run_banner_title = nullptr;
	godot::RichTextLabel *run_banner_detail = nullptr;
	godot::ProgressBar *run_progress = nullptr;
	godot::Label *run_progress_text = nullptr;
	godot::Button *run_stop_button = nullptr;
	godot::Button *run_close_button = nullptr;
	RunState run_state = RUN_IDLE;
	bool run_partial = false;
	bool run_report_updated = false;
	int64_t run_test_count = 0;
	int64_t run_tests_done = 0;
	// Report totals when the run started, the base of the shown change.
	CoverageAggregate run_baseline;
	bool run_has_baseline = false;
	godot::String run_baseline_stamp;
	// Spinner frame of the running banner.
	double spinner_time_sec = 0.0;
	int spinner_frame = 0;
	// Invalidates pending hide timers of an earlier banner.
	int64_t banner_generation = 0;
	// Active column sort, survives reloads and filter edits (0 = Source).
	int sort_column = 0;
	bool sort_ascending = true;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_REPORT_PANEL_H
