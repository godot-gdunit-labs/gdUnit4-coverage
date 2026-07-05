#!/usr/bin/env python3
"""
Install the gdUnit4 addon into addons/gdUnit4/ from a pinned upstream release
tag (https://github.com/godot-gdunit-labs/gdUnit4). Mirrors how a real user
installs the addon rather than vendoring it in this repo.

Usage:
    python scripts/install_gdunit4.py
    python scripts/install_gdunit4.py --version v6.3.0
    python scripts/install_gdunit4.py --force
"""

import argparse
import io
import sys
import tarfile
import urllib.request
from pathlib import Path

# Bump this when picking up a newer gdUnit4 release. Keep in sync with the
# comment in .gitignore and the "Install gdUnit4" CI step.
GDUNIT4_VERSION = "v6.2.3"
GDUNIT4_REPO = "godot-gdunit-labs/gdUnit4"


def install(version: str, force: bool) -> bool:
    project_root = Path(__file__).parent.parent
    target_dir = project_root / "addons" / "gdUnit4"

    if target_dir.exists():
        if not force:
            print(f"addons/gdUnit4 already present, skipping (use --force to reinstall)")
            return True
        print(f"Removing existing {target_dir} (--force)")
        import shutil
        shutil.rmtree(target_dir)

    url = f"https://github.com/{GDUNIT4_REPO}/archive/refs/tags/{version}.tar.gz"
    print(f"Downloading gdUnit4 {version} from {url}")
    with urllib.request.urlopen(url) as response:
        archive_bytes = response.read()

    print(f"Extracting addons/gdUnit4 -> {target_dir}")
    with tarfile.open(fileobj=io.BytesIO(archive_bytes), mode="r:gz") as tar:
        # The tarball has a single top-level dir (e.g. gdUnit4-6.2.0/); the
        # addon lives at <top>/addons/gdUnit4/.
        top_level = tar.getnames()[0].split("/")[0]
        prefix = f"{top_level}/addons/gdUnit4/"
        members = [m for m in tar.getmembers() if m.name.startswith(prefix)]
        if not members:
            print(f"Error: no {prefix} found in the {version} tarball", file=sys.stderr)
            return False

        target_dir.parent.mkdir(parents=True, exist_ok=True)
        for member in members:
            relative = member.name[len(prefix):]
            if not relative:
                continue
            dest = target_dir / relative
            if member.isdir():
                dest.mkdir(parents=True, exist_ok=True)
            elif member.isfile():
                dest.parent.mkdir(parents=True, exist_ok=True)
                with tar.extractfile(member) as src, open(dest, "wb") as out:
                    out.write(src.read())

    print(f"Installed gdUnit4 {version} to {target_dir}")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="Install the gdUnit4 addon (pinned release)")
    parser.add_argument("--version", default=GDUNIT4_VERSION, help=f"gdUnit4 tag to install (default: {GDUNIT4_VERSION})")
    parser.add_argument("--force", action="store_true", help="Reinstall even if addons/gdUnit4 already exists")
    args = parser.parse_args()

    return 0 if install(args.version, args.force) else 1


if __name__ == "__main__":
    sys.exit(main())
