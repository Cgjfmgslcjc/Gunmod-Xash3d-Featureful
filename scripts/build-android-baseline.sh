#!/usr/bin/env bash
set -euo pipefail

NATIVE_ONLY=false
case "${1:-}" in
  --native-only) NATIVE_ONLY=true ;;
  ""|--apk) ;;
  *)
    echo "Usage: $0 [--native-only|--apk]" >&2
    exit 2
    ;;
esac

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Refuse to build against drifting or mismatched upstream source snapshots.
bash "$ROOT/scripts/verify-upstreams.sh"

FEATUREFUL="$ROOT/upstream/halflife-featureful"
ANDROID_DIR="$FEATUREFUL/android"
APK="$ANDROID_DIR/app/build/outputs/apk/debug/app-debug.apk"

[[ -f "$ANDROID_DIR/gradlew" ]] || {
  echo "Featureful Android submodule is missing. Run git submodule update --init upstream/halflife-featureful." >&2
  exit 2
}

# Maven Central was rate-limiting the GitHub runner (HTTP 429). Put Google's
# Maven Central mirror and repo1 ahead of the Apache endpoint for this build
# worktree only; the pinned upstream Gradle files remain unchanged.
python3 - "$ANDROID_DIR/build.gradle" "$ANDROID_DIR/app/build.gradle" <<'PY'
from pathlib import Path
import sys

mirrors = (
    "maven { url 'https://maven-central.storage-download.googleapis.com/maven2/' }",
    "maven { url 'https://repo1.maven.org/maven2/' }",
)
for name in sys.argv[1:]:
    path = Path(name)
    text = path.read_text()
    for mirror in mirrors:
        if mirror not in text:
            text = text.replace("mavenCentral()", mirror + "\n\t\t" + "mavenCentral()")
    path.write_text(text)
PY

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

# Apply the ordered integration patches to the pinned Featureful worktree.
# The submodule commit remains pinned; these patches exist only in the CI/build worktree.
for patch in "$ROOT"/patches/featureful/*.patch; do
  # AR2 disintegration is applied by the source-aware adapter below; the
  # historical patch remains in-tree for review but its old hunk offsets are stale.
  if [[ "$(basename "$patch")" == "0002-ar2-disintegration.patch" ]]; then
    continue
  fi
  if git -C "$FEATUREFUL" apply --reverse --check "$patch" >/dev/null 2>&1; then
    echo "Already applied: $(basename "$patch")"
  else
    git -C "$FEATUREFUL" apply "$patch"
  fi
done

python3 "$ROOT/scripts/apply-ar2-disintegration.py"
python3 "$ROOT/scripts/apply-gunmod-rules.py"
# Register the custom AR2 ammo pools and precache both pickup entities.
python3 "$ROOT/scripts/apply-ar2-ammo.py"
# Add the original Gunmod/BubbleMod secondary-attack crowbar throw.
python3 "$ROOT/scripts/apply-gunmod-crowbar.py"
if [[ "$NATIVE_ONLY" == false ]]; then
  # Replace Featureful's minimal English launcher with the Chinese Gunmod UI.
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-assets.py"
  # Give Gunmod a distinct applicationId and place extras.pak where the
  # separately installed Xash3D engine process can actually read it.
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"

  # Build the exact original Gunmod Android extras.pak from the pinned submodule.
  # The generated binary stays in the Featureful build worktree and is not committed.
  python3 "$ROOT/scripts/package-gunmod-assets.py"
else
  echo "Native-only mode: skip launcher asset patching and APK extras.pak packaging."
fi

# Enable the currently staged Gunmod server-side port sources in the server .so target.
python3 - "$ANDROID_DIR/app/build.gradle" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DGUNMOD_PORT_ENABLE_GRAVGUN=ON'"
if old in text:
    text = text.replace(old, new, 1)
elif new not in text:
    raise SystemExit("Could not locate the expected CMake arguments in Featureful app/build.gradle")
path.write_text(text)
PY

chmod +x "$ANDROID_DIR/gradlew"

if [[ "$NATIVE_ONLY" == true ]]; then
  (
    cd "$ANDROID_DIR"
    ./gradlew --no-daemon --stacktrace :app:externalNativeBuildDebug
  )
  echo "Gunmod ARM64 native libraries compiled; APK packaging was intentionally skipped."
  exit 0
fi

(
  cd "$ANDROID_DIR"
  ./gradlew --no-daemon --stacktrace :app:assembleDebug
)

[[ -f "$APK" ]] || {
  echo "Gradle completed without producing the expected APK: $APK" >&2
  exit 3
}

mkdir -p "$ROOT/dist"
cp "$APK" "$ROOT/dist/gunmod-featureful-partial-arm64-debug.apk"

# Verify that the APK contains the correctly named Xash3D game libraries.
unzip -Z1 "$ROOT/dist/gunmod-featureful-partial-arm64-debug.apk" > "$ROOT/dist/apk-entries.txt"
grep -Fxq 'lib/arm64-v8a/libhl_android_arm64.so' "$ROOT/dist/apk-entries.txt" || {
  echo "Missing server library libhl_android_arm64.so in APK" >&2
  exit 4
}
grep -Fxq 'lib/arm64-v8a/libclient_android_arm64.so' "$ROOT/dist/apk-entries.txt" || {
  echo "Missing client library libclient_android_arm64.so in APK" >&2
  exit 5
}
grep -Fxq 'assets/extras.pak' "$ROOT/dist/apk-entries.txt" || {
  echo "Missing Gunmod extras.pak asset archive in APK" >&2
  exit 6
}

echo "Partial Gunmod Android ARM64 APK built; server/client .so libraries and Gunmod extras.pak verified."
