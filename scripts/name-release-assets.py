"""Normalize public APK/IPA filenames to the unified ports release tag."""
import argparse
from pathlib import Path
import re


def rename_assets(directory, tag):
    if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+-ports\.[1-9][0-9]*", tag):
        raise ValueError("Expected vMAJOR.MINOR.PATCH-ports.REVISION")
    files = list(directory.iterdir())
    groups = {
        "Android.apk": [p for p in files if p.suffix == ".apk"],
        "iOS-unsigned.ipa": [p for p in files if p.name.endswith("-iOS-unsigned.ipa")],
        "tvOS-unsigned.ipa": [p for p in files if p.name.endswith("-tvOS-unsigned.ipa")],
    }
    if len(files) != 3 or any(len(group) != 1 for group in groups.values()):
        raise ValueError("Expected exactly one Android APK and one unsigned IPA per Apple platform")
    moves = []
    for platform, group in groups.items():
        source = group[0]
        target = directory / f"Ship-of-Harkinian-{tag[1:]}-{platform}"
        if not source.is_file() or source.is_symlink() or not source.stat().st_size:
            raise ValueError("Invalid release asset")
        if target.exists() and target != source:
            raise ValueError("Refusing to replace an existing asset")
        moves.append((source, target))
    for source, target in moves:
        if source != target:
            source.rename(target)
        print(target.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("tag")
    args = parser.parse_args()
    rename_assets(args.directory, args.tag)
