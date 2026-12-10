#!/usr/bin/env python3
"""Wire the build-generated Gunmod extras.pak into Featureful's Android launcher."""
from pathlib import Path
import argparse
import sys

ROOT = Path(__file__).resolve().parents[1]
MAIN_ACTIVITY = ROOT / "upstream" / "halflife-featureful" / "android" / "app" / "src" / "main" / "java" / "su" / "xash" / "featureful" / "MainActivity.java"

def replace_once(text: str, old: str, new: str, label: str) -> str:
    if old in text:
        if text.count(old) != 1:
            raise SystemExit(f"{label}: expected one source anchor, found {text.count(old)}")
        return text.replace(old, new, 1)
    if new in text:
        return text
    raise SystemExit(f"{label}: source anchor not found")

def transform(text: str) -> str:
    helper = """    // Copy the mod-owned archive from this launcher APK into private storage.
    // Xash3D 0.21 mounts the supplied file through XASH3D_EXTRAS_PAK2.
    private java.io.File installGunmodPak() throws java.io.IOException {
        java.io.File target = new java.io.File(getFilesDir(), "gunmod-extras.pak");
        try (java.io.InputStream input = getAssets().open("extras.pak");
             java.io.FileOutputStream output = new java.io.FileOutputStream(target)) {
            byte[] buffer = new byte[64 * 1024];
            int count;
            while ((count = input.read(buffer)) != -1) {
                output.write(buffer, 0, count);
            }
            output.flush();
        }
        if (target.length() < 12) {
            throw new java.io.IOException("Gunmod extras.pak is missing or truncated");
        }
        return target;
    }

"""
    if "private java.io.File installGunmodPak()" not in text:
        text = replace_once(
            text,
            "    private void startGame(String argv) {\n",
            helper + "    private void startGame(String argv) {\n",
            "MainActivity PAK extraction helper",
        )
    launch = """        java.io.File gunmodPak;
        try {
            gunmodPak = installGunmodPak();
        } catch (java.io.IOException e) {
            new AlertDialog.Builder(this)
                .setTitle("Gunmod assets unavailable")
                .setMessage("Could not install the Gunmod resource archive: " + e.getMessage())
                .setPositiveButton(R.string.yes, null)
                .show();
            return;
        }

"""
    if "gunmodPak = installGunmodPak();" not in text:
        text = replace_once(
            text,
            "    private void startGame(String argv) {\n",
            "    private void startGame(String argv) {\n" + launch,
            "MainActivity launch-time PAK extraction",
        )
    if 'intent.putExtra("pakfile", gunmodPak.getAbsolutePath());' not in text:
        text = replace_once(
            text,
            '        intent.putExtra("package", getPackageName());\n',
            '        intent.putExtra("package", getPackageName());\n        intent.putExtra("pakfile", gunmodPak.getAbsolutePath());\n',
            "MainActivity Xash3D extras.pak intent",
        )
    return text

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if not MAIN_ACTIVITY.is_file():
        raise SystemExit(f"Featureful launcher source is missing: {MAIN_ACTIVITY}")
    original = MAIN_ACTIVITY.read_text(encoding="utf-8")
    updated = transform(original)
    if not args.check and updated != original:
        MAIN_ACTIVITY.write_text(updated, encoding="utf-8")
    print(f"OK: {'validated' if args.check else 'applied'} Gunmod PAK launcher integration")
    return 0

if __name__ == "__main__":
    sys.exit(main())
