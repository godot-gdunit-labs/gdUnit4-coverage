// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// GdUnitEvent type ids, read from the installed gdUnit4 version.

#ifndef GDUNIT4_COVERAGE_GDUNIT4_EVENTS_H
#define GDUNIT4_COVERAGE_GDUNIT4_EVENTS_H

#include "gdunit4_contract.h"

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cstdint>

namespace gdunit4_coverage {
namespace gdunit4 {

/// The value of a GdUnitEvent type constant (e.g. "SESSION_CLOSE"), or
/// p_default when the installed gdUnit4 has no such integer constant.
inline int64_t load_event_type(const char *p_constant, int64_t p_default) {
	const godot::Ref<godot::Resource> event_script = godot::ResourceLoader::get_singleton()->load(EVENT_SCRIPT);
	if (event_script.is_null()) {
		return p_default;
	}
	const godot::Variant value = event_script->get(p_constant);
	return value.get_type() == godot::Variant::INT ? int64_t(value) : p_default;
}

} // namespace gdunit4
} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_GDUNIT4_EVENTS_H
