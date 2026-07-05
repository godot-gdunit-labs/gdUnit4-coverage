// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// Environment switches of the editor end-to-end test (rune2e.cmd, ci-jobs.yml,
// addons/gdunit4_coverage_e2e). Unset in normal editor sessions, so the
// shipped plugin behaves as usual; see docs/development/TESTING.md.

#ifndef GDUNIT4_COVERAGE_E2E_FLAGS_H
#define GDUNIT4_COVERAGE_E2E_FLAGS_H

#include <godot_cpp/classes/os.hpp>

namespace gdunit4_coverage {
namespace e2e {

/// "1" activates the E2E driver plugin. The driver provides its own gdcov, so
/// the plugin skips the runner setup prompt.
inline constexpr const char *ENV_E2E = "GDUNIT4_COVERAGE_E2E";
/// Non-empty: the report panel is brought to front after a session so the
/// driver can take screenshots of it.
inline constexpr const char *ENV_SCREENSHOT = "GDUNIT4_COVERAGE_E2E_SCREENSHOT";

inline bool is_e2e_run() {
	return godot::OS::get_singleton()->get_environment(ENV_E2E) == "1";
}

inline bool is_screenshot_run() {
	return !godot::OS::get_singleton()->get_environment(ENV_SCREENSHOT).is_empty();
}

} // namespace e2e
} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_E2E_FLAGS_H
