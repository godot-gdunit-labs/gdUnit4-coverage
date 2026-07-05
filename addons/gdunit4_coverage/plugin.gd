@tool
extends EditorPlugin
## Editor plugin entry point of gdUnit4-Coverage.
##
## Responsibilities:
## - verify the native extension is loaded and host its editor integration
##   (GdUnit4CoverageEditorIntegration) as a child while this plugin is enabled, so
##   disabling the plugin in Project Settings > Plugins removes the coverage
##   panel, gutter and commands as well
## - register the coverage test session hook with gdUnit4 and remove it again
##   when the plugin is disabled (the hook setting is a typed
##   Dictionary[String, bool], so it is kept in GDScript)
##
## Everything else lives in the native extension: the coverage run commands,
## the tool menu entry, the Command Palette entries, the inspector popup
## injection and the script editor / FileSystem context menus are implemented
## by GdUnit4CoverageEditorIntegration + GdUnit4CoverageCommands.
## The commands drive the native GdUnit4CoverageRunner, which
## reproduces gdUnit4's editor test run on the gdcov binary - the runner
## streams its events back over gdUnit4's TCP server, so the inspector and
## console update live.

const HOOK_PATH := "res://addons/gdunit4_coverage/GdUnit4CoverageTestSessionHook.gd"
# Hook path of earlier versions, replaced by HOOK_PATH on registration.
const LEGACY_HOOK_PATH := "res://addons/gdunit4_coverage/GdUnitCoverageTestSessionHook.gd"
const GDUNIT4_PLUGIN := "res://addons/gdUnit4/plugin.cfg"
const NATIVE_INTEGRATION_CLASS := &"GdUnit4CoverageEditorIntegration"
# Storage key used by GdUnitSettings (GdUnitSettings.SESSION_HOOKS).
const SESSION_HOOKS_SETTING := "gdunit4/hooks/session_hooks"

var _native_integration: Node


func _enter_tree() -> void:
	if GdUnit4CoverageApi.is_available() and ClassDB.can_instantiate(NATIVE_INTEGRATION_CLASS):
		_native_integration = ClassDB.instantiate(NATIVE_INTEGRATION_CLASS)
		add_child(_native_integration)
	else:
		push_warning("gdUnit4 Coverage: native GDExtension is not loaded. Reinstall the addon, or build the extension with 'scons target=template_debug' when working from source.")
	_register_session_hook()


func _exit_tree() -> void:
	if is_instance_valid(_native_integration):
		remove_child(_native_integration)
		_native_integration.free()
	_native_integration = null


func _disable_plugin() -> void:
	_unregister_session_hook()


func _register_session_hook() -> void:
	if not FileAccess.file_exists(GDUNIT4_PLUGIN):
		push_warning("gdUnit4 Coverage: gdUnit4 addon not found, session hook not registered.")
		return

	# gdUnit4 persists session hooks in the project settings and loads them
	# in the test runner process, so a one-time registration is sufficient.
	# The setting is written directly because GdUnitSettings may not have
	# created its properties yet at plugin load time.
	var hooks := _session_hooks()
	if hooks.has(HOOK_PATH) and not hooks.has(LEGACY_HOOK_PATH):
		return
	hooks.erase(LEGACY_HOOK_PATH)
	hooks[HOOK_PATH] = true
	if _save_session_hooks(hooks):
		print("gdUnit4 Coverage: session hook registered.")


func _unregister_session_hook() -> void:
	var hooks := _session_hooks()
	if not hooks.has(HOOK_PATH) and not hooks.has(LEGACY_HOOK_PATH):
		return
	hooks.erase(HOOK_PATH)
	hooks.erase(LEGACY_HOOK_PATH)
	if _save_session_hooks(hooks):
		print("gdUnit4 Coverage: session hook removed.")


func _session_hooks() -> Dictionary[String, bool]:
	var hooks: Dictionary[String, bool] = {}
	if ProjectSettings.has_setting(SESSION_HOOKS_SETTING):
		hooks.assign(ProjectSettings.get_setting(SESSION_HOOKS_SETTING))
	return hooks


func _save_session_hooks(hooks: Dictionary[String, bool]) -> bool:
	ProjectSettings.set_setting(SESSION_HOOKS_SETTING, hooks)
	var error := ProjectSettings.save()
	if error != OK:
		push_warning("gdUnit4 Coverage: cannot persist the session hook setting: %s" % error_string(error))
		return false
	return true
