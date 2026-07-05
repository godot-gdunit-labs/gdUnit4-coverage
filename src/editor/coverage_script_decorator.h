// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Draws a loaded coverage report into the script editor: the coverage gutter
// (optionally with hit counts) and the line background colors, following the
// visualization project settings. Owned by GdUnit4CoverageEditorIntegration.

#ifndef GDUNIT4_COVERAGE_COVERAGE_SCRIPT_DECORATOR_H
#define GDUNIT4_COVERAGE_COVERAGE_SCRIPT_DECORATOR_H

#include <godot_cpp/classes/code_edit.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/classes/script_editor_base.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>

#include <set>

namespace gdunit4_coverage {

class GdUnit4CoverageScriptDecorator : public godot::Object {
	GDCLASS(GdUnit4CoverageScriptDecorator, godot::Object)

public:
	/// Connects to the script editor and the project settings.
	void attach();
	/// Disconnects again and removes all decoration.
	void detach();

	/// Shows p_report (LcovParser::parse_file format) in the current script
	/// editor and in every script editor shown later.
	void show_report(const godot::Dictionary &p_report);
	/// Removes gutter and line colors from all open script editors.
	void clear();

	/// ScriptEditor 'editor_script_changed' signal handler.
	void _on_editor_script_changed(godot::Object *p_script);
	/// ProjectSettings 'settings_changed' signal handler - re-applies the
	/// visualization with the current settings.
	void _on_settings_changed();
	/// Custom draw callback of the coverage gutter.
	void _draw_coverage_gutter(int64_t p_line, int64_t p_gutter, const godot::Rect2 &p_region, godot::Object *p_text_edit);
	void _on_code_edit_draw(godot::Object *p_code_edit);
	void _reapply_line_backgrounds(uint64_t p_code_edit_id);

protected:
	static void _bind_methods();

private:
	void apply_to_current_editor();
	void apply_to_editor(godot::ScriptEditorBase *p_editor, const godot::Ref<godot::Script> &p_script);
	int32_t ensure_coverage_gutter(godot::CodeEdit *p_code_edit);
	/// Gutter width in pixels - slim bar, or wide enough for the largest
	/// displayed hit count.
	int32_t coverage_gutter_width(godot::CodeEdit *p_code_edit, int64_t p_max_hits) const;
	static void remove_coverage_gutter(godot::CodeEdit *p_code_edit);
	/// Clears the line backgrounds set here; the script editor's own warning,
	/// error and folded-region colors stay.
	static void clear_line_backgrounds(godot::CodeEdit *p_code_edit);
	/// The script editor repaints every line background after each script
	/// validation and drops ours: watches the CodeEdit redraws and re-applies
	/// the line colors once a tinted line lost its color.
	void watch_line_backgrounds(godot::CodeEdit *p_code_edit);
	/// Reads the visualization settings into the cached members used by the
	/// gutter draw callback.
	void refresh_settings();

	godot::Dictionary coverage_data;
	// Cached because the gutter draw callback runs per visible line on every redraw.
	godot::Color color_covered;
	godot::Color color_uncovered;
	godot::Color color_partial;
	int view_mode = 0;
	bool show_hit_counts = false;
	// CodeEdits whose draw signal watches the line backgrounds (instance ids).
	std::set<uint64_t> watched_code_edits;
	// Scripts whose outdated report was already announced since the last show_report().
	std::set<godot::String> stale_scripts;
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_COVERAGE_SCRIPT_DECORATOR_H
