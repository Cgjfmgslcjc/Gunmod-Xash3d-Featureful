#!/usr/bin/env bash
# Co-op vote input uses the original console/chat commands.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

fail() { echo "ERROR: $*" >&2; exit 1; }
check_repo() {
  local path="$1" label="$2"
  [[ -d "$path/.git" || -f "$path/.git" ]] || fail "$label submodule is not initialized: $path"
  local actual
  actual="$(git -C "$path" rev-parse HEAD)"
  git -C "$path" diff --quiet || fail "$label submodule has unexpected tracked modifications"
  echo "OK: latest $label checkout @ $actual"
}

check_repo upstream/xash3d-fwgs "Xash3D FWGS"
check_repo upstream/halflife-featureful "Featureful SDK"
check_repo upstream/gunmod "Gunmod upstream"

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
grep -Fq '#define WEAPON_PISTOL3 37' port/gunmod/gunmod_weapon_ids.h || fail "weapon_pistol3 slot is missing"
grep -Fq '#define WEAPON_SMG3 38' port/gunmod/gunmod_weapon_ids.h || fail "weapon_smg3 slot is missing"
grep -Fq '#define WEAPON_RIFLE3 39' port/gunmod/gunmod_weapon_ids.h || fail "weapon_rifle3 slot is missing"
grep -Fq '#define WEAPON_SHOTGUN3 40' port/gunmod/gunmod_weapon_ids.h || fail "weapon_shotgun3 slot is missing"
grep -Fq '#define WEAPON_SNIPERRIFLE3 41' port/gunmod/gunmod_weapon_ids.h || fail "weapon_sniperrifle3 slot is missing"

grep -Fq 'cmake_language(DEFER' cmake/GunmodProjectInclude.cmake || fail "Extension-only deferred CMake integration is missing"
grep -Fq 'CMAKE_PROJECT_INCLUDE=' scripts/build-android-baseline.sh || fail "Android build does not load the external extension overlay"
[[ -f scripts/apply-featureful-weapon-registry.py ]] || fail "Temporary Featureful Gunmod weapon-registry adapter is missing"
grep -Fq 'apply-featureful-weapon-registry.py' scripts/build-android-baseline.sh || fail "Android build does not register Gunmod weapon IDs in Featureful"
grep -Fq 'GAME_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not back up and restore Featureful game.cpp"
python3 scripts/apply-featureful-weapon-registry.py upstream/halflife-featureful/dlls/game.cpp --check || fail "Featureful weapon-registry adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-extension-hook.py ]] || fail "Temporary Featureful multiplayer spawn hook is missing"
[[ -f scripts/apply-featureful-semclip.py ]] || fail "Temporary server-side Semiclip adapter is missing"
grep -Fq 'apply-featureful-semclip.py' scripts/build-android-baseline.sh || fail "Android build does not apply the server-side Semiclip adapter"
grep -Fq 'CBASE_HEADER_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore Featureful cbase.h after Semiclip injection"
python3 scripts/apply-featureful-semclip.py upstream/halflife-featureful/dlls/cbase.h --check || fail "Featureful server-side Semiclip adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-coop-ai.py ]] || fail "Temporary Co-op NPC no-angry adapter is missing"
[[ -f scripts/apply-featureful-coop-autosave.py ]] || fail "Temporary Co-op autosave adapter is missing"
grep -Fq 'apply-featureful-coop-autosave.py' scripts/build-android-baseline.sh || fail "Android build does not apply the Co-op autosave adapter"
grep -Fq 'TRIGGERS_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore Featureful triggers.cpp"
python3 scripts/apply-featureful-coop-autosave.py upstream/halflife-featureful/dlls/triggers.cpp --check || fail "Featureful Co-op autosave adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-coop-chat-vote.py ]] || fail "Co-op chat vote adapter is missing"
grep -Fq 'apply-featureful-coop-chat-vote.py' scripts/build-android-baseline.sh || fail "Android build does not apply the Co-op chat vote adapter"

[[ -f scripts/apply-featureful-coop-transition-barrier.py ]] || fail "Co-op all-player transition barrier adapter is missing"
grep -Fq 'apply-featureful-coop-transition-barrier.py' scripts/build-android-baseline.sh || fail "Android build does not apply the Co-op transition barrier"
python3 scripts/apply-featureful-coop-transition-barrier.py upstream/halflife-featureful/dlls/triggers.cpp --check || fail "Featureful Co-op transition barrier adapter cannot apply cleanly"
grep -Fq 'apply-featureful-coop-ai.py' scripts/build-android-baseline.sh || fail "Android build does not apply the Co-op NPC no-angry adapter"
grep -Fq 'TALKMONSTER_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore Featureful talkmonster.cpp"
python3 scripts/apply-featureful-coop-ai.py upstream/halflife-featureful/dlls/talkmonster.cpp --check || fail "Featureful Co-op NPC no-angry adapter cannot apply cleanly"
[[ -f port/gunmod/coop_checkpoint_state.cpp ]] || fail "Saveable server-side Co-op checkpoint entity is missing"
[[ -f port/gunmod/coop_checkpoint_state.h ]] || fail "Co-op checkpoint state interface is missing"
grep -Fq 'GunmodCoop_OnPlayerSpawn(player);' port/gunmod/coop.cpp || fail "Standalone Co-op spawn callback is missing"
grep -Fq 'GunmodCoop_OnPlayerGotWeapon(player, weapon);' port/gunmod/coop.cpp || fail "Standalone Co-op pickup sharing is missing"
grep -Fq 'GunmodCoop_ClientCommand(player, command)' port/gunmod/coop.cpp || fail "Standalone Co-op commands are not connected"
grep -Fq 'GunmodCoop_OnPlayerKilled(victim);' port/gunmod/coop.cpp || fail "Standalone Co-op death callback is missing"
grep -Fq 'GunmodCoop_OnBeforeChangeLevel();' port/gunmod/coop.cpp || fail "Standalone Co-op transition callback is missing"
if grep -Fq 'apply-featureful-coop-pickups.py' scripts/build-android-baseline.sh ||
   grep -Fq 'apply-featureful-coop-rules.py' scripts/build-android-baseline.sh; then
    fail "Gunmod Co-op callbacks must not be injected into Featureful native multiplayer rules"
fi
grep -Fq 'apply-featureful-extension-hook.py' scripts/build-android-baseline.sh || fail "Android build does not apply the multiplayer spawn hook"
grep -Fq 'MULTIPLAY_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not back up and restore Featureful multiplayer gamerules"
grep -Fq 'GameDLL_ExtensionPlayerSpawn(pPlayer);' scripts/apply-featureful-extension-hook.py || fail "Temporary Featureful multiplayer spawn callback is missing"
[[ -f scripts/apply-featureful-world-precache.py ]] || fail "Temporary Featureful per-map weapon initialization hook is missing"
grep -Fq 'apply-featureful-world-precache.py' scripts/build-android-baseline.sh || fail "Android build does not apply the per-map weapon initialization hook"
grep -Fq 'GunmodRules_PrecacheWeapons();' scripts/apply-featureful-world-precache.py || fail "Per-map weapon initialization callback is missing"
[[ -f scripts/apply-featureful-player-transition.py ]] || fail "Temporary Featureful player transition fix is missing"
! grep -Fq 'CGunmodCrowbarInputMonitor' port/gunmod/flying_crowbar.cpp || fail "Obsolete crowbar polling monitor is still present"
grep -Fq 'GameDLL_ExtensionPlayerRestore(this);' scripts/apply-featureful-player-transition.py || fail "Player restore does not invoke Gunmod weapon transition repair"
grep -Fq 'apply-featureful-player-transition.py' scripts/build-android-baseline.sh || fail "Android build does not apply the player transition fix"
if grep -R -nE 'git apply|apply-gunmod-rules|apply-ar2-disintegration|apply-ar2-ammo|apply-gunmod-crowbar|GUNMOD_PORT_ENABLE_GRAVGUN' scripts/build-android-baseline.sh patches 2>/dev/null; then
  fail "Build still contains a Featureful source patching step"
fi

! grep -Fq 'GUNMOD_PORT_ENABLE_GRAVGUN' upstream/halflife-featureful/dlls/CMakeLists.txt || fail "Featureful CMakeLists contains a Gunmod patch"
! grep -Fq 'WEAPON_GATEOFBABYLON' upstream/halflife-featureful/game_shared/weapon_ids.h || fail "Featureful weapon_ids.h contains a Gunmod ID"
! grep -Fq 'mp_gravgun_players' upstream/halflife-featureful/dlls/game.cpp || fail "Featureful game.cpp contains a Gunmod CVar"
! grep -Fq 'TouchGravGun' upstream/halflife-featureful/dlls/cbase.h || fail "Featureful CBaseEntity contains a Gunmod virtual hook"

ENGINE_GRADLE="upstream/xash3d-fwgs/android/app/build.gradle.kts"
[[ -f "$ENGINE_GRADLE" ]] || fail "Xash3D Android Gradle configuration is missing"

python3 scripts/audit-gunmod-source-parity.py || fail "Gunmod full-source parity inventory failed"
python3 scripts/audit-gunmod-assets.py --json >/dev/null || fail "Gunmod asset reference audit failed"
python3 scripts/audit-gunmod-hud.py || fail "Gunmod HUD manifest audit failed"

[[ -f scripts/apply-featureful-weapon-placeholders.py ]] || fail "Server-only animated placeholder adapter is missing"
grep -Fq 'apply-featureful-weapon-placeholders.py' scripts/build-android-baseline.sh || fail "Android build does not inject animated placeholders into the server DLL"
grep -Fq 'WEAPONS_SHARED_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore Featureful weapons_shared.cpp"
grep -Fq 'gunmod_client_weapons.cpp' cmake/GunmodProjectInclude.cmake || fail "Client weapon metadata source is missing"
grep -Fq 'jumpkit_shared.cpp' cmake/GunmodProjectInclude.cmake || fail "Shared Jump Kit prediction source is missing from client build"
grep -Fq 'target_sources(client PRIVATE' cmake/GunmodProjectInclude.cmake || fail "Gunmod client metadata/shared sources are not attached"
! grep -Fq '#ifndef CLIENT_DLL' scripts/apply-featureful-weapon-placeholders.py || fail "Five configurable weapon placeholders are still excluded from the client"
python3 scripts/apply-featureful-weapon-placeholders.py upstream/halflife-featureful/dlls/weapons_shared.cpp --check || fail "Shared animated placeholder adapter cannot apply cleanly"
grep -Fq '#ifndef CLIENT_DLL' scripts/apply-gunmod-jumpkit-pm.py || fail "Jump Kit PM hooks are not excluded from the client build"
echo "OK: upstream pins, immutable Featureful source, server-only animated placeholders, and Gunmod source audits passed."
[[ -f scripts/apply-gunmod-jumpkit-pm.py ]] || fail "Temporary shared Jump Kit PM_Move adapter is missing"
grep -Fq 'apply-gunmod-jumpkit-pm.py' scripts/build-android-baseline.sh || fail "Android build does not apply shared Jump Kit PM_Move hooks"
grep -Fq 'PM_SHARED_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore the shared movement source"
grep -Fq 'jumpkit_shared.cpp' cmake/GunmodProjectInclude.cmake || fail "Jump Kit server movement implementation is missing"
grep -Fq 'jumpkit.cpp' cmake/GunmodProjectInclude.cmake || fail "Jump Kit pickup entity is not attached to the server target"
python3 scripts/apply-gunmod-jumpkit-pm.py upstream/halflife-featureful/pm_shared/pm_shared.cpp --check || fail "Featureful shared movement adapter cannot apply cleanly"

echo "Launcher and Android package configuration are intentionally left to the original Featureful SDK launcher."
echo "This verifies source integrity; it does not replace native compilation or in-game runtime tests."

python3 scripts/apply-featureful-player-transition.py upstream/halflife-featureful/dlls/player.cpp --check || fail "Featureful player transition adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-bot-collision.py ]] || fail "Single-player Bot collision adapter is missing"
grep -Fq 'apply-featureful-bot-collision.py' scripts/build-android-baseline.sh || fail "Android build does not apply the Bot collision adapter"
python3 scripts/apply-featureful-bot-collision.py upstream/halflife-featureful/dlls/cbase.cpp --check || fail "Featureful Bot collision adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-bot-respawn.py ]] || fail "Cbot respawn identity adapter is missing"
grep -Fq 'apply-featureful-bot-respawn.py' scripts/build-android-baseline.sh || fail "Android build does not preserve Cbot Fake Client identity on respawn"
python3 scripts/apply-featureful-bot-respawn.py upstream/halflife-featureful/dlls/player.cpp --check || fail "Featureful Cbot respawn identity adapter cannot apply cleanly"
[[ -f scripts/apply-featureful-hud-colorful.py ]] || fail "Server-authoritative HUD color player hook is missing"
grep -Fq 'apply-featureful-hud-colorful.py' scripts/build-android-baseline.sh || fail "Android build does not apply the server HUD color hook"
grep -Fq 'PLAYER_BACKUP' scripts/build-android-baseline.sh || fail "Android build does not restore Featureful player.cpp after HUD color injection"
python3 scripts/apply-featureful-hud-colorful.py upstream/halflife-featureful/dlls/player.cpp --check || fail "Featureful server HUD color hook cannot apply cleanly"
[[ -f scripts/apply-gunmod-hud-colorful.py ]] || fail "Server-driven HUD color client receiver is missing"
grep -Fq 'apply-gunmod-hud-colorful.py' scripts/build-android-baseline.sh || fail "Android build does not inject the HUD color receiver"
for backup in HUD_UTIL_BACKUP HUD_RENDERER_BACKUP HUD_MSG_BACKUP; do
  grep -Fq "$backup" scripts/build-android-baseline.sh || fail "Android build does not restore temporary Featureful HUD source: $backup"
done
python3 scripts/apply-gunmod-hud-colorful.py upstream/halflife-featureful/cl_dll/cl_util.h upstream/halflife-featureful/cl_dll/hud_renderer.cpp upstream/halflife-featureful/cl_dll/hud_msg.cpp --check || fail "Featureful client HUD color receiver cannot apply cleanly"
python3 scripts/apply-featureful-gameplay-rules.py upstream/halflife-featureful/dlls/game.cpp upstream/halflife-featureful/dlls/game.h upstream/halflife-featureful/dlls/monsters.cpp upstream/halflife-featureful/dlls/multiplay_gamerules.cpp upstream/halflife-featureful/dlls/gamerules.cpp --check upstream/halflife-featureful/dlls/client.cpp upstream/halflife-featureful/dlls/combat.cpp || fail "Featureful gameplay-rules adapter cannot apply cleanly"
python3 scripts/apply-featureful-mode-coordinator.py upstream/halflife-featureful/dlls/gamerules.cpp upstream/halflife-featureful/dlls/client.cpp --check || fail "Gunmod mode coordinator cannot capture Co-op before game.cfg"
grep -Fq "GunmodModes_CaptureRequestedCoop();" scripts/apply-featureful-mode-coordinator.py || fail "Co-op request is not captured before game.cfg"
grep -Fq "const bool hadCapturedCoopRequest = g_requestedCoopCaptured;" port/gunmod/multiplayer_modes.cpp || fail "Captured Co-op request is not retained before clearing its pending flag"
grep -Fq "if (hadCapturedCoopRequest)" port/gunmod/multiplayer_modes.cpp || fail "Captured Co-op request is not consumed on each GameRules installation"
grep -Fq "g_requestedCoopBeforeGameConfig" port/gunmod/multiplayer_modes.cpp || fail "Pre-game.cfg Co-op request snapshot is missing"
python3 scripts/apply-featureful-multiplayer-corpse-fade.py upstream/halflife-featureful/dlls/monsters.cpp --check || fail "Featureful multiplayer-only corpse fade adapter cannot apply cleanly"
grep -Fq "if( ShouldFadeOnDeath() )" upstream/halflife-featureful/dlls/schedule.cpp || fail "Featureful death animation no longer calls ShouldFadeOnDeath"
grep -Fq "SUB_StartFadeOut();" upstream/halflife-featureful/dlls/schedule.cpp || fail "Featureful death animation fade path is missing"
python3 scripts/apply-featureful-ctf-target-id.py upstream/halflife-featureful/dlls/player.cpp --check || fail "Featureful multiplayer player target HUD adapter cannot apply cleanly"
grep -Fq 'SetDefaultPlayerTeam(player)' port/gunmod/bot_ai.cpp || fail "CTF FakeClient bots are not assigned to a team"
grep -Fq '!other->IsPlayer()' port/gunmod/ctf_mode.cpp || fail "CTF team balancing does not include FakeClient bots"

if grep -Fq 'CVAR_SET_STRING("coop", "1")' scripts/apply-featureful-gameplay-rules.py ||
   grep -Fq 'gpGlobals->coop = 1;' scripts/apply-featureful-gameplay-rules.py; then
  fail "Gameplay-rules adapter still forces Coop globally and can break Deathmatch damage rules"
fi
grep -Fq 'GunmodModes_CoopEnabled()' scripts/apply-featureful-coop-transition-barrier.py || fail "Co-op transition barrier is not keyed to Gunmod's independent mode flag"
grep -Fq 'GunmodModes_CoopEnabled()' scripts/apply-featureful-coop-ai.py || fail "Co-op NPC behavior is not keyed to Gunmod's independent mode flag"
grep -Fq 'GunmodModes_CoopEnabled()' scripts/apply-featureful-coop-autosave.py || fail "Co-op autosave is not keyed to Gunmod's independent mode flag"
grep -Fq 'mp_gunmod_coop' port/gunmod/multiplayer_modes.cpp || fail "Independent Co-op mode CVar is missing"
grep -Fq 'gpGlobals->coop = coop ? 1 : 0;' port/gunmod/multiplayer_modes.cpp || fail "Co-op runtime global is not synchronized with the standalone mode"
grep -Fq 'gpGlobals->coop = 1;' port/gunmod/coop.cpp || fail "Standalone Co-op does not preserve Featureful's Co-op runtime paths"
grep -Fq 'allZombiesEliminated = livingZombies == 0 && livingHumans > 0' port/gunmod/zombie_mode.cpp || fail "Zombie mode does not award humans a win when all zombies are eliminated"
if grep -Fq 'g_bGunmodTransitionCoop =' scripts/apply-featureful-gameplay-rules.py; then
   fail "Transition adapter still snapshots Featureful's native Co-op mode"
fi
if grep -Fq 'CVAR_SET_STRING("coop", "1")' scripts/apply-featureful-gameplay-rules.py ||
   grep -Fq 'gpGlobals->coop = 1;' scripts/apply-featureful-gameplay-rules.py; then
  fail "Gameplay-rules adapter still forces Coop globally and can break Deathmatch damage rules"
fi
