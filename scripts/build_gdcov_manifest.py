#!/usr/bin/env python3
"""Build the gdcov download manifest consumed by the in-editor
"Setup Coverage Runner" command.

Input: a directory with one subdirectory per gdcov release tag
(e.g. sums/gdcov-4.7-stable/SHA256SUMS), as downloaded from the
per-version `gdcov-<godot_version>` GitHub releases.

Output: manifest.json mapping godot version -> platform-arch -> asset
name, download url and sha256. Each asset is a zip containing the gdcov
binary plus Godot's LICENSE.txt/COPYRIGHT.txt (MIT requires
those to accompany copies of Godot Engine, which gdcov is a compiled
substantial portion of):

    {
      "schema": 1,
      "gdcov": {
        "4.7-stable": {
          "windows-x86_64": {
            "asset": "gdcov-4.7-stable-windows-x86_64.zip",
            "url": "https://github.com/<repo>/releases/download/...",
            "sha256": "..."
          }
        }
      }
    }

Every Godot version must ship a gdcov build for every platform in
REQUIRED_PLATFORMS - the in-editor downloader has no fallback for a missing
one - so an incomplete version is an error unless explicitly allowed.

Usage:
    build_gdcov_manifest.py [--allow-incomplete] <sums-root> <owner/repo> <out-file>
    build_gdcov_manifest.py --check <sums-root>
"""

import json
import re
import sys
from pathlib import Path

TAG_PREFIX = "gdcov-"
# Keep in sync with the platform table in build-coverage-runner.yml.
REQUIRED_PLATFORMS = ("linux-x86_64", "macos-arm64", "macos-x86_64", "windows-x86_64")


def parse_sums_file(path):
    """Yield (asset_name, sha256) from a SHA256SUMS file.

    Accepts both binary-mode ("hash *name") and text-mode ("hash  name")
    checksum lines.
    """
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line:
            continue
        match = re.fullmatch(r"([0-9a-fA-F]{64})\s+\*?(\S+)", line)
        if not match:
            raise ValueError(f"{path}: unparseable checksum line: {line!r}")
        yield match.group(2), match.group(1).lower()


def platform_key(asset_name, version):
    """Derive the manifest key ("<platform>-<arch>") from an asset name."""
    base = asset_name[: -len(".zip")] if asset_name.endswith(".zip") else asset_name
    match = re.fullmatch(
        rf"gdcov-{re.escape(version)}-([a-z]+)-([A-Za-z0-9_]+)", base
    )
    if not match:
        raise ValueError(
            f"asset {asset_name!r} does not match gdcov-{version}-<platform>-<arch>"
        )
    return f"{match.group(1)}-{match.group(2)}"


def missing_platforms(version, platforms):
    """The platforms required for version that are absent from platforms."""
    return [p for p in REQUIRED_PLATFORMS if p not in platforms]


def completeness_errors(manifest):
    """One message per Godot version that lacks a required platform build."""
    return [
        f"gdcov {version}: missing {', '.join(missing)} - dispatch build-coverage-runner.yml "
        f"for {version} with all platforms"
        for version, entries in manifest["gdcov"].items()
        if (missing := missing_platforms(version, entries))
    ]


def build_manifest(sums_root, repo):
    manifest = {"schema": 1, "gdcov": {}}
    tag_dirs = sorted(p for p in sums_root.iterdir() if p.is_dir())
    if not tag_dirs:
        raise ValueError(f"no release tag directories under {sums_root}")
    for tag_dir in tag_dirs:
        tag = tag_dir.name
        if not tag.startswith(TAG_PREFIX):
            raise ValueError(f"unexpected tag directory {tag!r}")
        version = tag[len(TAG_PREFIX):]
        entries = {}
        for asset_name, sha256 in parse_sums_file(tag_dir / "SHA256SUMS"):
            key = platform_key(asset_name, version)
            entries[key] = {
                "asset": asset_name,
                "url": f"https://github.com/{repo}/releases/download/{tag}/{asset_name}",
                "sha256": sha256,
            }
        if not entries:
            raise ValueError(f"{tag}: SHA256SUMS lists no assets")
        manifest["gdcov"][version] = entries
    return manifest


def main():
    args = sys.argv[1:]
    check_only = "--check" in args
    allow_incomplete = "--allow-incomplete" in args
    args = [a for a in args if a not in ("--check", "--allow-incomplete")]
    if len(args) != (1 if check_only else 3):
        print(__doc__, file=sys.stderr)
        return 2
    manifest = build_manifest(Path(args[0]), "" if check_only else args[1])
    errors = completeness_errors(manifest)
    for error in errors:
        print(f"{'warning' if allow_incomplete else 'error'}: {error}", file=sys.stderr)
    if errors and not allow_incomplete:
        return 1
    versions = {v: sorted(e) for v, e in manifest["gdcov"].items()}
    if check_only:
        print(f"complete: {versions}")
        return 0
    out_file = Path(args[2])
    out_file.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {out_file}: {versions}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
