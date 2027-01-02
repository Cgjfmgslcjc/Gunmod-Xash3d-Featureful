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
GAME_HEADER="$FEATUREFUL/dlls/game.h"
MONSTERS_FILE="$FEATUREFUL/dlls/monsters.cpp"
COMBAT_FILE="$FEATUREFUL/dlls/combat.cpp"
CLIENT_FILE="$FEATUREFUL/dlls/client.cpp"
MULTIPLAY_FILE="$FEATUREFUL/dlls/multiplay_gamerules.cpp"
GAMERULES_FILE="$FEATUREFUL/dlls/gamerules.cpp"
WORLD_FILE="$FEATUREFUL/dlls/world.cpp"
PLAYER_FILE="$FEATUREFUL/dlls/player.cpp"
CROWBAR_FILE="$FEATUREFUL/dlls/crowbar.cpp"
CBASE_HEADER="$FEATUREFUL/dlls/cbase.h"
CBASE_CPP="$FEATUREFUL/dlls/cbase.cpp"
SOUNDENT_FILE="$FEATUREFUL/dlls/soundent.cpp"
TALKMONSTER_FILE="$FEATUREFUL/dlls/talkmonster.cpp"
TRIGGERS_FILE="$FEATUREFUL/dlls/triggers.cpp"
PM_SHARED_FILE="$FEATUREFUL/pm_shared/pm_shared.cpp"
WEAPONS_SHARED_FILE="$FEATUREFUL/dlls/weapons_shared.cpp"
HUD_UTIL_FILE="$FEATUREFUL/cl_dll/cl_util.h"
HUD_RENDERER_FILE="$FEATUREFUL/cl_dll/hud_renderer.cpp"
HUD_MSG_FILE="$FEATUREFUL/cl_dll/hud_msg.cpp"
ENTITY_RENDER_FILE="$FEATUREFUL/cl_dll/entity.cpp"
TRI_RENDER_FILE="$FEATUREFUL/cl_dll/tri.cpp"
POSIX_FONT_FILE="$FEATUREFUL/freevgui/platform/posix/font.cpp"
POSIX_STB_HEADER="$FEATUREFUL/freevgui/platform/posix/stb_truetype.h"
UNICODE_SURFACE_FILE="$FEATUREFUL/freevgui/platform/xash3d-fwgs/surface.cpp"
UNICODE_SUPPORT_FILE="$FEATUREFUL/freevgui/platform/xash3d-fwgs/support.h"
GAME_BACKUP="$(mktemp)"
GAME_HEADER_BACKUP="$(mktemp)"
MONSTERS_BACKUP="$(mktemp)"
COMBAT_BACKUP="$(mktemp)"
CLIENT_BACKUP="$(mktemp)"
MULTIPLAY_BACKUP="$(mktemp)"
GAMERULES_BACKUP="$(mktemp)"
WORLD_BACKUP="$(mktemp)"
PLAYER_BACKUP="$(mktemp)"
CROWBAR_BACKUP="$(mktemp)"
CBASE_HEADER_BACKUP="$(mktemp)"
CBASE_CPP_BACKUP="$(mktemp)"
SOUNDENT_BACKUP="$(mktemp)"
TALKMONSTER_BACKUP="$(mktemp)"
TRIGGERS_BACKUP="$(mktemp)"
PM_SHARED_BACKUP="$(mktemp)"
WEAPONS_SHARED_BACKUP="$(mktemp)"
HUD_UTIL_BACKUP="$(mktemp)"
HUD_RENDERER_BACKUP="$(mktemp)"
HUD_MSG_BACKUP="$(mktemp)"
ENTITY_RENDER_BACKUP="$(mktemp)"
TRI_RENDER_BACKUP="$(mktemp)"
POSIX_FONT_BACKUP="$(mktemp)"
UNICODE_SURFACE_BACKUP="$(mktemp)"
UNICODE_SUPPORT_BACKUP="$(mktemp)"
[[ ! -e "$POSIX_STB_HEADER" ]] || { echo "Unexpected existing FreeVGUI stb_truetype.h; refusing to overwrite it" >&2; exit 9; }
cp "$GRADLE_FILE" "$GRADLE_BACKUP"
cp "$ROOT_GRADLE_FILE" "$ROOT_GRADLE_BACKUP"
cp "$GAME_FILE" "$GAME_BACKUP"
cp "$GAME_HEADER" "$GAME_HEADER_BACKUP"
cp "$MONSTERS_FILE" "$MONSTERS_BACKUP"
cp "$COMBAT_FILE" "$COMBAT_BACKUP"
cp "$CLIENT_FILE" "$CLIENT_BACKUP"
cp "$MULTIPLAY_FILE" "$MULTIPLAY_BACKUP"
cp "$GAMERULES_FILE" "$GAMERULES_BACKUP"
cp "$WORLD_FILE" "$WORLD_BACKUP"
cp "$PLAYER_FILE" "$PLAYER_BACKUP"
cp "$CROWBAR_FILE" "$CROWBAR_BACKUP"
cp "$CBASE_HEADER" "$CBASE_HEADER_BACKUP"
cp "$CBASE_CPP" "$CBASE_CPP_BACKUP"
cp "$SOUNDENT_FILE" "$SOUNDENT_BACKUP"
cp "$TALKMONSTER_FILE" "$TALKMONSTER_BACKUP"
cp "$TRIGGERS_FILE" "$TRIGGERS_BACKUP"
cp "$PM_SHARED_FILE" "$PM_SHARED_BACKUP"
cp "$WEAPONS_SHARED_FILE" "$WEAPONS_SHARED_BACKUP"
cp "$HUD_UTIL_FILE" "$HUD_UTIL_BACKUP"
cp "$HUD_RENDERER_FILE" "$HUD_RENDERER_BACKUP"
cp "$HUD_MSG_FILE" "$HUD_MSG_BACKUP"
cp "$ENTITY_RENDER_FILE" "$ENTITY_RENDER_BACKUP"
cp "$TRI_RENDER_FILE" "$TRI_RENDER_BACKUP"
cp "$POSIX_FONT_FILE" "$POSIX_FONT_BACKUP"
cp "$UNICODE_SURFACE_FILE" "$UNICODE_SURFACE_BACKUP"
cp "$UNICODE_SUPPORT_FILE" "$UNICODE_SUPPORT_BACKUP"
restore_featureful_gradle() {
  cp "$GRADLE_BACKUP" "$GRADLE_FILE"
  cp "$ROOT_GRADLE_BACKUP" "$ROOT_GRADLE_FILE"
  cp "$GAME_BACKUP" "$GAME_FILE"
  cp "$GAME_HEADER_BACKUP" "$GAME_HEADER"
  cp "$MONSTERS_BACKUP" "$MONSTERS_FILE"
  cp "$COMBAT_BACKUP" "$COMBAT_FILE"
  cp "$CLIENT_BACKUP" "$CLIENT_FILE"
  cp "$MULTIPLAY_BACKUP" "$MULTIPLAY_FILE"
  cp "$GAMERULES_BACKUP" "$GAMERULES_FILE"
  cp "$WORLD_BACKUP" "$WORLD_FILE"
  cp "$PLAYER_BACKUP" "$PLAYER_FILE"
  cp "$CROWBAR_BACKUP" "$CROWBAR_FILE"
  cp "$CBASE_HEADER_BACKUP" "$CBASE_HEADER"
  cp "$CBASE_CPP_BACKUP" "$CBASE_CPP"
  cp "$SOUNDENT_BACKUP" "$SOUNDENT_FILE"
  cp "$TALKMONSTER_BACKUP" "$TALKMONSTER_FILE"
  cp "$TRIGGERS_BACKUP" "$TRIGGERS_FILE"
  cp "$PM_SHARED_BACKUP" "$PM_SHARED_FILE"
  cp "$WEAPONS_SHARED_BACKUP" "$WEAPONS_SHARED_FILE"
  cp "$HUD_UTIL_BACKUP" "$HUD_UTIL_FILE"
  cp "$HUD_RENDERER_BACKUP" "$HUD_RENDERER_FILE"
  cp "$HUD_MSG_BACKUP" "$HUD_MSG_FILE"
  cp "$ENTITY_RENDER_BACKUP" "$ENTITY_RENDER_FILE"
  cp "$TRI_RENDER_BACKUP" "$TRI_RENDER_FILE"
  cp "$POSIX_FONT_BACKUP" "$POSIX_FONT_FILE"
  cp "$UNICODE_SURFACE_BACKUP" "$UNICODE_SURFACE_FILE"
  cp "$UNICODE_SUPPORT_BACKUP" "$UNICODE_SUPPORT_FILE"
  rm -f "$POSIX_STB_HEADER"
}
trap restore_featureful_gradle EXIT

# Install Android system-font rasterization and on-demand Unicode glyph caching for FreeVGUI.
python3 "$ROOT/scripts/apply-featureful-vgui-posix-font.py" "$FEATUREFUL"
python3 "$ROOT/scripts/apply-featureful-vgui-unicode-cache.py" "$FEATUREFUL"
grep -q "STB_TRUETYPE_IMPLEMENTATION" "$POSIX_FONT_FILE" || { echo "Missing Android POSIX font backend" >&2; exit 10; }
grep -q "FontPlat_Posix::Create" "$POSIX_FONT_FILE" || { echo "POSIX font backend was not installed" >&2; exit 11; }
grep -q "int drawX = rgbaX;" "$POSIX_FONT_FILE" || { echo "Incorrect glyph atlas positioning" >&2; exit 12; }

# Register Gunmod-only IDs in Featureful native weapon registry; impulse 101
# uses Featureful's own weapon-info table, so its standard ammo collection is retained.
# will then discover them through AccessWeaponInfo, as in the original build.
python3 "$ROOT/scripts/apply-featureful-weapon-registry.py" "$GAME_FILE"
# Select the mod-specific runtime defaults before Featureful reads server config.
python3 "$ROOT/scripts/apply-featureful-mod-identity.py" "$GAME_FILE"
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
python3 "$ROOT/scripts/apply-featureful-buildblock-render.py" "$ENTITY_RENDER_FILE" "$TRI_RENDER_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-chat-vote.py" "$CLIENT_FILE"
# Forward Featureful's existing PhysicsAPI callback to the server-side VFS model scanner.
python3 "$ROOT/scripts/apply-featureful-physics-api.py" "$CBASE_CPP"
# Prevent inventory give paths from spawning dynamic props/entities.
python3 "$ROOT/scripts/apply-featureful-dynamic-give.py" "$PLAYER_FILE"
# Add server-owned player entities and the server-only Bot AI think loop.
python3 "$ROOT/scripts/apply-featureful-bot-ai.py" "$CLIENT_FILE" "$GAME_FILE"
# Extend Featureful native collision callback without redefining its export.
python3 "$ROOT/scripts/apply-featureful-bot-collision.py" "$CBASE_CPP"
# Server-owned CBasePlayer Bots must not index reserved client sound slots.
python3 "$ROOT/scripts/apply-featureful-server-bot-sound.py" "$SOUNDENT_FILE"
python3 "$ROOT/scripts/apply-featureful-server-bot-player.py" "$PLAYER_FILE"
# Add OP4-style CTF powerup drop, damage and regeneration hooks.
python3 "$ROOT/scripts/apply-featureful-ctf-powerups.py" "$CBASE_CPP" "$PLAYER_FILE"
# Restore branch-era Co-op callbacks in Featureful native multiplayer rules.
python3 "$ROOT/scripts/apply-featureful-coop-pickups.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-rules.py" "$MULTIPLAY_FILE"
python3 "$ROOT/scripts/apply-featureful-world-precache.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-bodyqueue-guard.py" "$WORLD_FILE"
python3 "$ROOT/scripts/apply-featureful-player-transition.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-bot-respawn.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-hud-colorful.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-ctf-target-id.py" "$PLAYER_FILE"
python3 "$ROOT/scripts/apply-featureful-zombie-pickup-guard.py" "$PLAYER_FILE"
# Apply shared Jump Kit movement hooks temporarily; restore pinned PM source on exit.
python3 "$ROOT/scripts/apply-gunmod-jumpkit-pm.py" "$PM_SHARED_FILE"
# Let the server synchronize its authoritative rainbow tint through PlTemplate.
python3 "$ROOT/scripts/apply-gunmod-hud-colorful.py" "$HUD_UTIL_FILE" "$HUD_RENDERER_FILE" "$HUD_MSG_FILE"
# Wire the stock crowbar's alternative-fire input to the server-only throw entity.
python3 "$ROOT/scripts/apply-featureful-crowbar-input.py" "$CROWBAR_FILE"
# Semiclip is implemented by the server collision callback; CLIENT_DLL excludes the hook.
python3 "$ROOT/scripts/apply-featureful-semclip.py" "$CBASE_HEADER"
# Gunmod Co-op is implemented by its own GameRules subclass; only narrow engine integration hooks remain.
python3 "$ROOT/scripts/apply-featureful-coop-ai.py" "$TALKMONSTER_FILE"
# Preserve checkpoint positions when Featureful's native trigger_autosave fires.
python3 "$ROOT/scripts/apply-featureful-coop-autosave.py" "$TRIGGERS_FILE"
python3 "$ROOT/scripts/apply-featureful-coop-transition-barrier.py" "$TRIGGERS_FILE"
# Preserve coop/mp_allowmonsters across map transitions.
python3 "$ROOT/scripts/apply-featureful-gameplay-rules.py" "$GAME_FILE" "$GAME_HEADER" "$MONSTERS_FILE" "$MULTIPLAY_FILE" "$GAMERULES_FILE" "$CLIENT_FILE" "$COMBAT_FILE"
# Fade NPC corpses only in multiplayer; keep single-player Featureful behavior.
python3 "$ROOT/scripts/apply-featureful-multiplayer-corpse-fade.py" "$MONSTERS_FILE"
python3 "$ROOT/scripts/apply-featureful-ctf-rules.py" "$GAMERULES_FILE"
python3 "$ROOT/scripts/apply-featureful-mode-coordinator.py" "$GAMERULES_FILE" "$CLIENT_FILE"

verify_featureful_sdk_clean() {
  git -C "$FEATUREFUL" diff --quiet -- dlls game_shared cl_dll common pm_shared public CMakeLists.txt cmake build.gradle app/build.gradle || {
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

  case "$abi" in
    arm64-v8a) suffix="arm64" ;;
    armeabi-v7a) suffix="arm" ;;
    x86) suffix="x86" ;;
    x86_64) suffix="x86_64" ;;
    *) echo "Unsupported ABI while checking server shims: $abi" >&2; exit 5 ;;
  esac
  native_check_dir="$(mktemp -d)"
  for library in \
    "libhl_android_${suffix}.so" \
    "libclient_android_${suffix}.so" \
    "libopfor_android_${suffix}.so" \
    "libbshift_android_${suffix}.so" \
    "libspirit_android_${suffix}.so"; do
    if ! grep -Fxq "lib/$abi/$library" "$ROOT/dist/apk-entries.txt"; then
      echo "APK is missing required native library: lib/$abi/$library" >&2
      rm -rf "$native_check_dir"
      exit 6
    fi
  done

  # The shim must resolve the canonical server beside itself after APK extraction.
  # Require the literal $ORIGIN RUNPATH; a missing or escaped value is a loader failure.
  server_library="libhl_android_${suffix}.so"
  unzip -p "$ROOT/dist/$APK_NAME" "lib/$abi/$server_library" > "$native_check_dir/$server_library"
  for symbol in GiveFnptrsToDll GetEntityAPI GetEntityAPI2 GetNewDLLFunctions Server_GetPhysicsInterface Gunmod_SetModIdentity; do
    if ! readelf --dyn-syms --wide "$native_check_dir/$server_library" | awk -v sym="$symbol" '$7 != "UND" && $8 == sym { found=1 } END { exit !found }'; then
      echo "$server_library does not export the canonical GameDLL function: $symbol" >&2
      rm -rf "$native_check_dir"
      exit 9
    fi
  done

  for shim in \
    "libopfor_android_${suffix}.so" \
    "libbshift_android_${suffix}.so" \
    "libspirit_android_${suffix}.so"; do
    unzip -p "$ROOT/dist/$APK_NAME" "lib/$abi/$shim" > "$native_check_dir/$shim"
    shim_dynamic="$(readelf -d "$native_check_dir/$shim")"
    for symbol in GiveFnptrsToDll GetEntityAPI GetEntityAPI2 GetNewDLLFunctions Server_GetPhysicsInterface; do
      if ! readelf --dyn-syms --wide "$native_check_dir/$shim" | awk -v sym="$symbol" '$7 != "UND" && $8 == sym { found=1 } END { exit !found }'; then
        echo "$shim does not export its own GameDLL entry point: $symbol" >&2
        rm -rf "$native_check_dir"
        exit 10
      fi
    done
    if ! readelf -S "$native_check_dir/$shim" | grep -Fq ".init_array"; then
      echo "$shim is missing its runtime identity constructor" >&2
      rm -rf "$native_check_dir"
      exit 11
    fi
    if ! grep -Fq "Shared library: [libhl_android_${suffix}.so]" <<<"$shim_dynamic"; then
      echo "$shim does not depend on the canonical Gunmod server library" >&2
      rm -rf "$native_check_dir"
      exit 7
    fi
    if ! grep -Eq 'Library (runpath|rpath): \[\$ORIGIN\]' <<<"$shim_dynamic"; then
      echo "$shim is missing the exact RPATH/RUNPATH [\$ORIGIN] entry" >&2
      printf '%s\n' "$shim_dynamic" >&2
      rm -rf "$native_check_dir"
      exit 8
    fi
  done
  rm -rf "$native_check_dir"
  echo "Verified canonical server, one client, and three APK shims with DT_NEEDED + ORIGIN path for $abi"
done
finish_featureful_build
echo "Gunmod APK built for ABI set [${ABI_FILTERS}]; all Gunmod gameplay extensions are server-only."

# Keep this build entrypoint covered by ARM64 native and APK workflow path filters.
