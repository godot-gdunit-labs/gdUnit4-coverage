// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text
//
// The gdcov runner location and its download source. Both are editor
// settings, not project settings: the binary depends on the machine and its
// OS, so it must not travel with the project into version control, and the
// download source decides which program the editor installs and runs, so a
// project opened from elsewhere must not be able to change it. The "Setup
// Coverage Runner" command installs gdcov into the editor's data directory,
// shared by all projects.

#ifndef GDUNIT4_COVERAGE_GDCOV_RUNNER_SETTING_H
#define GDUNIT4_COVERAGE_GDCOV_RUNNER_SETTING_H

#include <godot_cpp/variant/string.hpp>

namespace gdunit4_coverage {

class GdcovRunnerSetting {
public:
	/// Registers the editor settings settings::RUNNER_PATH (with its file
	/// picker hint) and settings::MANIFEST_URL.
	static void register_settings();
	/// The configured gdcov binary, empty when unset or outside the editor.
	static godot::String get_path();
	static void set_path(const godot::String &p_path);
	/// The manifest.json location the download command reads, the official
	/// release manifest unless overridden in the editor settings.
	static godot::String get_manifest_url();
	/// Moves a gdcov path left in the project settings by older versions into
	/// the editor setting (unless one is set already) and removes it from the
	/// project. A res:// path is globalized on the way. A manifest URL left in
	/// the project settings is removed without being taken over.
	static void migrate_project_settings();
	/// <editor data dir>/gdunit4_coverage/gdcov/ - where the download goes,
	/// empty outside the editor.
	static godot::String install_dir();
};

} // namespace gdunit4_coverage

#endif // GDUNIT4_COVERAGE_GDCOV_RUNNER_SETTING_H
