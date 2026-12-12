#!/usr/bin/env python3
"""Apply only the Gunmod app identity and Xash3D game-directory integration.

The launcher deliberately does not copy, extract, mount, or validate a resource
archive, and it does not request shared-storage permissions for that purpose.
"""
from pathlib import Path
import argparse

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "upstream" / "halflife-featureful" / "android" / "app"
GRADLE = BASE / "build.gradle"
MANIFEST = BASE / "src/main/AndroidManifest.xml"

def transform_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    if text.count(old) != 1:
        raise SystemExit(f"{label}: expected one source anchor, found {text.count(old)}")
    return text.replace(old, new, 1)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for path in (GRADLE, MANIFEST):
        if not path.is_file():
            raise SystemExit(f"Missing Android project file: {path}")

    gradle = GRADLE.read_text(encoding="utf-8")
    gradle_new = transform_once(
        gradle, "applicationId 'su.xash.featureful'",
        "applicationId 'com.cgjfmgslcjc.gunmod'", "Android applicationId")
    if "namespace 'su.xash.featureful'" not in gradle_new:
        raise SystemExit("Keep Java/R namespace su.xash.featureful; only applicationId changes")

    manifest = MANIFEST.read_text(encoding="utf-8")
    manifest_new = transform_once(
        manifest, 'android:value="featureful"', 'android:value="valve"',
        "Xash3D default game directory")
    if "MANAGE_EXTERNAL_STORAGE" in manifest_new or "WRITE_EXTERNAL_STORAGE" in manifest_new:
        raise SystemExit("Launcher must not request shared-storage permissions for resource extraction")

    if not args.check:
        if gradle_new != gradle:
            GRADLE.write_text(gradle_new, encoding="utf-8")
        if manifest_new != manifest:
            MANIFEST.write_text(manifest_new, encoding="utf-8")
    print("OK: " + ("validated" if args.check else "applied") +
          " Gunmod package ID and Xash3D game-directory integration (no asset extraction)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
