// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "script_scanner.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>

#include <set>

namespace gdunit4_coverage {

namespace {

constexpr int MAX_DEPTH = 64;

void collect(const godot::String &p_dir, const godot::PackedStringArray &p_excludes, int p_depth, std::set<godot::String> &r_visited_links,
		godot::PackedStringArray &r_scripts) {
	if (p_depth > MAX_DEPTH) {
		return;
	}
	for (int64_t i = 0; i < p_excludes.size(); i++) {
		if (CoverageCollector::matches_filter(p_dir, p_excludes[i])) {
			return;
		}
	}
	const godot::String dir_prefix = p_dir.ends_with("/") ? p_dir : p_dir + godot::String("/");
	if (godot::FileAccess::file_exists(dir_prefix + godot::String(".gdignore"))) {
		return;
	}
	if (dir_prefix != "res://" && godot::FileAccess::file_exists(dir_prefix + godot::String("project.godot"))) {
		return;
	}

	const godot::Ref<godot::DirAccess> dir = godot::DirAccess::open(p_dir);
	if (dir.is_null()) {
		return;
	}
	dir->set_include_hidden(false);
	dir->set_include_navigational(false);
	dir->list_dir_begin();
	for (godot::String name = dir->get_next(); !name.is_empty(); name = dir->get_next()) {
		if (name.begins_with(".")) {
			continue;
		}
		const godot::String full = dir_prefix + name;
		if (!dir->current_is_dir()) {
			if (name.ends_with(".gd")) {
				r_scripts.push_back(full);
			}
			continue;
		}
		if (dir->is_link(name)) {
			const godot::String target = godot::ProjectSettings::get_singleton()->globalize_path(dir->read_link(name)).simplify_path();
			if (!r_visited_links.insert(target).second) {
				continue;
			}
		}
		collect(full, p_excludes, p_depth + 1, r_visited_links, r_scripts);
	}
	dir->list_dir_end();
}

} // namespace

godot::PackedStringArray ScriptScanner::tracked_scripts(const godot::String &p_dir, const CoverageCollector &p_collector) {
	godot::PackedStringArray scripts;
	std::set<godot::String> visited_links;
	collect(p_dir, p_collector.get_exclude_filters(), 0, visited_links, scripts);
	godot::PackedStringArray tracked;
	for (int64_t i = 0; i < scripts.size(); i++) {
		if (p_collector.is_tracked(scripts[i])) {
			tracked.push_back(scripts[i]);
		}
	}
	return tracked;
}

} // namespace gdunit4_coverage
