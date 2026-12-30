#!/usr/bin/env python3
"""Check that an APK's packaged game data matches its asset manifest.

On first launch the Android build extracts exactly the files listed in
assets/Data/files.txt, reading each one from the APK. A listed file that the
APK lacks stops startup, and a packaged file that isn't listed is never
extracted, so both are errors. The manifest is generated before Gradle
packages the assets (packaging/GenerateAssetManifest.cmake), so this catches
any disagreement with the Android Gradle Plugin's ignoreAssetsPattern.

Usage: VerifyApkAssets.py <app.apk> [--require Data/x ...] [--absent Data/y ...]
"""

from __future__ import annotations

import argparse
import zipfile

ASSETS = "assets/"
MANIFEST = "Data/files.txt"
UNLISTED = {MANIFEST, "Data/content.sha256"}		# extraction metadata, not game data


def check(apk_path: str, required: list[str], absent: list[str]) -> list[str]:
    with zipfile.ZipFile(apk_path) as apk:
        names = apk.namelist()
        try:
            manifest_text = apk.read(ASSETS + MANIFEST).decode("utf-8")
        except KeyError:
            return [f"the APK has no {ASSETS + MANIFEST}"]

    packaged = {
        name[len(ASSETS):]
        for name in names
        if name.startswith(ASSETS + "Data/") and not name.endswith("/")
    } - UNLISTED
    listed_lines = [line for line in manifest_text.split("\n") if line]
    listed = set(listed_lines)

    errors = []
    if not listed:
        errors.append("files.txt is empty")
    if len(listed) != len(listed_lines):
        errors.append("files.txt lists a path more than once")
    for path in sorted(listed - packaged):
        errors.append(f"listed in files.txt but not in the APK (breaks first launch): {path}")
    for path in sorted(packaged - listed):
        errors.append(f"in the APK but not listed in files.txt (never extracted): {path}")
    for path in required:
        if path not in listed or path not in packaged:
            errors.append(f"expected listed and packaged: {path} (listed={path in listed}, packaged={path in packaged})")
    for path in absent:
        if path in listed or path in packaged:
            errors.append(f"expected left out: {path} (listed={path in listed}, packaged={path in packaged})")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("apk", help="path to the built APK")
    parser.add_argument("--require", action="append", default=[], metavar="PATH",
                        help="a Data/ path that must be both listed and packaged")
    parser.add_argument("--absent", action="append", default=[], metavar="PATH",
                        help="a Data/ path that must be neither listed nor packaged")
    args = parser.parse_args()

    errors = check(args.apk, args.require, args.absent)
    if errors:
        for error in errors:
            print(f"FAIL: {error}")
        print(f"{args.apk}: {len(errors)} problem(s) between the APK and its asset manifest")
        return 1

    extra = ""
    if args.require or args.absent:
        extra = f"; {len(args.require)} required and {len(args.absent)} left-out paths as expected"
    print(f"PASS: {args.apk}: files.txt and the packaged Data files match{extra}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
