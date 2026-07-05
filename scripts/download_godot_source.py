#!/usr/bin/env python3
"""
Checks out the external sources the build needs.

- godot-cpp in .external/godot-cpp, at the commit CI pins ("godot-cpp".ref in
  .github/ci-config.json). Required to build the extension.
- The Godot engine source in godot-source/, at a release tag. Only needed to
  build the gdcov runner locally (engine-patch/build_gdcov_local.*) and to look
  up engine APIs.

Usage:
    python scripts/download_godot_source.py                  # both, Godot 4.7-stable
    python scripts/download_godot_source.py --cpp-only       # godot-cpp only
    python scripts/download_godot_source.py --version 4.7 --branch 4.7-stable
    python scripts/download_godot_source.py --force          # delete and check out again
"""

import argparse
import json
import shutil
import stat
import subprocess
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
GODOT_SOURCE_DIR = PROJECT_ROOT / "godot-source"
GODOT_CPP_DIR = PROJECT_ROOT / ".external" / "godot-cpp"
CI_CONFIG_FILE = PROJECT_ROOT / ".github" / "ci-config.json"


def run(command: list[str]) -> bool:
    print("Running:", " ".join(command), flush=True)
    return subprocess.run(command).returncode == 0


def remove_tree(path: Path) -> None:
    # git marks its pack files read-only, which shutil.rmtree cannot delete on Windows.
    def make_writable(function, failed_path, _error):
        Path(failed_path).chmod(stat.S_IWRITE)
        function(failed_path)

    if sys.version_info >= (3, 12):
        shutil.rmtree(path, onexc=make_writable)
    else:
        shutil.rmtree(path, onerror=make_writable)


def prepare_target(path: Path, force: bool) -> bool:
    """Returns True when path must be (re)checked out."""
    if not path.exists():
        return True
    if not force:
        print(f"{path} exists already, pass --force to check it out again")
        return False
    print(f"Removing {path}")
    remove_tree(path)
    return True


def pinned_godot_cpp_ref() -> str | None:
    config = json.loads(CI_CONFIG_FILE.read_text(encoding="utf-8"))
    return config.get("godot-cpp", {}).get("ref") or None


def download_godot_cpp(force: bool) -> bool:
    if not prepare_target(GODOT_CPP_DIR, force):
        return True
    ref = pinned_godot_cpp_ref()
    if ref is None:
        print(f'Error: "godot-cpp".ref not found in {CI_CONFIG_FILE}', file=sys.stderr)
        return False
    GODOT_CPP_DIR.parent.mkdir(exist_ok=True)
    return run(["git", "clone", "https://github.com/godotengine/godot-cpp.git", str(GODOT_CPP_DIR)]) and run(
        ["git", "-C", str(GODOT_CPP_DIR), "checkout", ref]
    )


def download_godot_source(branch: str, full_history: bool, force: bool) -> bool:
    if not prepare_target(GODOT_SOURCE_DIR, force):
        return True
    command = ["git", "clone", "--branch", branch, "https://github.com/godotengine/godot.git", str(GODOT_SOURCE_DIR)]
    if not full_history:
        command.insert(2, "--depth=1")
    return run(command)


def main() -> int:
    parser = argparse.ArgumentParser(description="Check out godot-cpp and the Godot engine source")
    parser.add_argument("--version", default="4.7", help="Godot version of the engine source (default: 4.7)")
    parser.add_argument("--branch", help="engine tag or branch (default: <version>-stable)")
    parser.add_argument("--full-history", action="store_true", help="clone the engine with its full history (default: shallow)")
    parser.add_argument("--cpp-only", action="store_true", help="check out godot-cpp only")
    parser.add_argument("--force", action="store_true", help="delete existing checkouts and check them out again")
    args = parser.parse_args()

    if shutil.which("git") is None:
        print("Error: git not found in PATH, install it from https://git-scm.com/", file=sys.stderr)
        return 1

    if not download_godot_cpp(args.force):
        return 1
    if not args.cpp_only and not download_godot_source(args.branch or f"{args.version}-stable", args.full_history, args.force):
        return 1

    print()
    print("Next: python scripts/build.py")
    return 0


if __name__ == "__main__":
    sys.exit(main())
