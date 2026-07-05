// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Finds the GDScript files coverage tracks below a res:// directory.

#ifndef GDUNIT4_COVERAGE_SCRIPT_SCANNER_H
#define GDUNIT4_COVERAGE_SCRIPT_SCANNER_H

#include "coverage/collector.h"

#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdunit4_coverage {

class ScriptScanner {
public:
	/// The res:// paths of the .gd files below p_dir that p_collector tracks.
	/// Skips directories matching an exclude filter, directories with a
	/// .gdignore file and nested projects (their own project.godot), like the
	/// editor does. Linked directories are followed once each, so a link
	/// cycle ends the descent.
	static godot::PackedStringArray tracked_scripts(const godot::String &p_dir, const CoverageCollector &p_collector);
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_SCRIPT_SCANNER_H
