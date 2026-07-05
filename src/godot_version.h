// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// The running engine's Godot minor, the version a gdcov runner must match.

#ifndef GDUNIT4_COVERAGE_GODOT_VERSION_H
#define GDUNIT4_COVERAGE_GODOT_VERSION_H

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>

namespace gdunit4_coverage {

/// "<major>.<minor>" of the running engine, e.g. "4.7".
inline godot::String godot_minor_version() {
	const godot::Dictionary version_info = godot::Engine::get_singleton()->get_version_info();
	return godot::vformat("%d.%d", int64_t(version_info.get("major", 0)), int64_t(version_info.get("minor", 0)));
}

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_GODOT_VERSION_H
