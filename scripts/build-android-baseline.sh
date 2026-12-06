#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FEATUREFUL="$ROOT/upstream/halflife-featureful"
ANDROID_DIR="$FEATUREFUL/android"
APK="$ANDROID_DIR/app/build/outputs/apk/debug/app-debug.apk"

[[ -f "$ANDROID_DIR/gradlew" ]] || {
  echo "Featureful Android submodule is missing. Run git submodule update --init upstream/halflife-featureful." >&2
  exit 2
}

# Build only the primary Android ABI for the first toolchain gate.
# This edits only the checked-out submodule worktree, never its pinned commit.
python3 - "$ANDROID_DIR/app/build.gradle" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
text = path.read_text()
old = 'abiFilters "arm64-v8a", "armeabi-v7a", "x86"'
new = 'abiFilters "arm64-v8a"'
if old in text:
    text = text.replace(old, new, 1)
elif new not in text:
    raise SystemExit("Could not locate the expected Android ABI filter in Featureful app/build.gradle")
path.write_text(text)
PY

chmod +x "$ANDROID_DIR/gradlew"
(
  cd "$ANDROID_DIR"
  ./gradlew --no-daemon --stacktrace :app:assembleDebug
)

[[ -f "$APK" ]] || {
  echo "Gradle completed without producing the expected APK: $APK" >&2
  exit 3
}

mkdir -p "$ROOT/dist"
cp "$APK" "$ROOT/dist/gunmod-featureful-baseline-arm64-debug.apk"

# Verify that the APK contains the correctly named Xash3D game libraries.
unzip -Z1 "$ROOT/dist/gunmod-featureful-baseline-arm64-debug.apk" > "$ROOT/dist/apk-entries.txt"
grep -Fxq 'lib/arm64-v8a/libhl_android_arm64.so' "$ROOT/dist/apk-entries.txt" || {
  echo "Missing server library libhl_android_arm64.so in APK" >&2
  exit 4
}
grep -Fxq 'lib/arm64-v8a/libclient_android_arm64.so' "$ROOT/dist/apk-entries.txt" || {
  echo "Missing client library libclient_android_arm64.so in APK" >&2
  exit 5
}

echo "Android ARM64 baseline APK built and both game .so libraries verified."
