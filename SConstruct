#!/usr/bin/env python
"""SCons build configuration for the gdUnit4-Coverage GDExtension.

Builds the C++ extension against godot-cpp located in .external/godot-cpp.

Usage:
    scons target=template_debug platform=windows arch=x86_64
    scons target=template_release platform=windows arch=x86_64
"""
import configparser
import os
import sys

if not os.path.isdir(".external/godot-cpp"):
    print("Error: godot-cpp not found in .external/godot-cpp")
    print("Run: git clone https://github.com/godotengine/godot-cpp.git .external/godot-cpp")
    print("Then check out the commit pinned as \"godot-cpp\".ref in .github/ci-config.json,")
    print("or run: python scripts/download_godot_source.py --cpp-only")
    sys.exit(1)

# The minimum supported Godot version: godot-cpp 10.x serves several Godot
# minors and is told which API file to bind.
env = SConscript(".external/godot-cpp/SConstruct", exports={"api_version": "4.7"})

env.Append(CPPPATH=["src/"])

# plugin.cfg is the single source of the extension version (the release
# pipeline checks the tag against it); src/coverage_settings.h reads the define.
plugin_cfg = configparser.ConfigParser()
plugin_cfg.read("addons/gdunit4_coverage/plugin.cfg", encoding="utf-8")
plugin_version = plugin_cfg.get("plugin", "version").strip('"')
env.Append(CPPDEFINES=[("GDUNIT4_COVERAGE_VERSION", '\\"{}\\"'.format(plugin_version))])

# CI builds enforce a warning-free compile: scons werror=yes.
# A cloned env keeps the flags off the godot-cpp objects, and the godot-cpp
# headers are marked external/system so their conversion warnings (C4244 & co)
# don't fail our translation units.
sources_env = env.Clone()

if ARGUMENTS.get("werror", "no") == "yes":
    godot_cpp_includes = [
        ".external/godot-cpp/include",
        ".external/godot-cpp/gen/include",
        ".external/godot-cpp/gdextension",
    ]
    if sources_env.get("is_msvc", False):
        sources_env.Append(CCFLAGS=["/W4", "/WX", "/external:W0"])
        for include in godot_cpp_includes:
            sources_env.Append(CCFLAGS=["/external:I", include])
    else:
        sources_env.Append(CCFLAGS=["-Wall", "-Wextra", "-Werror"])
        for include in godot_cpp_includes:
            sources_env.Append(CCFLAGS=["-isystem", include])
        if env["platform"] == "macos":
            # godot-cpp's GDCLASS macro (free_property_list_bind, wrapped.hpp)
            # declares a `cls` local it never uses - Apple Clang flags it as
            # -Wunused-variable at the macro's invocation site in OUR headers
            # (every GDCLASS(...) call site), so -isystem above (which only
            # suppresses diagnostics whose primary location is inside
            # godot-cpp itself) doesn't catch it. GCC/MSVC don't warn here.
            # Not our code - narrow the exception to this one warning class
            # instead of dropping -Werror on macOS entirely.
            sources_env.Append(CCFLAGS=["-Wno-unused-variable"])

# Object files go to build/obj/ instead of next to the sources. The
# .gdignore keeps the editor from importing the .obj files as 3D models.
os.makedirs("build", exist_ok=True)
if not os.path.exists("build/.gdignore"):
    open("build/.gdignore", "w").close()
sources_env.VariantDir("build/obj", "src", duplicate=False)
# Editor features, the runner, the downloader and the test support serve the
# editor and the test runs only, which load the debug library. An exported
# release game gets the coverage core alone.
with_tools = env["target"] != "template_release"
if with_tools:
    sources_env.Append(CPPDEFINES=["GDUNIT4_COVERAGE_TOOLS"])
sources = Glob("build/obj/*.cpp") + Glob("build/obj/coverage/*.cpp")
if with_tools:
    sources += Glob("build/obj/editor/*.cpp") + Glob("build/obj/integration/*.cpp")
else:
    sources += [
        source
        for source in Glob("build/obj/integration/*.cpp")
        if source.name not in ("coverage_runner.cpp", "test_support.cpp")
    ]

lib_name = "libgdunit4_coverage"
output_dir = "addons/gdunit4_coverage/bin"

if env["platform"] == "macos":
    library = sources_env.SharedLibrary(
        "{}/{}.{}.{}.framework/{}.{}.{}".format(
            output_dir, lib_name, env["platform"], env["target"],
            lib_name, env["platform"], env["target"],
        ),
        source=sources,
    )
else:
    library = sources_env.SharedLibrary(
        "{}/{}{}{}".format(output_dir, lib_name, env["suffix"], env["SHLIBSUFFIX"]),
        source=sources,
    )

Default(library)
