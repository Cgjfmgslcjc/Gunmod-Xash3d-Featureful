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

check_repo upstream/xash3d-fwgs d6b54aaf6c1d8518e08404a842f3f6ee02cef3cc "Xash3D FWGS 0.21"
check_repo upstream/halflife-featureful bd4ef3abccb37023c775439ba73fdcf44c5c1e66 "Featureful"
check_repo upstream/gunmod efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1 "Gunmod"

git -C upstream/halflife-featureful diff --quiet || fail "Featureful tracked source has been modified"
git -C upstream/halflife-featureful diff --cached --quiet || fail "Featureful index has staged modifications"

FEATUREFUL_WEAPONS="upstream/halflife-featureful/dlls"
for source in m249.cpp knife.cpp shockrifle.cpp displacer.cpp grapple.cpp; do
  [[ -f "$FEATUREFUL_WEAPONS/$source" ]] || fail "Featureful native weapon source is missing: $source"
  [[ ! -e "port/gunmod/$source" ]] || fail "Duplicate Featureful weapon source found in port/gunmod: $source"
done

grep -Fq '#define WEAPON_GRAVGUN 32' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod Gravity Gun extension slot is missing"
grep -Fq '#define WEAPON_BIG_COCK 33' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod Big Cock extension slot is missing"
grep -Fq '#define WEAPON_AR2 34' port/gunmod/gunmod_weapon_ids.h || fail "Gunmod AR2 extension slot is missing"

grep -Fq 'cmake_language(DEFER' cmake/GunmodProjectInclude.cmake || fail "Extension-only deferred CMake integration is missing"
grep -Fq 'CMAKE_PROJECT_INCLUDE=' scripts/build-android-baseline.sh || fail "Android build does not load the external extension overlay"
[[ -f scripts/apply-featureful-weapon-registry.py ]] || fail "Temporary Featureful Gunmod weapon-registry adapter is missing"
grep -Fq 'apply-featureful-weapon-registry.py' scripts/build-android-baseline.sh || fail "Android build does not register Gunmod weapon IDs in Featureful"
grep -Fq 'GAME_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not back up and restore Featureful game.cpp"
python3 scripts/apply-featureful-weapon-registry.py upstream/halflife-featureful/dlls/game.cpp --check || fail "Featureful weapon-registry adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-extension-hook.py ]] || fail "Temporary Featureful multiplayer spawn hook is missing"
grep -Fq 'apply-featureful-extension-hook.py' scripts/build-android-baseline.sh || fail "Android build does not apply the multiplayer spawn hook"
grep -Fq 'MULTIPLAY_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not back up and restore Featureful multiplayer gamerules"
grep -Fq 'GameDLL_ExtensionPlayerSpawn(pPlayer);' scripts/apply-featureful-extension-hook.py || fail "Temporary Featureful multiplayer spawn callback is missing"
[[ -f scripts/apply-featureful-world-precache.py ]] || fail "Temporary Featureful per-map weapon initialization hook is missing"
grep -Fq 'apply-featureful-world-precache.py' scripts/build-android-baseline.sh || fail "Android build does not apply the per-map weapon initialization hook"
grep -Fq 'GunmodRules_PrecacheWeapons();' scripts/apply-featureful-world-precache.py || fail "Per-map weapon initialization callback is missing"
[[ -f scripts/apply-featureful-player-transition.py ]] || fail "Temporary Featureful player transition fix is missing"
[[ -f scripts/apply-featureful-crowbar-input.py ]] || fail "Temporary Featureful crowbar input adapter is missing"
grep -Fq 'apply-featureful-crowbar-input.py' scripts/build-android-baseline.sh || fail "Android build does not enable native crowbar secondary input"
grep -Fq 'void PrimaryAttack() override' scripts/apply-featureful-crowbar-input.py || fail "Crowbar alternative fire is not routed through PrimaryAttack"
grep -Fq 'GunmodCrowbarSecondaryAttack(m_pPlayer, this)' scripts/apply-featureful-crowbar-input.py || fail "Crowbar alternative fire is not routed to the Gunmod throw handler"
! grep -Fq 'CGunmodCrowbarInputMonitor' port/gunmod/flying_crowbar.cpp || fail "Obsolete crowbar polling monitor is still present"
grep -Fq 'GameDLL_ExtensionPlayerRestore(this);' scripts/apply-featureful-player-transition.py || fail "Player restore does not invoke Gunmod weapon transition repair"
grep -Fq 'CROWBAR_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore the pinned Featureful crowbar source"
grep -Fq 'apply-featureful-player-transition.py' scripts/build-android-baseline.sh || fail "Android build does not apply the player transition fix"
python3 scripts/apply-featureful-crowbar-input.py upstream/halflife-featureful/dlls/crowbar.cpp --check || fail "Featureful crowbar input adapter cannot apply cleanly"
if grep -R -nE 'git apply|apply-gunmod-rules|apply-ar2-disintegration|apply-ar2-ammo|apply-gunmod-crowbar|GUNMOD_PORT_ENABLE_GRAVGUN' scripts/build-android-baseline.sh patches 2>/dev/null; then
  fail "Build still contains a Featureful source patching step"
fi

! grep -Fq 'GUNMOD_PORT_ENABLE_GRAVGUN' upstream/halflife-featureful/dlls/CMakeLists.txt || fail "Featureful CMakeLists contains a Gunmod patch"
! grep -Fq 'WEAPON_GATEOFBABYLON' upstream/halflife-featureful/game_shared/weapon_ids.h || fail "Featureful weapon_ids.h contains a Gunmod ID"
! grep -Fq 'mp_gravgun_players' upstream/halflife-featureful/dlls/game.cpp || fail "Featureful game.cpp contains a Gunmod CVar"
! grep -Fq 'TouchGravGun' upstream/halflife-featureful/dlls/cbase.h || fail "Featureful CBaseEntity contains a Gunmod virtual hook"

ENGINE_GRADLE="upstream/xash3d-fwgs/android/app/build.gradle.kts"
[[ -f "$ENGINE_GRADLE" ]] || fail "Xash3D Android Gradle configuration is missing"
grep -Fq 'versionName = "0.21-" + getGitHash()' "$ENGINE_GRADLE" || fail "Pinned Xash3D source does not identify itself as the 0.21 engine line"

python3 scripts/audit-gunmod-source-parity.py || fail "Gunmod full-source parity inventory failed"
python3 scripts/audit-gunmod-assets.py --json >/dev/null || fail "Gunmod asset reference audit failed"
python3 scripts/audit-gunmod-hud.py || fail "Gunmod HUD manifest audit failed"

echo "OK: upstream pins, immutable Featureful source, extension overlay, and Gunmod source audits passed."
echo "Launcher and Android package configuration are intentionally left to the original Featureful SDK launcher."
echo "This verifies source integrity; it does not replace native compilation or in-game runtime tests."

python3 scripts/apply-featureful-player-transition.py upstream/halflife-featureful/dlls/player.cpp --check || fail "Featureful player transition adapter cannot apply cleanly"
