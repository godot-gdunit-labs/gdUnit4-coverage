// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Mapping between script paths and the LCOV "SF:" source file paths, shared
// by the reporter and the parser.

#ifndef GDUNIT4_COVERAGE_LCOV_PATHS_H
#define GDUNIT4_COVERAGE_LCOV_PATHS_H

#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdunit4_coverage {

/// The "SF:" path of a script: res:// and user:// paths are globalized to OS
/// paths, so external LCOV tools find the files.
inline godot::String lcov_source_file(const godot::String &p_script_path) {
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	if (settings != nullptr && (p_script_path.begins_with("res://") || p_script_path.begins_with("user://"))) {
		return settings->globalize_path(p_script_path);
	}
	return p_script_path;
}

/// The script path of an "SF:" value: localized back to res:// where the file
/// lies inside the project, so it matches how the editor addresses scripts.
inline godot::String lcov_script_path(const godot::String &p_source_file) {
	const godot::String source_file = p_source_file.replace("\\", "/");
	godot::ProjectSettings *settings = godot::ProjectSettings::get_singleton();
	return settings != nullptr ? settings->localize_path(source_file) : source_file;
}

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_LCOV_PATHS_H
