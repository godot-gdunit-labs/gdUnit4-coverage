#!/usr/bin/env python3
"""
Builds the gdUnit4 Coverage GDExtension with SCons.

A thin wrapper around the root SConstruct: it checks that godot-cpp is checked
out in .external/godot-cpp, picks the host platform, and runs scons from the
repository root. The library lands in addons/gdunit4_coverage/bin/.

Usage:
    python scripts/build.py                            # template_debug, host platform
    python scripts/build.py --target template_release  # runtime-only library
    python scripts/build.py --arch arm64 --jobs 6
    python scripts/build.py --clean                    # scons --clean
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
GODOT_CPP_DIR = PROJECT_ROOT / ".external" / "godot-cpp"

HOST_PLATFORMS = {
    "Windows": "windows",
    "Linux": "linux",
    "Darwin": "macos",
}


def host_arch() -> str:
    machine = platform.machine().lower()
    if machine in ("arm64", "aarch64"):
        return "arm64"
    return "x86_64"


def main() -> int:
    parser = argparse.ArgumentParser(description="Build the gdUnit4 Coverage GDExtension")
    parser.add_argument(
        "--target",
        choices=["template_debug", "template_release"],
        default="template_debug",
        help="template_debug includes the editor features (default), template_release is runtime only",
    )
    parser.add_argument(
        "--platform",
        choices=["windows", "linux", "macos"],
        default=HOST_PLATFORMS.get(platform.system()),
        help="target platform (default: host platform)",
    )
    parser.add_argument("--arch", help="target architecture (default: universal on macOS, else the host architecture)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count(), help="parallel compile jobs (default: CPU count)")
    parser.add_argument("--clean", action="store_true", help="remove the build output instead of building")
    args = parser.parse_args()

    if args.platform is None:
        print(f"Error: unsupported host platform '{platform.system()}', pass --platform", file=sys.stderr)
        return 1
    if args.arch is None:
        # The .gdextension manifest has arch-less macOS entries: one universal library.
        args.arch = "universal" if args.platform == "macos" else host_arch()
    if shutil.which("scons") is None:
        print("Error: scons not found, install it with 'pip install scons'", file=sys.stderr)
        return 1
    if not (GODOT_CPP_DIR / "SConstruct").exists():
        print(f"Error: godot-cpp not found at {GODOT_CPP_DIR}", file=sys.stderr)
        print("Check it out with: python scripts/download_godot_source.py --cpp-only", file=sys.stderr)
        return 1

    command = [
        "scons",
        f"target={args.target}",
        f"platform={args.platform}",
        f"arch={args.arch}",
        f"-j{args.jobs}",
    ]
    if args.clean:
        command.append("--clean")

    print("Running:", " ".join(command), flush=True)
    return subprocess.run(command, cwd=PROJECT_ROOT).returncode


if __name__ == "__main__":
    sys.exit(main())
