// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "coverage_script_decorator.h"

#include "coverage/line_analyzer.h"
#include "coverage_settings.h"

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/font.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/script_editor.hpp>
#include <godot_cpp/classes/text_edit.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <iterator>

namespace gdunit4_coverage {

namespace {

constexpr const char *GUTTER_NAME = "gdunit4_coverage";
// Line backgrounds use the configured colors dimmed to keep the code readable.
constexpr float LINE_BACKGROUND_ALPHA_FACTOR = 0.35f;
// CodeEdit metadata: the line background colors set last, and one tinted line
// with its color that shows whether they are still in place.
constexpr const char *META_LINE_COLORS = "_gdunit4_coverage_line_colors";
constexpr const char *META_LINE_SENTINEL = "_gdunit4_coverage_line_sentinel";

bool is_own_line_color(const godot::Color &p_color, const godot::Array &p_own_colors) {
	return p_color.a == 0.0f || p_own_colors.has(p_color);
}

godot::ScriptEditor *editor_script_editor() {
	return godot::EditorInterface::get_singleton()->get_script_editor();
}

} // namespace

void GdUnit4CoverageScriptDecorator::attach() {
	refresh_settings();
	godot::ProjectSettings::get_singleton()->connect("settings_changed", godot::Callable(this, "_on_settings_changed"));
	if (editor_script_editor() != nullptr) {
		editor_script_editor()->connect("editor_script_changed", godot::Callable(this, "_on_editor_script_changed"));
	}
}

void GdUnit4CoverageScriptDecorator::detach() {
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	if (project_settings->is_connected("settings_changed", godot::Callable(this, "_on_settings_changed"))) {
		project_settings->disconnect("settings_changed", godot::Callable(this, "_on_settings_changed"));
	}
	godot::ScriptEditor *editor = editor_script_editor();
	if (editor != nullptr && editor->is_connected("editor_script_changed", godot::Callable(this, "_on_editor_script_changed"))) {
		editor->disconnect("editor_script_changed", godot::Callable(this, "_on_editor_script_changed"));
	}
	for (const uint64_t id : watched_code_edits) {
		godot::Object *code_edit = godot::ObjectDB::get_instance(id);
		if (code_edit != nullptr && code_edit->is_connected("draw", godot::Callable(this, "_on_code_edit_draw").bind(code_edit))) {
			code_edit->disconnect("draw", godot::Callable(this, "_on_code_edit_draw").bind(code_edit));
		}
	}
	watched_code_edits.clear();
	clear();
}

void GdUnit4CoverageScriptDecorator::show_report(const godot::Dictionary &p_report) {
	coverage_data = p_report;
	stale_scripts.clear();
	apply_to_current_editor();
}

void GdUnit4CoverageScriptDecorator::clear() {
	coverage_data.clear();
	godot::ScriptEditor *editor = editor_script_editor();
	if (editor == nullptr) {
		return;
	}
	godot::TypedArray<godot::ScriptEditorBase> editors = editor->get_open_script_editors();
	for (int64_t i = 0; i < editors.size(); i++) {
		godot::ScriptEditorBase *script_editor_base = godot::Object::cast_to<godot::ScriptEditorBase>(editors[i]);
		if (script_editor_base == nullptr) {
			continue;
		}
		godot::CodeEdit *code_edit = godot::Object::cast_to<godot::CodeEdit>(script_editor_base->get_base_editor());
		if (code_edit != nullptr) {
			remove_coverage_gutter(code_edit);
			clear_line_backgrounds(code_edit);
		}
	}
}

void GdUnit4CoverageScriptDecorator::_on_editor_script_changed(godot::Object *p_script) {
	if (coverage_data.is_empty()) {
		return;
	}
	godot::ScriptEditor *script_editor = godot::EditorInterface::get_singleton()->get_script_editor();
	if (script_editor == nullptr) {
		return;
	}
	apply_to_editor(script_editor->get_current_editor(), godot::Object::cast_to<godot::Script>(p_script));
}

void GdUnit4CoverageScriptDecorator::_on_settings_changed() {
	refresh_settings();
	if (!coverage_data.is_empty()) {
		apply_to_current_editor();
	}
}

void GdUnit4CoverageScriptDecorator::refresh_settings() {
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	color_covered = project_settings->get_setting(settings::COLOR_COVERED, settings::DEFAULT_COLOR_COVERED);
	color_uncovered = project_settings->get_setting(settings::COLOR_UNCOVERED, settings::DEFAULT_COLOR_UNCOVERED);
	color_partial = project_settings->get_setting(settings::COLOR_PARTIAL, settings::DEFAULT_COLOR_PARTIAL);
	view_mode = project_settings->get_setting(settings::VIEW_MODE, settings::VIEW_MODE_GUTTER_ONLY);
	show_hit_counts = project_settings->get_setting(settings::SHOW_HIT_COUNTS, false);
}

void GdUnit4CoverageScriptDecorator::_draw_coverage_gutter(int64_t p_line, int64_t p_gutter, const godot::Rect2 &p_region, godot::Object *p_text_edit) {
	godot::TextEdit *text_edit = godot::Object::cast_to<godot::TextEdit>(p_text_edit);
	if (text_edit == nullptr) {
		return;
	}
	const godot::Variant metadata = text_edit->get_line_gutter_metadata(static_cast<int32_t>(p_line), static_cast<int32_t>(p_gutter));
	if (metadata.get_type() != godot::Variant::DICTIONARY) {
		// Line without coverage information (comment, blank, ...).
		return;
	}
	const godot::Dictionary line_info = metadata;
	const int64_t hit_count = line_info.get("hits", 0);
	const bool is_partial = line_info.get("partial", false);
	// Continuation lines of a multiline statement inherit the statement's
	// color but never display a hit count of their own.
	const bool is_continuation = line_info.get("continuation", false);
	text_edit->draw_rect(p_region, is_partial ? color_partial : (hit_count > 0 ? color_covered : color_uncovered));
	if (!show_hit_counts || hit_count <= 0 || is_continuation) {
		return;
	}
	const godot::Ref<godot::Font> font = text_edit->get_theme_font("font");
	if (font.is_null()) {
		return;
	}
	const int32_t font_size = text_edit->get_theme_font_size("font_size");
	const godot::Color font_color = text_edit->get_theme_color("font_color");
	const godot::Vector2 position(p_region.position.x,
			p_region.position.y + (p_region.size.y - font->get_height(font_size)) / 2.0f + font->get_ascent(font_size));
	text_edit->draw_string(font, position, godot::String::num_int64(hit_count),
			godot::HORIZONTAL_ALIGNMENT_RIGHT, p_region.size.x - 2.0f, font_size, font_color);
}

void GdUnit4CoverageScriptDecorator::apply_to_current_editor() {
	godot::ScriptEditor *script_editor = godot::EditorInterface::get_singleton()->get_script_editor();
	if (script_editor == nullptr) {
		return;
	}
	apply_to_editor(script_editor->get_current_editor(), script_editor->get_current_script());
}

void GdUnit4CoverageScriptDecorator::apply_to_editor(godot::ScriptEditorBase *p_editor, const godot::Ref<godot::Script> &p_script) {
	if (p_editor == nullptr) {
		return;
	}
	godot::CodeEdit *code_edit = godot::Object::cast_to<godot::CodeEdit>(p_editor->get_base_editor());
	if (code_edit == nullptr) {
		return;
	}
	if (p_script.is_null() || !coverage_data.has(p_script->get_path())) {
		remove_coverage_gutter(code_edit);
		clear_line_backgrounds(code_edit);
		return;
	}
	const godot::Dictionary script_data = coverage_data[p_script->get_path()];
	const godot::Dictionary lines = script_data.get("lines", godot::Dictionary());
	// The report addresses lines by number: once the script's executable lines
	// moved, its colors would land on the wrong code.
	if (!GdScriptLineAnalyzer::matches_report_lines(code_edit->get_text(), lines.keys())) {
		remove_coverage_gutter(code_edit);
		clear_line_backgrounds(code_edit);
		if (stale_scripts.insert(p_script->get_path()).second) {
			godot::UtilityFunctions::print(godot::vformat(
					"gdUnit4 Coverage: the coverage of '%s' is not shown, the script changed since the coverage run. Run the tests with coverage again.",
					p_script->get_path()));
		}
		return;
	}
	const godot::Dictionary functions = script_data.get("functions", godot::Dictionary());
	const godot::Dictionary branches = script_data.get("branches", godot::Dictionary());

	// Merged per-line display data: DA line hits, plus function declaration
	// lines showing the FNDA call count (declarations never carry DA records).
	godot::Dictionary display_hits = lines.duplicate();
	const godot::Array function_entries = functions.values();
	for (int64_t i = 0; i < function_entries.size(); i++) {
		const godot::Dictionary function = function_entries[i];
		const int64_t declaration_line = function.get("line", 0);
		if (declaration_line > 0 && !display_hits.has(declaration_line)) {
			display_hits[declaration_line] = function.get("calls", 0);
		}
	}
	// Branch lines where some but not all arms were taken -> partial color.
	godot::Dictionary partial_lines;
	const godot::Array branch_lines = branches.keys();
	for (int64_t i = 0; i < branch_lines.size(); i++) {
		const int64_t branch_line = branch_lines[i];
		if (int64_t(lines.get(branch_line, 0)) <= 0) {
			continue; // Never executed - plain uncovered.
		}
		const godot::PackedInt64Array taken = branches[branch_line];
		for (int64_t arm = 0; arm < taken.size(); arm++) {
			if (taken[arm] == 0) {
				partial_lines[branch_line] = true;
				break;
			}
		}
	}

	const bool with_gutter = view_mode != settings::VIEW_MODE_LINES_ONLY;
	const bool with_line_colors = view_mode != settings::VIEW_MODE_GUTTER_ONLY;

	int32_t gutter = -1;
	if (with_gutter) {
		// Size the gutter for the widest hit count actually displayed.
		int64_t max_hits = 0;
		if (show_hit_counts) {
			const godot::Array hit_values = display_hits.values();
			for (int64_t i = 0; i < hit_values.size(); i++) {
				const int64_t value = hit_values[i];
				if (value > max_hits) {
					max_hits = value;
				}
			}
		}
		gutter = ensure_coverage_gutter(code_edit);
		code_edit->set_gutter_width(gutter, coverage_gutter_width(code_edit, max_hits));
	} else {
		remove_coverage_gutter(code_edit);
	}

	godot::Color background_covered = color_covered;
	godot::Color background_uncovered = color_uncovered;
	godot::Color background_partial = color_partial;
	background_covered.a *= LINE_BACKGROUND_ALPHA_FACTOR;
	background_uncovered.a *= LINE_BACKGROUND_ALPHA_FACTOR;
	background_partial.a *= LINE_BACKGROUND_ALPHA_FACTOR;
	const godot::Color background_none(0, 0, 0, 0);
	// Colors of a previous apply count as ours too, so a changed color setting
	// replaces them; any other color belongs to the script editor (warnings,
	// errors, folded regions) and stays.
	godot::Array own_colors = code_edit->get_meta(META_LINE_COLORS, godot::Array());
	own_colors.push_back(background_covered);
	own_colors.push_back(background_uncovered);
	own_colors.push_back(background_partial);
	int32_t sentinel_line = -1;
	godot::Color sentinel_color;

	// Continuation lines of a multiline statement carry no own coverage record
	// (the VM attributes the whole statement to its first line) - tint them
	// with the statement's color for visual grouping, without a hit count.
	const godot::PackedInt32Array continuations = GdScriptLineAnalyzer::continuation_starts(code_edit->get_text());

	for (int32_t line = 0; line < code_edit->get_line_count(); line++) {
		// LCOV records are 1-based.
		godot::Variant hits = display_hits.get(line + 1, godot::Variant());
		bool is_partial = partial_lines.has(line + 1);
		bool is_continuation = false;
		if (hits.get_type() != godot::Variant::INT && line < continuations.size() && continuations[line] > 0) {
			const int64_t statement_line = continuations[line];
			hits = display_hits.get(statement_line, godot::Variant());
			is_partial = partial_lines.has(statement_line);
			is_continuation = true;
		}
		const bool has_coverage = hits.get_type() == godot::Variant::INT;
		if (with_gutter) {
			godot::Variant metadata;
			if (has_coverage) {
				godot::Dictionary line_info;
				line_info["hits"] = hits;
				line_info["partial"] = is_partial;
				line_info["continuation"] = is_continuation;
				metadata = line_info;
			}
			code_edit->set_line_gutter_metadata(line, gutter, metadata);
		}
		if (!is_own_line_color(code_edit->get_line_background_color(line), own_colors)) {
			continue;
		}
		if (with_line_colors && has_coverage) {
			const godot::Color &covered_color = int64_t(hits) > 0 ? background_covered : background_uncovered;
			const godot::Color &background = is_partial ? background_partial : covered_color;
			code_edit->set_line_background_color(line, background);
			if (sentinel_line < 0) {
				sentinel_line = line;
				sentinel_color = background;
			}
		} else {
			code_edit->set_line_background_color(line, background_none);
		}
	}
	if (sentinel_line >= 0) {
		godot::Array applied_colors;
		applied_colors.push_back(background_covered);
		applied_colors.push_back(background_uncovered);
		applied_colors.push_back(background_partial);
		code_edit->set_meta(META_LINE_COLORS, applied_colors);
		godot::Array sentinel;
		sentinel.push_back(sentinel_line);
		sentinel.push_back(sentinel_color);
		code_edit->set_meta(META_LINE_SENTINEL, sentinel);
		watch_line_backgrounds(code_edit);
	} else {
		code_edit->remove_meta(META_LINE_COLORS);
		code_edit->remove_meta(META_LINE_SENTINEL);
	}
	code_edit->queue_redraw();
}

void GdUnit4CoverageScriptDecorator::watch_line_backgrounds(godot::CodeEdit *p_code_edit) {
	for (auto it = watched_code_edits.begin(); it != watched_code_edits.end();) {
		it = godot::ObjectDB::get_instance(*it) == nullptr ? watched_code_edits.erase(it) : std::next(it);
	}
	if (!watched_code_edits.insert(p_code_edit->get_instance_id()).second) {
		return;
	}
	p_code_edit->connect("draw", godot::Callable(this, "_on_code_edit_draw").bind(p_code_edit));
}

void GdUnit4CoverageScriptDecorator::_on_code_edit_draw(godot::Object *p_code_edit) {
	godot::CodeEdit *code_edit = godot::Object::cast_to<godot::CodeEdit>(p_code_edit);
	if (code_edit == nullptr || !code_edit->has_meta(META_LINE_SENTINEL)) {
		return;
	}
	const godot::Array sentinel = code_edit->get_meta(META_LINE_SENTINEL);
	const int32_t line = sentinel[0];
	if (line < code_edit->get_line_count() && code_edit->get_line_background_color(line) == godot::Color(sentinel[1])) {
		return;
	}
	// Re-applied after this draw: changing line colors inside it would
	// request the next redraw while drawing.
	code_edit->remove_meta(META_LINE_SENTINEL);
	call_deferred("_reapply_line_backgrounds", code_edit->get_instance_id());
}

void GdUnit4CoverageScriptDecorator::_reapply_line_backgrounds(uint64_t p_code_edit_id) {
	const godot::CodeEdit *code_edit = godot::Object::cast_to<godot::CodeEdit>(godot::ObjectDB::get_instance(p_code_edit_id));
	godot::ScriptEditor *script_editor = godot::EditorInterface::get_singleton()->get_script_editor();
	if (code_edit == nullptr || script_editor == nullptr || coverage_data.is_empty()) {
		return;
	}
	// A script editor in the background is re-applied when it is shown.
	godot::ScriptEditorBase *current = script_editor->get_current_editor();
	if (current != nullptr && current->get_base_editor() == code_edit) {
		apply_to_editor(current, script_editor->get_current_script());
	}
}

int32_t GdUnit4CoverageScriptDecorator::coverage_gutter_width(godot::CodeEdit *p_code_edit, int64_t p_max_hits) const {
	const float editor_scale = godot::EditorInterface::get_singleton()->get_editor_scale();
	const int32_t slim_width = godot::Math::max(3, static_cast<int32_t>(4.0f * editor_scale));
	if (!show_hit_counts || p_max_hits <= 0) {
		return slim_width;
	}
	// Wide enough for the largest hit count of this script.
	const godot::Ref<godot::Font> font = p_code_edit->get_theme_font("font");
	const int32_t font_size = p_code_edit->get_theme_font_size("font_size");
	if (font.is_null()) {
		return static_cast<int32_t>(32.0f * editor_scale);
	}
	const godot::String widest = godot::String::num_int64(p_max_hits);
	const int32_t width = static_cast<int32_t>(font->get_string_size(widest, godot::HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x + 6.0f * editor_scale);
	return godot::Math::max(slim_width, width);
}

int32_t GdUnit4CoverageScriptDecorator::ensure_coverage_gutter(godot::CodeEdit *p_code_edit) {
	for (int32_t i = 0; i < p_code_edit->get_gutter_count(); i++) {
		if (p_code_edit->get_gutter_name(i) == godot::String(GUTTER_NAME)) {
			return i;
		}
	}
	p_code_edit->add_gutter();
	const int32_t gutter = p_code_edit->get_gutter_count() - 1;
	p_code_edit->set_gutter_name(gutter, GUTTER_NAME);
	p_code_edit->set_gutter_type(gutter, godot::TextEdit::GUTTER_TYPE_CUSTOM);
	// The width is set by apply_to_editor - it depends on the hit count mode.
	p_code_edit->set_gutter_draw(gutter, true);
	p_code_edit->set_gutter_custom_draw(gutter, godot::Callable(this, "_draw_coverage_gutter").bind(p_code_edit));
	return gutter;
}

void GdUnit4CoverageScriptDecorator::remove_coverage_gutter(godot::CodeEdit *p_code_edit) {
	for (int32_t i = 0; i < p_code_edit->get_gutter_count(); i++) {
		if (p_code_edit->get_gutter_name(i) == godot::String(GUTTER_NAME)) {
			p_code_edit->remove_gutter(i);
			return;
		}
	}
}

void GdUnit4CoverageScriptDecorator::clear_line_backgrounds(godot::CodeEdit *p_code_edit) {
	if (!p_code_edit->has_meta(META_LINE_COLORS)) {
		return;
	}
	const godot::Array own_colors = p_code_edit->get_meta(META_LINE_COLORS);
	const godot::Color background_none(0, 0, 0, 0);
	for (int32_t line = 0; line < p_code_edit->get_line_count(); line++) {
		if (is_own_line_color(p_code_edit->get_line_background_color(line), own_colors)) {
			p_code_edit->set_line_background_color(line, background_none);
		}
	}
	p_code_edit->remove_meta(META_LINE_COLORS);
	p_code_edit->remove_meta(META_LINE_SENTINEL);
}

void GdUnit4CoverageScriptDecorator::_bind_methods() {
	godot::ClassDB::bind_method(godot::D_METHOD("_on_editor_script_changed", "script"), &GdUnit4CoverageScriptDecorator::_on_editor_script_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_settings_changed"), &GdUnit4CoverageScriptDecorator::_on_settings_changed);
	godot::ClassDB::bind_method(godot::D_METHOD("_on_code_edit_draw", "code_edit"), &GdUnit4CoverageScriptDecorator::_on_code_edit_draw);
	godot::ClassDB::bind_method(godot::D_METHOD("_reapply_line_backgrounds", "code_edit_id"), &GdUnit4CoverageScriptDecorator::_reapply_line_backgrounds);
	godot::ClassDB::bind_method(godot::D_METHOD("_draw_coverage_gutter", "line", "gutter", "region", "text_edit"), &GdUnit4CoverageScriptDecorator::_draw_coverage_gutter);
}

} // namespace gdunit4_coverage
