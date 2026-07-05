// Copyright (c) 2026 Mike Schulze
// MIT License - See LICENSE file in the repository root for full license text

#include "gdcov_runner_setting.h"

#include "coverage_settings.h"

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/editor_paths.hpp>
#include <godot_cpp/classes/editor_settings.hpp>
#include <godot_cpp/classes/global_constants.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace gdunit4_coverage {

namespace {

godot::Ref<godot::EditorSettings> editor_settings() {
	godot::EditorInterface *editor = godot::EditorInterface::get_singleton();
	return editor != nullptr ? editor->get_editor_settings() : godot::Ref<godot::EditorSettings>();
}

bool save_project_settings() {
	const godot::Error error = godot::ProjectSettings::get_singleton()->save();
	if (error != godot::OK) {
		godot::UtilityFunctions::push_warning(godot::vformat("gdUnit4 Coverage: could not save the project settings: %s",
				godot::UtilityFunctions::error_string(error)));
		return false;
	}
	return true;
}

} // namespace

void GdcovRunnerSetting::register_settings() {
	const godot::Ref<godot::EditorSettings> config = editor_settings();
	if (config.is_null()) {
		return;
	}
	if (!config->has_setting(settings::RUNNER_PATH)) {
		config->set_setting(settings::RUNNER_PATH, godot::String());
	}
	config->set_initial_value(settings::RUNNER_PATH, godot::String(), false);
	godot::Dictionary info;
	info["name"] = settings::RUNNER_PATH;
	info["type"] = godot::Variant::STRING;
	info["hint"] = godot::PROPERTY_HINT_GLOBAL_FILE;
	info["hint_string"] = godot::String();
	config->add_property_info(info);

	if (!config->has_setting(settings::MANIFEST_URL)) {
		config->set_setting(settings::MANIFEST_URL, godot::String(settings::DEFAULT_MANIFEST_URL));
	}
	config->set_initial_value(settings::MANIFEST_URL, godot::String(settings::DEFAULT_MANIFEST_URL), false);
}

godot::String GdcovRunnerSetting::get_path() {
	const godot::Ref<godot::EditorSettings> config = editor_settings();
	if (config.is_null() || !config->has_setting(settings::RUNNER_PATH)) {
		return godot::String();
	}
	return config->get_setting(settings::RUNNER_PATH);
}

void GdcovRunnerSetting::set_path(const godot::String &p_path) {
	const godot::Ref<godot::EditorSettings> config = editor_settings();
	if (config.is_valid()) {
		config->set_setting(settings::RUNNER_PATH, p_path);
	}
}

godot::String GdcovRunnerSetting::get_manifest_url() {
	const godot::Ref<godot::EditorSettings> config = editor_settings();
	if (config.is_null() || !config->has_setting(settings::MANIFEST_URL)) {
		return settings::DEFAULT_MANIFEST_URL;
	}
	return config->get_setting(settings::MANIFEST_URL);
}

void GdcovRunnerSetting::migrate_project_settings() {
	godot::ProjectSettings *project_settings = godot::ProjectSettings::get_singleton();
	if (project_settings->has_setting(settings::MANIFEST_URL)) {
		// Not taken over: the editor setting decides where gdcov comes from.
		const godot::String legacy_url = project_settings->get_setting(settings::MANIFEST_URL, godot::String());
		project_settings->clear(settings::MANIFEST_URL);
		if (legacy_url != settings::DEFAULT_MANIFEST_URL) {
			godot::UtilityFunctions::push_warning(godot::vformat(
					"gdUnit4 Coverage: ignored and removed the project setting '%s' ('%s') - the gdcov download source is an editor setting now (Editor Settings > Gdunit4 Coverage > Runner > Manifest Url).",
					settings::MANIFEST_URL, legacy_url));
		}
		save_project_settings();
	}
	if (!project_settings->has_setting(settings::RUNNER_PATH)) {
		return;
	}
	const godot::String legacy_path = project_settings->get_setting(settings::RUNNER_PATH, godot::String());
	if (get_path().is_empty() && !legacy_path.is_empty()) {
		set_path(project_settings->globalize_path(legacy_path));
	}
	project_settings->clear(settings::RUNNER_PATH);
	if (!save_project_settings()) {
		return;
	}
	godot::UtilityFunctions::print(godot::vformat(
			"gdUnit4 Coverage: moved the gdcov path '%s' from the project settings to the editor settings.", legacy_path));
}

godot::String GdcovRunnerSetting::install_dir() {
	godot::EditorInterface *editor = godot::EditorInterface::get_singleton();
	godot::EditorPaths *paths = editor != nullptr ? editor->get_editor_paths() : nullptr;
	return paths != nullptr ? paths->get_data_dir().path_join("gdunit4_coverage").path_join("gdcov") + "/" : godot::String();
}

} // namespace gdunit4_coverage
