#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

fail() { echo "ERROR: $*" >&2; exit 1; }
check_repo() {
  local path="$1" expected="$2" label="$3"
  [[ -d "$path/.git" || -f "$path/.git" ]] || fail "$label submodule is not initialized: $path"
  local actual
  actual="$(git -C "$path" rev-parse HEAD)"
  [[ "$actual" == "$expected" ]] || fail "$label pin mismatch: expected $expected, got $actual"
  echo "OK: $label @ $actual"
}

check_repo upstream/xash3d-fwgs 3372becffbaa5ed0cf004c153a3b8f3eca9f3f42 "Xash3D FWGS 0.21"
check_repo upstream/halflife-featureful bd4ef3abccb37023c775439ba73fdcf44c5c1e66 "Featureful"
check_repo upstream/gunmod efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1 "Gunmod"

# Featureful is an immutable upstream dependency. No patch files, source
# rewriting adapters, or in-place CMake edits are permitted.
git -C upstream/halflife-featureful diff --quiet || fail "Featureful tracked source has been modified"
git -C upstream/halflife-featureful diff --cached --quiet || fail "Featureful index has staged modifications"

FEATUREFUL_WEAPONS="upstream/halflife-featureful/dlls"
for source in m249.cpp knife.cpp shockrifle.cpp displacer.cpp grapple.cpp; do
  [[ -f "$FEATUREFUL_WEAPONS/$source" ]] || fail "Featureful native weapon source is missing: $source"
done

# These native weapons must not be duplicated under the Gunmod extension.
for source in m249.cpp knife.cpp shockrifle.cpp displacer.cpp grapple.cpp; do
  [[ ! -e "port/gunmod/$source" ]] || fail "Duplicate Featureful weapon source found in port/gunmod: $source"
done

# Gunmod-only weapon IDs live in the extension header, not Featureful's
# game_shared/weapon_ids.h or game.cpp registry.
grep -Fq '#define WEAPON_GRAVGUN 32' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod Gravity Gun extension slot is missing"
grep -Fq '#define WEAPON_BIG_COCK 33' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod Big Cock extension slot is missing"
grep -Fq '#define WEAPON_AR2 34' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod AR2 extension slot is missing"
grep -Fq '#define WEAPON_GATEOFBABYLON 35' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod Gate of Babylon extension slot is missing"
if grep -Eq '^#define WEAPON_(GRAVGUN|BIG_COCK|AR2|GATEOFBABYLON) 31

grep -Fq 'cmake_language(DEFER' cmake/GunmodProjectInclude.cmake || fail "Extension-only deferred CMake integration is missing"
grep -Fq 'CMAKE_PROJECT_INCLUDE=' scripts/build-android-baseline.sh || fail "Android build does not load the external extension overlay"
if grep -R -nE 'git apply|apply-gunmod-rules|apply-ar2-disintegration|apply-ar2-ammo|apply-gunmod-crowbar|GUNMOD_PORT_ENABLE_GRAVGUN' scripts/build-android-baseline.sh patches 2>/dev/null; then
  fail "Build still contains a Featureful source patching step"
fi

# Guard against accidentally moving SDK-specific edits back into the pinned
# Featureful source tree in future commits.
! grep -Fq 'GUNMOD_PORT_ENABLE_GRAVGUN' upstream/halflife-featureful/dlls/CMakeLists.txt || fail "Featureful CMakeLists contains a Gunmod patch"
! grep -Fq 'WEAPON_GATEOFBABYLON' upstream/halflife-featureful/game_shared/weapon_ids.h || fail "Featureful weapon_ids.h contains a Gunmod ID"
! grep -Fq 'mp_gravgun_players' upstream/halflife-featureful/dlls/game.cpp || fail "Featureful game.cpp contains a Gunmod CVar"
! grep -Fq 'TouchGravGun' upstream/halflife-featureful/dlls/cbase.h || fail "Featureful CBaseEntity contains a Gunmod virtual hook"

ENGINE_GRADLE="upstream/xash3d-fwgs/android/app/build.gradle.kts"
[[ -f "$ENGINE_GRADLE" ]] || fail "Xash3D Android Gradle configuration is missing"
grep -Fq 'versionName = "0.21-" + getGitHash()' "$ENGINE_GRADLE" || fail "Pinned Xash3D source does not identify itself as the 0.21 engine line"

python3 scripts/audit-gunmod-assets.py --json >/dev/null || fail "Gunmod asset reference audit failed"
python3 scripts/audit-gunmod-hud.py || fail "Gunmod HUD manifest audit failed"
python3 scripts/package-gunmod-assets.py --check || fail "Pinned Gunmod Android asset archive is incomplete"

echo "OK: upstream pins, Featureful source immutability, duplicate-weapon exclusion, and extension overlay checks passed."
echo "This verifies source integrity; it does not replace native compilation or in-game runtime tests."
 port/gunmod/gunmod_weapon_ids.h; then fail "Gunmod extension must not claim reserved WEAPON_SUIT slot 31"; fi

grep -Fq 'cmake_language(DEFER' cmake/GunmodProjectInclude.cmake || fail "Extension-only deferred CMake integration is missing"
grep -Fq 'CMAKE_PROJECT_INCLUDE=' scripts/build-android-baseline.sh || fail "Android build does not load the external extension overlay"
if grep -R -nE 'git apply|apply-gunmod-rules|apply-ar2-disintegration|apply-ar2-ammo|apply-gunmod-crowbar|GUNMOD_PORT_ENABLE_GRAVGUN' scripts/build-android-baseline.sh patches 2>/dev/null; then
  fail "Build still contains a Featureful source patching step"
fi

# Guard against accidentally moving SDK-specific edits back into the pinned
# Featureful source tree in future commits.
! grep -Fq 'GUNMOD_PORT_ENABLE_GRAVGUN' upstream/halflife-featureful/dlls/CMakeLists.txt || fail "Featureful CMakeLists contains a Gunmod patch"
! grep -Fq 'WEAPON_GATEOFBABYLON' upstream/halflife-featureful/game_shared/weapon_ids.h || fail "Featureful weapon_ids.h contains a Gunmod ID"
! grep -Fq 'mp_gravgun_players' upstream/halflife-featureful/dlls/game.cpp || fail "Featureful game.cpp contains a Gunmod CVar"
! grep -Fq 'TouchGravGun' upstream/halflife-featureful/dlls/cbase.h || fail "Featureful CBaseEntity contains a Gunmod virtual hook"

ENGINE_GRADLE="upstream/xash3d-fwgs/android/app/build.gradle.kts"
[[ -f "$ENGINE_GRADLE" ]] || fail "Xash3D Android Gradle configuration is missing"
grep -Fq 'versionName = "0.21-" + getGitHash()' "$ENGINE_GRADLE" || fail "Pinned Xash3D source does not identify itself as the 0.21 engine line"

python3 scripts/audit-gunmod-assets.py --json >/dev/null || fail "Gunmod asset reference audit failed"
python3 scripts/audit-gunmod-hud.py || fail "Gunmod HUD manifest audit failed"
python3 scripts/package-gunmod-assets.py --check || fail "Pinned Gunmod Android asset archive is incomplete"

echo "OK: upstream pins, Featureful source immutability, duplicate-weapon exclusion, and extension overlay checks passed."
echo "This verifies source integrity; it does not replace native compilation or in-game runtime tests."
