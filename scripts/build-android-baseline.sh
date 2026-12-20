#!/usr/bin/env bash
set -euo pipefail

NATIVE_ONLY=false
ABI_FILTERS="arm64-v8a"
while (($#)); do
  case "$1" in
    --native-only) NATIVE_ONLY=true ;;
    --apk) NATIVE_ONLY=false ;;
    --abi)
      shift
      [[ $# -gt 0 ]] || { echo "--abi requires an Android ABI" >&2; exit 2; }
      ABI_FILTERS="$1"
      ;;
    *)
      echo "Usage: $0 [--native-only] [--abi arm64-v8a|armeabi-v7a|x86|x86_64]" >&2
      exit 2
      ;;
  esac
  shift
done

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Refuse to build against drifting or mismatched upstream source snapshots.
bash "$ROOT/scripts/verify-upstreams.sh"

FEATUREFUL="$ROOT/upstream/halflife-featureful"
ANDROID_DIR="$FEATUREFUL/android"
APK="$ANDROID_DIR/app/build/outputs/apk/debug/app-debug.apk"
ABI_LABEL="${ABI_FILTERS// /-}"
if [[ "$ABI_FILTERS" == "arm64-v8a" ]]; then
  APK_NAME="gunmod-featureful-arm64-debug.apk"
else
  APK_NAME="gunmod-featureful-partial-${ABI_LABEL}-debug.apk"
fi

[[ -f "$ANDROID_DIR/gradlew" ]] || {
  echo "Featureful Android submodule is missing. Run git submodule update --init upstream/halflife-featureful." >&2
  exit 2
}

# Gradle arguments, mirror ordering and ABI selection are temporary build
# settings. Restore the pinned Featureful Android build file on every exit.
GRADLE_FILE="$ANDROID_DIR/app/build.gradle"
ROOT_GRADLE_FILE="$ANDROID_DIR/build.gradle"
GRADLE_BACKUP="$(mktemp)"
ROOT_GRADLE_BACKUP="$(mktemp)"
GAME_FILE="$FEATUREFUL/dlls/game.cpp"
CLIENT_FILE="$FEATUREFUL/dlls/client.cpp"
MULTIPLAY_FILE="$FEATUREFUL/dlls/multiplay_gamerules.cpp"
WORLD_FILE="$FEATUREFUL/dlls/world.cpp"
PLAYER_FILE="$FEATUREFUL/dlls/player.cpp"
CROWBAR_FILE="$FEATUREFUL/dlls/crowbar.cpp"
CBASE_HEADER="$FEATUREFUL/dlls/cbase.h"
TALKMONSTER_FILE="$FEATUREFUL/dlls/talkmonster.cpp"
TRIGGERS_FILE="$FEATUREFUL/dlls/triggers.cpp"
PM_SHARED_FILE="$FEATUREFUL/pm_shared/pm_shared.cpp"
WEAPONS_SHARED_FILE="$FEATUREFUL/dlls/weapons_shared.cpp"
HUD_UTIL_FILE="$FEATUREFUL/cl_dll/cl_util.h"
HUD_RENDERER_FILE="$FEATUREFUL/cl_dll/hud_renderer.cpp"
HUD_MSG_FILE="$FEATUREFUL/cl_dll/hud_msg.cpp"
SCHEME_FILE="$FEATUREFUL/cl_dll/vgui_SchemeManager.cpp"
POSIX_FONT_FILE="$FEATUREFUL/freevgui/platform/posix/font.cpp"
POSIX_STB_HEADER="$FEATUREFUL/freevgui/platform/posix/stb_truetype.h"
GAME_BACKUP="$(mktemp)"
CLIENT_BACKUP="$(mktemp)"
MULTIPLAY_BACKUP="$(mktemp)"
WORLD_BACKUP="$(mktemp)"
PLAYER_BACKUP="$(mktemp)"
CROWBAR_BACKUP="$(mktemp)"
CBASE_HEADER_BACKUP="$(mktemp)"
TALKMONSTER_BACKUP="$(mktemp)"
TRIGGERS_BACKUP="$(mktemp)"
PM_SHARED_BACKUP="$(mktemp)"
WEAPONS_SHARED_BACKUP="$(mktemp)"
HUD_UTIL_BACKUP="$(mktemp)"
HUD_RENDERER_BACKUP="$(mktemp)"
HUD_MSG_BACKUP="$(mktemp)"
SCHEME_BACKUP="$(mktemp)"
POSIX_FONT_BACKUP="$(mktemp)"
[[ ! -e "$POSIX_STB_HEADER" ]] || { echo "Unexpected existing FreeVGUI stb_truetype.h; refusing to overwrite it" >&2; exit 9; }
cp "$POSIX_FONT_FILE" "$POSIX_FONT_BACKUP"
cp "$GRADLE_FILE" "$GRADLE_BACKUP"
cp "$ROOT_GRADLE_FILE" "$ROOT_GRADLE_BACKUP"
cp "$GAME_FILE" "$GAME_BACKUP"
cp "$CLIENT_FILE" "$CLIENT_BACKUP"
cp "$MULTIPLAY_FILE" "$MULTIPLAY_BACKUP"
cp "$WORLD_FILE" "$WORLD_BACKUP"
cp "$PLAYER_FILE" "$PLAYER_BACKUP"
cp "$CROWBAR_FILE" "$CROWBAR_BACKUP"
cp "$CBASE_HEADER" "$CBASE_HEADER_BACKUP"
cp "$TALKMONSTER_FILE" "$TALKMONSTER_BACKUP"
cp "$TRIGGERS_FILE" "$TRIGGERS_BACKUP"
cp "$PM_SHARED_FILE" "$PM_SHARED_BACKUP"
cp "$WEAPONS_SHARED_FILE" "$WEAPONS_SHARED_BACKUP"
cp "$HUD_UTIL_FILE" "$HUD_UTIL_BACKUP"
cp "$HUD_RENDERER_FILE" "$HUD_RENDERER_BACKUP"
cp "$HUD_MSG_FILE" "$HUD_MSG_BACKUP"
cp "$SCHEME_FILE" "$SCHEME_BACKUP"
restore_featureful_gradle() {
  cp "$GRADLE_BACKUP" "$GRADLE_FILE"
  cp "$ROOT_GRADLE_BACKUP" "$ROOT_GRADLE_FILE"
  cp "$GAME_BACKUP" "$GAME_FILE"
  cp "$CLIENT_BACKUP" "$CLIENT_FILE"
  cp "$MULTIPLAY_BACKUP" "$MULTIPLAY_FILE"
  cp "$WORLD_BACKUP" "$WORLD_FILE"
  cp "$PLAYER_BACKUP" "$PLAYER_FILE"
  cp "$CROWBAR_BACKUP" "$CROWBAR_FILE"
  cp "$CBASE_HEADER_BACKUP" "$CBASE_HEADER"
  cp "$TALKMONSTER_BACKUP" "$TALKMONSTER_FILE"
  cp "$TRIGGERS_BACKUP" "$TRIGGERS_FILE"
  cp "$PM_SHARED_BACKUP" "$PM_SHARED_FILE"
  cp "$WEAPONS_SHARED_BACKUP" "$WEAPONS_SHARED_FILE"
  cp "$HUD_UTIL_BACKUP" "$HUD_UTIL_FILE"
  cp "$HUD_RENDERER_BACKUP" "$HUD_RENDERER_FILE"
  cp "$HUD_MSG_BACKUP" "$HUD_MSG_FILE"
  cp "$SCHEME_BACKUP" "$SCHEME_FILE"
  cp "$POSIX_FONT_BACKUP" "$POSIX_FONT_FILE"
  rm -f "$POSIX_STB_HEADER"
}
trap restore_featureful_gradle EXIT
# Replace FreeVGUI's empty POSIX font stub with a real Android system-font rasterizer.
python3 "$ROOT/scripts/apply-featureful-vgui-posix-font.py" "$FEATUREFUL"
# Validate the injected backend before any compilation begins.
grep -q '^#define STB_TRUETYPE_IMPLEMENTATION# Fail early if the Android font backend was not injected or stb implementation is absent.
grep -q '^#define STB_TRUETYPE_IMPLEMENTATION$'# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Fail early if the Android font backend was not injected or stb implementation is absent.
grep -q '^#define STB_TRUETYPE_IMPLEMENTATION$'# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
 "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend is missing STB_TRUETYPE_IMPLEMENTATION" >&2
  exit 10
}
grep -q 'FontPlat_Posix::Create' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend was not installed" >&2
  exit 11
}
grep -q 'int drawX = rgbaX;' "$POSIX_FONT_FILE" || {
  echo "Android POSIX font backend has incorrect glyph atlas positioning" >&2
  exit 12
}

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Register the five inherited placeholder weapons in the server DLL only.
python3 "$ROOT/scripts/apply-featureful-weapon-placeholders.py" "$WEAPONS_SHARED_FILE"
python3 - "$GAME_FILE" <<'PY'
from pathlib import Path
import sys
source = Path(sys.argv[1]).read_text(encoding="utf-8")
required = (
    'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
    'WeaponNameAndId("ar2", WEAPON_AR2)',
    'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
    'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
    'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
    'WeaponNameAndId("pistol3", WEAPON_PISTOL3)',
    'WeaponNameAndId("smg3", WEAPON_SMG3)',
    'WeaponNameAndId("rifle3", WEAPON_RIFLE3)',
    'WeaponNameAndId("shotgun3", WEAPON_SHOTGUN3)',
    'WeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3)',
    'weapons[WEAPON_GRAVGUN] = true;',
    'weapons[WEAPON_AR2] = true;',
    'weapons[WEAPON_BIG_COCK] = true;',
    'weapons[WEAPON_GATEOFBABYLON] = true;',
    'weapons[WEAPON_PORTALGUN] = true;',
    'weapons[WEAPON_PISTOL3] = false;',
    'weapons[WEAPON_SMG3] = false;',
    'weapons[WEAPON_RIFLE3] = false;',
    'weapons[WEAPON_SHOTGUN3] = false;',
    'weapons[WEAPON_SNIPERRIFLE3] = false;',
    'weapons[WEAPON_TOOL] = true;',
    'GunmodRules_RegisterCVars();',
    'GunmodRules_CustomWeaponsEnabled()',
)
missing = [item for item in required if item not in source]
if missing:
    raise SystemExit("Temporary Featureful weapon registry is incomplete: " + ", ".join(missing))
print("Verified Gunmod IDs, defaults, CVar registration and mp_gunmod gate in Featureful game.cpp")
PY

# Keep the separate non-Co-op multiplayer spawn-loadout hook.
python3 "$ROOT/scripts/apply-featureful-extension-hook.py" "$MULTIPLAY_FILE"
# Hook only validated human chat; bot-originated messages are excluded by the server handler.
python3 "$ROOT/scripts/apply-featureful-bot-chat.py" "$CLIENT_FILE"
# Add native FakeClient creation and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Suppress friendly talk-monster provocation in Co-op when mp_coop_noangry is enabled.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public freevgui CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source was modified by the Gunmod build" >&2
    exit 7
  }
  git -C "$FEATUREFUL" diff --cached --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
    echo "Featureful SDK C++/CMake source has staged modifications" >&2
    exit 8
  }
}
finish_featureful_build() {
  restore_featureful_gradle
  trap - EXIT
  verify_featureful_sdk_clean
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

# Install the black Gunmod launcher. It intentionally performs no resource
# extraction and does not make successful resource extraction a launch condition.
if [[ "$NATIVE_ONLY" == false ]]; then
  python3 "$ROOT/scripts/apply-gunmod-launcher.py"
  python3 "$ROOT/scripts/apply-gunmod-android-fixes.py"
  # Runtime resources are installed separately; APK does not bundle extra.pak.
else
  echo "Native-only mode: skip launcher installation."
fi

# Select the requested ABI set in this temporary submodule worktree.
# Functional-test builds default to ARM64; pass an explicit --abi list for release builds.
python3 - "$ANDROID_DIR/app/build.gradle" "$ABI_FILTERS" <<'PY'
from pathlib import Path
import re
import sys
path = Path(sys.argv[1])
abis = sys.argv[2].split()
allowed = {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}
if not abis or any(abi not in allowed for abi in abis):
    raise SystemExit("Unsupported Android ABI selection: " + " ".join(abis))
text = path.read_text()
updated, count = re.subn(r'abiFilters\s+[^\n]+', 'abiFilters ' + ', '.join('"' + abi + '"' for abi in abis), text, count=1)
if count != 1:
    raise SystemExit("Could not locate the Android abiFilters declaration in Featureful app/build.gradle")
path.write_text(updated)
PY

# Validate source ownership before configuring either native target.
python3 "$ROOT/scripts/audit-gunmod-build-boundary.py"

# The original Featureful SDK launcher and Android package configuration are
# intentionally preserved. This build only injects Gunmod game-DLL sources;
# it never installs a replacement launcher or rewrites the Android manifest.
if [[ "$NATIVE_ONLY" == true ]]; then
  echo "Native-only mode: skip APK packaging."
fi

# Inject extension-only target_sources() after Featureful has created its
# server/client targets. This adds files to the build without editing SDK CMake.
python3 - "$ANDROID_DIR/app/build.gradle" "$ROOT/cmake/GunmodProjectInclude.cmake" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
include = Path(sys.argv[2]).resolve()
text = path.read_text()
old = "arguments '-DPOLLY=ON'"
new = "arguments '-DPOLLY=ON', '-DCMAKE_PROJECT_INCLUDE=" + str(include) + "'"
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
  finish_featureful_build
  echo "Gunmod native libraries compiled for ${ABI_FILTERS}; APK packaging was intentionally skipped."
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
cp "$APK" "$ROOT/dist/$APK_NAME"

# Verify both SDK game libraries exist for every ABI requested.
unzip -Z1 "$ROOT/dist/$APK_NAME" > "$ROOT/dist/apk-entries.txt"
for abi in $ABI_FILTERS; do
  count="$(awk -F/ -v abi="$abi" '$1 == "lib" && $2 == abi && $3 ~ /\.so$/ { n++ } END { print n+0 }' "$ROOT/dist/apk-entries.txt")"
  if [[ "$count" -lt 2 ]]; then
    echo "Expected both Featureful server/client .so files for $abi; found $count" >&2
    exit 4
  fi
  echo "Verified $abi: $count native libraries packaged"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."
