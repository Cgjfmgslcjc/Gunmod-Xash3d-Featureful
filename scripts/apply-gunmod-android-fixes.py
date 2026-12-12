#!/usr/bin/env python3
"""Set the Gunmod launcher package ID without changing Xash3D's data path."""
from pathlib import Path
import argparse

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "upstream" / "halflife-featureful" / "android" / "app"
JAVA = APP / "src/main/java/su/xash/featureful/MainActivity.java"
GRADLE = APP / "build.gradle"
MANIFEST = APP / "src/main/AndroidManifest.xml"

def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    if text.count(old) != 1:
        raise SystemExit(f"{label}: expected one anchor, found {text.count(old)}")
    return text.replace(old, new, 1)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for path in (JAVA, GRADLE, MANIFEST):
        if not path.is_file():
            raise SystemExit(f"Missing Android project file: {path}")

    java = JAVA.read_text(encoding="utf-8")
    forbidden = ("installGunmodPak", "extras.pak", "pakfile", "Environment.getExternalStorageDirectory",
                 "MANAGE_EXTERNAL_STORAGE", "WRITE_EXTERNAL_STORAGE", "basedir")
    present = [token for token in forbidden if token in java]
    if present:
        raise SystemExit("Launcher must start Xash3D directly; found obsolete storage/PAK logic: " + ", ".join(present))
    if 'intent.putExtra("gamedir", "valve");' not in java:
        raise SystemExit("Launcher must select the standard Valve game/mod directory")
    if 'intent.putExtra("gamelibdir", getApplicationInfo().nativeLibraryDir);' not in java:
        raise SystemExit("Launcher is missing its native game-library directory extra")

    gradle = GRADLE.read_text(encoding="utf-8")
    gradle_new = replace_once(gradle, "applicationId 'su.xash.featureful'",
                              "applicationId 'com.cgjfmgslcjc.gunmod'", "Android applicationId")
    if "namespace 'su.xash.featureful'" not in gradle_new:
        raise SystemExit("Keep Java/R namespace su.xash.featureful; only applicationId changes")

    manifest = MANIFEST.read_text(encoding="utf-8")
    manifest_new = replace_once(manifest, 'android:value="featureful"',
                                'android:value="valve"', "Xash3D default game directory")
    if "android.permission.MANAGE_EXTERNAL_STORAGE" in manifest_new or "android.permission.WRITE_EXTERNAL_STORAGE" in manifest_new:
        raise SystemExit("Direct engine launch must not request shared-storage access")

    if args.check:
        if gradle_new != gradle or manifest_new != manifest:
            raise SystemExit("Gunmod Android package/manifest transformation is not applied")
    else:
        if gradle_new != gradle:
            GRADLE.write_text(gradle_new, encoding="utf-8")
        if manifest_new != manifest:
            MANIFEST.write_text(manifest_new, encoding="utf-8")
    print("OK: Gunmod package ID and direct Xash3D launch; engine keeps its configured game-data path")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
