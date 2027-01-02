#!/usr/bin/env python3
"""Validate Gunmod client/server translation-unit ownership."""
from __future__ import annotations
import sys
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "cmake" / "GunmodProjectInclude.cmake"
GUNMOD = ROOT / "port" / "gunmod"

EXPECTED = {
    "server": {
        "ar2.cpp", "big_cock.cpp", "gunmod_rules.cpp", "multiplayer_modes.cpp", "zombie_mode.cpp", "ctf_mode.cpp", "ctf_entities.cpp", "ctf_powerups.cpp", "gunmod_mod_identity.cpp", "gunmod_entity_registry.cpp", "gunmod_script_entity.cpp", "coop.cpp", "coop_checkpoint_state.cpp", "prop.cpp", "buildblock.cpp",
        "gravgun.cpp", "ar2ball.cpp", "volumetric_light.cpp", "ar2_ammo.cpp", "ar2_server.cpp",
        "big_cock_ammo.cpp", "flying_crowbar.cpp", "bottle.cpp",
        "gmgrenade.cpp", "gateofbabylon.cpp", "portalgun.cpp", "jumpkit.cpp", "jumpkit_shared.cpp",
        "bot_drop_memory.cpp", "bot_cliff_behavior.cpp", "bot_panic_fall.cpp", "bot_chat_lines.cpp", "bot_chat_interaction.cpp", "bot_ai.cpp", "bot_collision.cpp", "bot_singleplayer.cpp",
    },
    "client": {"gunmod_client_weapons.cpp", "buildblock_client.cpp"},
}

def source_list(text: str, marker_name: str) -> set[str]:
    marker = f"set(_gunmod_{marker_name}_sources"
    start = text.find(marker)
    if start < 0:
        raise RuntimeError(f"missing CMake source list: {marker_name}")
    opening = text.find("(", start)
    closing = text.find(")", opening + 1)
    if opening < 0 or closing < 0:
        raise RuntimeError(f"malformed CMake source list: {marker_name}")
    prefix = "${_gunmod_root}/"
    return {
        line.split(prefix, 1)[1].split('"', 1)[0]
        for line in text[opening + 1:closing].splitlines() if prefix in line
    }

def check_preprocessor_balance(path: Path) -> list[str]:
    stack: list[int] = []
    failures: list[str] = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        stripped = line.lstrip()
        if not stripped.startswith("#"):
            continue
        parts = stripped[1:].strip().split(None, 1)
        directive = parts[0] if parts else ""
        if directive in {"if", "ifdef", "ifndef"}:
            stack.append(number)
        elif directive == "endif":
            if not stack:
                failures.append(f"{path.name}:{number}: unmatched #endif")
            else:
                stack.pop()
        elif directive in {"else", "elif"} and not stack:
            failures.append(f"{path.name}:{number}: #{directive} without opening conditional")
    failures.extend(f"{path.name}:{line}: unclosed preprocessor conditional" for line in stack)
    return failures

def main() -> int:
    text = CMAKE.read_text(encoding="utf-8")
    lists = {
        "server": source_list(text, "server"),
        "client": source_list(text, "client"),
    }
    failures: list[str] = []
    for name, expected in EXPECTED.items():
        actual = lists[name]
        if actual != expected:
            failures.append(f"{name} source ownership mismatch; missing={sorted(expected-actual)}, unexpected={sorted(actual-expected)}")
        for source in actual:
            if not (GUNMOD / source).is_file():
                failures.append(f"{name} source does not exist: {source}")

    # Functional testing defaults to ARM64, while the CI release matrix
    # independently builds and verifies every supported Android ABI.
    build_script = (ROOT / "scripts" / "build-android-baseline.sh").read_text(encoding="utf-8")
    supported_abis = ("arm64-v8a", "armeabi-v7a", "x86", "x86_64")
    if not all(abi in build_script for abi in supported_abis):
        failures.append("Android build script must retain support for all four ABIs")
    if 'ABI_FILTERS="arm64-v8a"' not in build_script:
        failures.append("Android functional-test default must remain ARM64-only")
    native_workflow = (ROOT / ".github" / "workflows" / "android-native-compile.yml").read_text(encoding="utf-8")
    if "- arm64-v8a" not in native_workflow:
        failures.append("native-library workflow must build ARM64")
    for abi in supported_abis[1:]:
        if f"- {abi}" in native_workflow:
            failures.append(f"Non-ARM64 ABI is forbidden during functional testing: {abi}")
    for forbidden in ("gunmod_client_weapons.cpp", "GUNMOD_EXTENSION_CLIENT"):
        if forbidden in text.split("target_sources(server", 1)[-1].split(")", 1)[0]:
            failures.append(f"server source list contains client-only metadata: {forbidden}")

    # Build Block server collision and client surface rendering contract.
    buildblock = (GUNMOD / "buildblock.cpp").read_text(encoding="utf-8")
    buildblock_client = (GUNMOD / "buildblock_client.cpp").read_text(encoding="utf-8")
    render_patch = (ROOT / "scripts" / "apply-featureful-buildblock-render.py").read_text(encoding="utf-8")
    sprite_generator = (ROOT / "scripts" / "generate-buildblock-sprite.py").read_text(encoding="utf-8")
    for token in ("SOLID_BBOX", "BUILDBLOCK_TEXTURE", "UTIL_SetSize"):
        if token not in buildblock:
            failures.append(f"Build Block server collision contract is missing: {token}")
    for token in ("TRI_QUADS", "SpriteTexture", "DrawCube", "GunmodBuildBlock_AddEntity", "GunmodBuildBlock_Draw"):
        if token not in buildblock_client:
            failures.append(f"Build Block surface renderer is missing: {token}")
    for token in ("HUD_AddEntity", "HUD_DrawNormalTriangles", "GunmodBuildBlock_Draw"):
        if token not in render_patch:
            failures.append(f"Build Block post-world renderer hook is missing: {token}")
    if "models/xash/error.mdl" in buildblock:
        failures.append("Build Block must not use the rejected StudioMDL placeholder")
    if 'struct.pack("<10i"' not in sprite_generator:
        failures.append("Build Block deterministic SPR texture generator is missing")
    if "apply-featureful-buildblock-render.py" not in build_script:
        failures.append("Android build does not apply the Build Block renderer hook")
    if "TRI_RENDER_FILE" not in build_script or "TRI_RENDER_BACKUP" not in build_script:
        failures.append("Build Block tri.cpp hook is not restored after Android builds")

    for name in ("ar2_ammo.cpp", "ar2_server.cpp", "big_cock_ammo.cpp"):
        source = (GUNMOD / name).read_text(encoding="utf-8")
        if "#ifndef CLIENT_DLL" not in source or "#error" not in source:
            failures.append(f"{name} lacks a compile-time server-only guard")

    # Dynamic classname creation is attached to Featureful's existing
    # Server_GetPhysicsInterface export by a temporary build-time source patch.
    dynamic_patch = (ROOT / "scripts" / "apply-featureful-physics-api.py").read_text(encoding="utf-8")
    dynamic_entity = (GUNMOD / "gunmod_script_entity.cpp").read_text(encoding="utf-8")
    dynamic_registry = (GUNMOD / "gunmod_entity_registry.cpp").read_text(encoding="utf-8")
    for token in (
        "Server_GetPhysicsInterface",
        "version != 6",
        "GunmodPhysicsInterfacePrefix",
        "physics->SV_CreateEntity = GunmodScriptEntity_CreateDynamic;",
        "GunmodEntityRegistry_LoadDefaultFiles();",
    ):
        if token not in dynamic_patch:
            failures.append(f"Featureful dynamic entity factory patch is missing: {token}")
    if '#include "enginecallback.h"' not in dynamic_registry:
        failures.append("Dynamic entity registry must include engine callbacks for ALERT/FREE_FILE")
    if "void GunmodEntityRegistry_LoadDefaultFiles(void)" not in dynamic_registry:
        failures.append("Dynamic entity registry early-load bridge is missing")
    for token in (
        "GunmodEntityRegistry::Find(classname)",
        'definition->type != "prop" && definition->type != "entity"',
        "GetClassPtr((CGunmodScriptEntity*)&ent->v)",
    ):
        if token not in dynamic_entity:
            failures.append(f"Dynamic entity classname adapter is missing: {token}")
    if "gunmod_physics_interface.cpp" in lists["server"] or "gunmod_physics_interface.cpp" in lists["client"]:
        failures.append("Duplicate Gunmod PhysicsAPI export source must not be compiled")

    volumetric = (GUNMOD / "volumetric_light.cpp").read_text(encoding="utf-8")
    for token in ("env_volumetric_light", "CBeam::BeamCreate", "sprites/laserbeam.spr", "SF_BEAM_TEMPORARY"):
        if token not in volumetric:
            failures.append(f"Volumetric light prototype is missing: {token}")

    for name in ("ar2.cpp", "ar2_server.cpp", "ar2_ammo.cpp", "ar2ball.cpp",
                 "big_cock.cpp", "big_cock_ammo.cpp", "jumpkit.cpp", "jumpkit_shared.cpp"):
        failures.extend(check_preprocessor_balance(GUNMOD / name))

    placeholder_source = (ROOT / "scripts" / "apply-featureful-weapon-placeholders.py").read_text(encoding="utf-8")
    for token in (
        "class CPistol3 : public CPistol",
        "class CSMG3 : public CSMG",
        "class CRifle3 : public CRifle",
        "class CShotgun3 : public CShotgun2",
        "class CSniperRifle3 : public CSniperRifle2",
        "WEAPON_PISTOL3", "WEAPON_SMG3", "WEAPON_RIFLE3",
        "WEAPON_SHOTGUN3", "WEAPON_SNIPERRIFLE3",
        "LINK_WEAPON_TO_CLASS(weapon_pistol3, CPistol3)",
        "LINK_WEAPON_TO_CLASS(weapon_smg3, CSMG3)",
        "LINK_WEAPON_TO_CLASS(weapon_rifle3, CRifle3)",
        "LINK_WEAPON_TO_CLASS(weapon_shotgun3, CShotgun3)",
        "LINK_WEAPON_TO_CLASS(weapon_sniperrifle3, CSniperRifle3)",
    ):
        if token not in placeholder_source:
            failures.append(f"Server-only inherited animated weapon placeholder source is incomplete: {token}")
    pm_patch = (ROOT / "scripts" / "apply-gunmod-jumpkit-pm.py").read_text(encoding="utf-8")
    if pm_patch.count("#ifndef CLIENT_DLL") != pm_patch.count("#endif"):
        failures.append("Jump Kit PM_Move hooks are not safely excluded from client builds")
    for name in ("ar2.cpp", "big_cock.cpp"):
        source = (GUNMOD / name).read_text(encoding="utf-8")
        if "LINK_WEAPON_TO_CLASS" not in source:
            failures.append(f"{name} does not register its server weapon class")

    coop = (GUNMOD / "coop.cpp").read_text(encoding="utf-8")
    for token in ("GunmodCoop_OnPlayerSpawn", "GunmodCoop_OnPlayerGotWeapon", "GunmodCoop_OnPlayerGotItem", "GunmodCoop_OnPlayerGotAmmo", "GunmodCoop_ClientCommand", "GunmodCoop_OnPlayerKilled", "GunmodCoop_OnAutosave", "coop_checkpoint", "coop_loadcheckpoint", "coop_checkpoint_list", "MAX_GUNMOD_COOP_SHARED_WEAPONS", "GunmodCoopCheckpoint_Push", "GunmodCoopCheckpoint_Read", "GunmodCoop_OnBeforeChangeLevel"):
        if token not in coop:
            failures.append(f"Co-op pickup-sharing implementation is missing: {token}")
    checkpoint_state = (GUNMOD / "coop_checkpoint_state.cpp").read_text(encoding="utf-8")
    for token in ("IMPLEMENT_SAVERESTORE(CGunmodCoopCheckpointState, CPointEntity)", "FCAP_ACROSS_TRANSITION", "DEFINE_ARRAY(CGunmodCoopCheckpointState, m_vecOrigins"):
        if token not in checkpoint_state:
            failures.append(f"Co-op checkpoint save/transition persistence is missing: {token}")
    semclip_patch = (ROOT / "scripts" / "apply-featureful-semclip.py").read_text(encoding="utf-8")
    for token in ("GunmodZombie_IsPlayerZombie(this)",
                  "const int infectionTeamMask = 0x30000000",
                  "(pe->iuser4 & infectionTeamMask) == (pmove->iuser4 & infectionTeamMask)",
                  "GunmodCTF_GetPlayerTeamIndex(this)",
                  "const int ctfTeamMask = 0x0C000000",
                  "(pe->iuser4 & ctfTeamMask) == (pmove->iuser4 & ctfTeamMask)",
                  "GunmodCTF_ShouldIgnoreTeammateCollision(edict(), pOther->edict())",
                  "if (pe && pe->player && (pe->iuser4 & 0x40000000))"):
        if token not in semclip_patch:
            failures.append(f"Featureful player collision policy is missing: {token}")
    if "GunmodCTF_ShouldIgnorePMPlayer(pmove->player_index, pe->info)" in semclip_patch:
        failures.append("CTF must not unconditionally filter player physents in shared PM")
    for token in (
        "void PlayerSpawn(CBasePlayer* player) override",
        "GunmodCoop_OnPlayerSpawn(player);",
        "GunmodCoop_OnPlayerGotWeapon(player, weapon);",
        "GunmodCoop_OnPlayerGotItem(player, item);",
        "GunmodCoop_OnPlayerGotAmmo(player, name, count);",
        "GunmodCoop_ClientCommand(player, command)",
        "GunmodCoop_OnPlayerKilled(victim);",
        "GunmodCoop_OnBeforeChangeLevel();",
        "GunmodCoop_Think();",
        "gpGlobals->coop = 1;"
    ):
        if token not in coop:
            failures.append(f"Standalone Gunmod Co-op GameRules hook is missing: {token}")
    build_script = (ROOT / "scripts" / "build-android-baseline.sh").read_text(encoding="utf-8")
    if "apply-featureful-coop-pickups.py" in build_script or "apply-featureful-coop-rules.py" in build_script:
        failures.append("Gunmod Co-op callbacks must not be injected into Featureful's native multiplayer rules")

    zombie = (GUNMOD / "zombie_mode.cpp").read_text(encoding="utf-8")
    for token in (
        "GunmodZombie_GiveSpawnLoadout",
        "mp_zombie_duration",
        "m_roundDeadline",
        "timeExpired",
        '"models/player/hgrunt/hgrunt.mdl"',
        "kHumanHecuModelCandidates",
        '"recon"',
        '"dril"',
        '"shephard"',
        "pfnLoadFileForMe",
        "pfnFreeFile",
        "DiscoverHumanHecuModels",
        "original.humanModel",
        "GunmodZombie_RestorePlayerModel",
        '"zombie/zo_alert10.wav"',
        '"zombie/zo_attack1.wav"',
        '"zombie/zo_pain1.wav"',
        '"zombie/claw_strike1.wav"',
        "PlayZombieVoice",
        "PlayZombieClawHit",
        "RemoveAllItems(STRIP_ALL_ITEMS)",
        '"weapon_crowbar"',
        '"你的身份：人类',
        '"你的身份：僵尸',
        "kHumanWeaponPool",
        "CBasePlayerWeapon* activeWeapon = attackingPlayer->m_pActiveItem;",
        "Opposing infection teams can always damage one another",
        "pending.pendingRespawn = true;",
        "pending.pendingObserver = true;",
        "FPlayerCanRespawn(CBasePlayer* player) override",
        "StartObserver(destination, viewAngles)",
        "allRealPlayersEliminated",
        "pendingRealRespawns",
        "player->TakeDamage(world, world, infectionDamage)",
        "TE_BLOODSTREAM",
        "initialZombieCount = connectedPlayers >= 9 ? connectedPlayers / 9 : 1",
        "RANDOM_LONG(i, kPoolCount - 1)",
        '"vox/ten.wav"',
        '"vox/one.wav"',
        "BroadcastZombieMessage",
        "PlayZombieCountdownSound",
        "PRECACHE_SOUND(kCountdownSounds[i])",
        "游戏正式开始",
    ):
        if token not in zombie:
            failures.append(f"Zombie Infection role loadout or countdown feature is missing: {token}")
    if '"models/player/zombie/zombie.mdl"' not in zombie:
        failures.append("Zombie Infection player model precache is missing")

    rules = (GUNMOD / "gunmod_rules.cpp").read_text(encoding="utf-8")
    if "GunmodCTF_RegisterCVars();" not in rules:
        failures.append("CTF score-limit CVar must register during GameDLLInit before game.cfg")

    for token in (
        'g_engfuncs.pfnAddServerCommand("ctf", GM_CTF);',
        'static void GM_CTF()',
        'CVAR_SET_STRING("mp_ctf", "1");',
        'CVAR_SET_STRING("mp_ctf", "0");',
        'CVAR_SET_STRING("deathmatch", "1");',
        'CVAR_SET_STRING("coop", "0");',
        'CVAR_SET_STRING("deathmatch", g_szCTFPreviousDeathmatch);',
        "g_bCTFPreviousModeSaved = true;",
        "g_bCTFPreviousModeSaved = false;",
        'SERVER_COMMAND(command);',
    ):
        if token not in rules:
            failures.append(f"CTF console activation command is incomplete: {token}")

    ctf_command_start = rules.find("static void GM_CTF()")
    ctf_command_end = rules.find("\nenum\n{", ctf_command_start)
    if ctf_command_start < 0 or ctf_command_end < 0:
        failures.append("CTF command handler could not be isolated for audit")
    else:
        ctf_command = rules[ctf_command_start:ctf_command_end]
        if "SERVER_EXECUTE();" in ctf_command:
            failures.append("CTF map reload must not execute synchronously inside its command callback")

    ctf_rules_patch = (ROOT / "scripts" / "apply-featureful-ctf-rules.py").read_text(encoding="utf-8")
    gameplay_rules_patch = (ROOT / "scripts" / "apply-featureful-gameplay-rules.py").read_text(encoding="utf-8")
    if "g_bGunmodTransitionRulesPending = false;" not in gameplay_rules_patch:
        failures.append("mp_allowmonsters transition snapshot must clear before StartFrame")
    mode_values = (ROOT / "port" / "gunmod" / "multiplayer_modes.cpp").read_text(encoding="utf-8")
    if 'if (ctf || zombie)' not in mode_values or 'CVAR_SET_STRING("mp_gunmod_coop", "0")' not in mode_values:
        failures.append("CTF/Zombie activation must override the independent Co-op mode flag")
    if "GunmodModes_CaptureRequestedCoop()" not in mode_values:
        failures.append("Co-op request capture function is missing")
    if "void GunmodModes_CompleteMapLoad()" not in mode_values or "g_coopRestoreAfterLoad = coop != 0;" not in mode_values:
        failures.append("Co-op must schedule a one-shot post-load restoration")
    if "GunmodModes_CompleteMapLoad();" not in (ROOT / "scripts" / "apply-featureful-mode-coordinator.py").read_text(encoding="utf-8"):
        failures.append("Co-op post-load restoration hook is not connected to the first server frame")
    coop_apply_start = mode_values.find("void GunmodModes_ApplyPendingBeforeGameRules()")
    coop_apply_end = mode_values.find("\nvoid GunmodModes_EnforceExclusive()", coop_apply_start)
    coop_apply_body = mode_values[coop_apply_start:coop_apply_end] if coop_apply_start >= 0 and coop_apply_end > coop_apply_start else ""
    if 'if (!ReadModeValue("mp_gunmod_modes_initialized"))' not in coop_apply_body:
        failures.append("Co-op initialization guard is missing")
    if "coop = nativeCoop;" not in coop_apply_body or coop_apply_body.find("coop = nativeCoop;") < coop_apply_body.find('if (!ReadModeValue("mp_gunmod_modes_initialized"))'):
        failures.append("Initial captured native coop import must remain inside initialization guard")
    if "else if (hadCapturedCoopRequest && nativeCoop && !ctf && !zombie)" not in coop_apply_body:
        failures.append("Captured coop 1 requests must override stale persistent state after initialization")
    if 'CVAR_SET_STRING("coop", coop ? "1" : "0");' not in coop_apply_body or "gpGlobals->coop = coop ? 1 : 0;" not in coop_apply_body:
        failures.append("Co-op persistent mode must reassert public CVar and engine global before GameRules selection")
    if 'if (CVAR_GET_FLOAT("coop") != 0.0f || CVAR_GET_FLOAT("mp_gunmod_coop") != 0.0f)' not in ctf_rules_patch:
        failures.append("Co-op GameRules selector must use persistent mp_gunmod_coop state")
    restore_hook = "Gunmod_RestoreTransitionRules();"
    if restore_hook not in gameplay_rules_patch:
        failures.append("Featureful transition restore hook is missing")
    if "restore_call =" not in ctf_rules_patch:
        failures.append("CTF selector must define a transition restore call matcher")
    if "source.count(restore_call) == 1" not in ctf_rules_patch or "source.count(restore_call) == 0" not in ctf_rules_patch:
        failures.append("CTF selector must accept an existing restore call or install the fallback")
    if 'source.index("#endif", source.index(restore_call))' not in ctf_rules_patch:
        failures.append("CTF selector must be inserted after transition restoration")
    for token in (
        'gpGlobals->deathmatch && !gpGlobals->coop && CVAR_GET_FLOAT("mp_ctf") != 0.0f',
        "GunmodCTF_InstallGameRules()",
        "GunmodCTF_RestoreTeamList()",
    ):
        if token not in ctf_rules_patch:
            failures.append(f"CTF GameRules selection or mode isolation is missing: {token}")

    ctf_entities = (GUNMOD / "ctf_entities.cpp").read_text(encoding="utf-8")
    for token in (
        'LINK_ENTITY_TO_CLASS(info_player_team1, CGunmodCTFSpawnPoint)',
        'LINK_ENTITY_TO_CLASS(info_player_team2, CGunmodCTFSpawnPoint)',
        'LINK_ENTITY_TO_CLASS(ctf_bluespawn, CGunmodCTFSpawnPoint)',
        'LINK_ENTITY_TO_CLASS(ctf_redspawn, CGunmodCTFSpawnPoint)',
        'strncpyEnsureTermination(m_teamName, "Black Mesa")',
        'strncpyEnsureTermination(m_teamName, "Opposing Force")',
        "bool GunmodCTF_GetSpawnOrigin(CBasePlayer* player, edict_t* spot, Vector& origin)",
        "UTIL_TraceHull(candidate, candidate, dont_ignore_monsters",
        "UTIL_TraceLine(floorStart, floorEnd, dont_ignore_monsters",
        "floor.vecPlaneNormal[2] <= 0.55f",
        "nearestPlayer > bestScore",
    ):
        if token not in ctf_entities:
            failures.append(f"AG66/OP4 CTF spawn compatibility or safe placement is missing: {token}")
    ctf_mode_spawn = (GUNMOD / "ctf_mode.cpp").read_text(encoding="utf-8")
    if "GunmodCTF_GetSpawnOrigin(player, spot, spawnOrigin);" not in ctf_mode_spawn:
        failures.append("CTF GameRules does not apply the collision-safe spawn position")
    ctf_powerups = (GUNMOD / "ctf_powerups.cpp").read_text(encoding="utf-8")
    if "constexpr bool kCTFPowerupsEnabled = false;" not in ctf_powerups:
        failures.append("OP4 CTF powerups must remain disabled until their map entities are validated")
    if "if (!kCTFPowerupsEnabled)" not in ctf_powerups:
        failures.append("Disabled OP4 CTF powerups must be inert during entity Spawn")
    powerup_reset_start = ctf_powerups.find("void GunmodCTFPowerups_Reset()")
    powerup_reset_end = ctf_powerups.find("\n}", powerup_reset_start)
    powerup_reset_body = ctf_powerups[powerup_reset_start:powerup_reset_end] if powerup_reset_start >= 0 and powerup_reset_end >= 0 else ""
    if "state.player" in powerup_reset_body or "CBaseEntity::Instance" in powerup_reset_body:
        failures.append("CTF powerup reset must not dereference previous-map players")
    if "g_playerPowerups[i] = {};" not in powerup_reset_body:
        failures.append("CTF powerup reset must clear each cached player state")
    reset_start = ctf_entities.find("static void ResetAll()")
    reset_end = ctf_entities.find("\n    }", reset_start)
    reset_body = ctf_entities[reset_start:reset_end] if reset_start >= 0 and reset_end >= 0 else ""
    if "memset(g_flags, 0, sizeof(g_flags));" not in reset_body:
        failures.append("CTF ResetAll must clear stale map flag references")
    if "ReturnHome()" in reset_body:
        failures.append("CTF ResetAll must not call old-map flag entities during GameRules installation")
    ctf_entities_source = (GUNMOD / "ctf_entities.cpp").read_text(encoding="utf-8")
    if ("bool GetBotObjectiveInternal(" not in ctf_entities_source or
        "bool GunmodCTF_GetBotObjective(" not in ctf_entities_source):
        failures.append("CTF Bot objective API must be exported outside the entity implementation namespace")
    ctf_bot_api = (GUNMOD / "ctf_entities.h").read_text(encoding="utf-8")
    for token in ("GunmodCTF_GetBotObjective", "GUNMOD_CTF_BOT_RETURN_FLAG",
                  "GUNMOD_CTF_BOT_HUNT_CARRIER", "GUNMOD_CTF_BOT_ESCORT_CARRIER"):
        if token not in ctf_bot_api:
            failures.append(f"CTF Bot objective interface is missing: {token}")
    bot_ai_ctf = (GUNMOD / "bot_ai.cpp").read_text(encoding="utf-8")
    for token in ("GunmodCTF_GetBotObjective(botPlayer", "GUNMOD_CTF_BOT_RETURN_FLAG",
                  "GUNMOD_CTF_BOT_ESCORT_CARRIER", "GunmodCTF_IsActive()"):
        if token not in bot_ai_ctf:
            failures.append(f"CTF Bot objective behavior is missing: {token}")
    for token in ("ctfPriorityRole == GUNMOD_CTF_BOT_HUNT_CARRIER",
                  "state.enemy = ctfPriorityEnemy;",
                  "ctfRole == GUNMOD_CTF_BOT_HUNT_CARRIER",
                  "Vector ctfRouteGoal;",
                  "state.ctfRouteUntil > now",
                  "state.ctfRouteYaw = moveYaw",
                  "state.ctfRouteUntil = 0.0f"):
        if token not in bot_ai_ctf:
            failures.append(f"CTF Bot carrier combat or stable detour routing is missing: {token}")

    if "kFlagAlarmSound" in ctf_entities:
        failures.append("Obsolete generic CTF alarm sound reference remains")
    for token in ('"ctf/bm_flagtaken.wav"', '"ctf/soldier_flagtaken.wav"',
                  "PRECACHE_SOUND(kBlackMesaFlagTakenSound);",
                  "PRECACHE_SOUND(kOpposingForceFlagTakenSound);",
                  "PlayFlagAlarm(edict(), team);", "ATTN_NONE"):

        if token not in ctf_entities:
            failures.append(f"CTF enemy flag pickup alarm is missing: {token}")

    for token in (
        "duplicate flag for team",
        "g_playerFlags[index] = {};",
        "GunmodCTF_AddCapture(baseTeam);",
        "GunmodCTF_ResetMatchScores();",
        "carried.entity->Team() == baseTeam",
        "g_flags[ownFlagTeam].entity->IsHome()",
    ):
        if token not in ctf_entities:
            failures.append(f"CTF flag state safety/capture rule is missing: {token}")

    ctf_powerups = (GUNMOD / "ctf_powerups.cpp").read_text(encoding="utf-8")
    for token in ("item_ctflongjump", "item_ctfportablehev", "item_ctfregeneration",
                  "item_ctfaccelerator", "item_ctfbackpack", "info_ctfspawn_powerup",
                  "GunmodCTFPowerups_ScaleDamage", "GunmodCTFPowerups_DropPlayer",
                  "CTFPowerupType::PortableHEV", "CTFPowerupType::Regeneration",
                  "CTFPowerupType::Accelerator", "CTFPowerupType::Backpack",
                  "models/w_jumppack.mdl", "models/w_porthev.mdl",
                  "models/w_health.mdl", "models/w_accelerator.mdl",
                  "models/w_backpack.mdl", "mp_ctf_powerup_respawn",
                  "kIgnoreSpawnTeamFlag"):
        if token not in ctf_powerups:
            failures.append(f"CTF powerup implementation is incomplete: {token}")
    for token in ("ApplyBackpackClipSizes(player, *state)", "RestoreBackpackClipSizes(*state)",
                  "GiveBackpackAmmo(player)"):
        if token not in ctf_powerups:
            failures.append(f"CTF backpack behavior is missing: {token}")
    ctf_entities_powerup = (GUNMOD / "ctf_entities.cpp").read_text(encoding="utf-8")
    for token in ("poweruprespawntime", "GunmodCTFPowerups_SetMapRespawnTime(m_powerupRespawnTime)"):
        if token not in ctf_entities_powerup:
            failures.append(f"CTF map powerup respawn setting is missing: {token}")
    gunmod_rules = (GUNMOD / "gunmod_rules.cpp").read_text(encoding="utf-8")
    ctf_command_start = gunmod_rules.find("static void GM_CTF()")
    ctf_command_end = gunmod_rules.find("\nenum\n{", ctf_command_start)
    if ctf_command_start < 0 or ctf_command_end < 0:
        failures.append("CTF command handler could not be isolated for audit")
    else:
        ctf_command = gunmod_rules[ctf_command_start:ctf_command_end]
        if "SERVER_EXECUTE()" in ctf_command:
            failures.append("CTF command must defer changelevel instead of synchronously executing it")
        if "SERVER_COMMAND(command)" not in ctf_command:
            failures.append("CTF command must queue the current-map reload")
    ctf_mode = (GUNMOD / "ctf_mode.cpp").read_text(encoding="utf-8")
    if 'mp_ctf_friendlyfire = {"mp_ctf_friendlyfire", "0", FCVAR_SERVER}' not in ctf_mode:
        failures.append("CTF friendly-fire CVar must default to disabled")
    if "CVAR_REGISTER(&mp_ctf_friendlyfire);" not in ctf_mode:
        failures.append("CTF friendly-fire CVar must be registered")
    if "FPlayerCanTakeDamage(CBasePlayer* player, CBaseEntity* attacker) override" not in ctf_mode:
        failures.append("CTF teammate damage override is missing")
    if "PlayerRelationship(player, attacker) == GR_TEAMMATE" not in ctf_mode:
        failures.append("CTF teammate damage must use team relationship")

    if "GunmodCTFPowerups_Reset();\n    g_bCTFActiveRules = false;" not in ctf_mode:
        failures.append("CTF powerup state must be cleared when restoring non-CTF GameRules")
    for token in ("GunmodCTFPowerups_RegisterCVars();", "GunmodCTFPowerups_RunFrame();",
                  "GunmodCTFPowerups_DropPlayer(player, false);", "GunmodCTFPowerups_Reset();"):
        if token not in ctf_mode:
            failures.append(f"CTF powerup GameRules integration is missing: {token}")
    powerup_patch = (ROOT / "scripts" / "apply-featureful-ctf-powerups.py").read_text(encoding="utf-8")
    for token in ("GunmodCTFPowerups_ScaleDamage(pevAttacker, damageInfo.damage)",
                  "GunmodCTFPowerups_ScaleDamage(pevAttacker, flDamage)",
                  "GunmodCTFPowerups_DropPlayer(this, true)", "case 205:"):
        if token not in powerup_patch:
            failures.append(f"Featureful CTF powerup hook is missing: {token}")

    target_id_patch = (ROOT / "scripts" / "apply-featureful-ctf-target-id.py").read_text(encoding="utf-8")
    for token in ("FL_FAKECLIENT", "FL_CLIENT | FL_FAKECLIENT",
                  "showMonsterInfo = (isPlayer && isFriendPlayer)",
                  "keep player status bar active alongside MonsterInfo",
                  "GunmodHUD_AreTeammates(this, candidate)",
                  "GunmodHUD_AreTeammates(this, static_cast<CBasePlayer*>(pEntity))",
                  'snprintf(buf, sizeof(buf), "Bot %d", entityIndex)',
                  "OLD_TRACE_TARGET", "bestTeammate", "ignore_monsters",
                  "static_cast<CBasePlayer*>(CBasePlayer::Instance(&candidateEdict->v))",
                  "GunmodHUD_AreTeammates(CBasePlayer* viewer, CBasePlayer* target)"):
        if token not in target_id_patch:
            failures.append(f"COOP/CTF semiclip-independent teammate HUD targeting is missing: {token}")
    bot_ai_source = (ROOT / "port" / "gunmod" / "bot_ai.cpp").read_text(encoding="utf-8")
    bot_kill_start = bot_ai_source.find("void BotKillCommand()")
    bot_kill_end = bot_ai_source.find("\nvoid BotDifficultyCommand()", bot_kill_start)
    bot_kill_body = bot_ai_source[bot_kill_start:bot_kill_end] if bot_kill_start >= 0 and bot_kill_end > bot_kill_start else ""
    for token in ('? g_engfuncs.pfnCmd_Argv(1) : "all"', "player->m_buddha = false;",
                  "static_cast<CBasePlayer*>(CBasePlayer::Instance(&entity->v))",
                  "player->Killed(&entity->v, &entity->v, GIB_NEVER);"):
        if token not in bot_kill_body:
            failures.append(f"bot_kill direct all-Bot death behavior is missing: {token}")
    if "player->TakeDamage(" in bot_kill_body:
        failures.append("bot_kill must bypass friendly-fire damage filtering")
    if "apply-featureful-ctf-target-id.py" not in build_script:
        failures.append("COOP/CTF player target HUD patch is not applied by the Android build")
    teammate_helper = (ROOT / "port" / "gunmod" / "gunmod_rules.cpp").read_text(encoding="utf-8")
    for token in ("bool GunmodHUD_AreTeammates(CBasePlayer* viewer, CBasePlayer* target)",
                  "GunmodModes_CoopEnabled()", "GunmodCTF_GetPlayerTeamIndex(viewer)",
                  "g_pGameRules->PlayerRelationship(viewer, target) == GR_TEAMMATE"):
        if token not in teammate_helper:
            failures.append(f"Mode-aware teammate HUD relationship helper is missing: {token}")
    mode_source = (ROOT / "port" / "gunmod" / "multiplayer_modes.cpp").read_text(encoding="utf-8")
    for token in ("coopCommandChanged", "mp_gunmod_modes_initialized",
                  "void GunmodModes_ApplyPendingBeforeGameRules()",
                  "gpGlobals->coop = coop ? 1 : 0;", "gpGlobals->deathmatch = 0;",
                  'std::snprintf(command, sizeof(command), "changelevel %s\\n", mapName);',
                  "SERVER_COMMAND(command);"):
        if token not in mode_source:
            failures.append(f"Native Co-op restart handoff is missing: {token}")
    mode_patch = (ROOT / "scripts" / "apply-featureful-mode-coordinator.py").read_text(encoding="utf-8")
    capture_token = "GunmodModes_CaptureRequestedCoop();"
    if capture_token not in mode_patch:
        failures.append("Co-op request is not captured before game.cfg")
    else:
        capture_position = mode_patch.index(capture_token)
        game_cfg_command_position = mode_patch.find("SERVER_COMMAND")
        if game_cfg_command_position < 0 or capture_position > game_cfg_command_position:
            failures.append("Co-op request capture must execute before Featureful queues game.cfg")
    ctf_rules_patch = (ROOT / "scripts" / "apply-featureful-ctf-rules.py").read_text(encoding="utf-8")
    # Exercise the real adapter chain against the pinned upstream source and
    # prove that Gunmod's Co-op factory is inserted before Featureful's
    # stock selector, and that its maxClients restriction is removed.
    def load_adapter(path: Path, module_name: str):
        spec = importlib.util.spec_from_file_location(module_name, path)
        if spec is None or spec.loader is None:
            raise RuntimeError(f"Could not load adapter: {path}")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    upstream_gamerules = (ROOT / "upstream" / "halflife-featureful" / "dlls" / "gamerules.cpp").read_text(encoding="utf-8")
    gameplay_adapter = load_adapter(ROOT / "scripts" / "apply-featureful-gameplay-rules.py", "gunmod_gameplay_adapter")
    mode_adapter = load_adapter(ROOT / "scripts" / "apply-featureful-mode-coordinator.py", "gunmod_mode_adapter")
    ctf_adapter = load_adapter(ROOT / "scripts" / "apply-featureful-ctf-rules.py", "gunmod_ctf_adapter")
    try:
        generated_gamerules = gameplay_adapter.patch_gamerules(upstream_gamerules)
        generated_gamerules = mode_adapter.patch_gamerules(generated_gamerules)
        generated_gamerules = ctf_adapter.transform(generated_gamerules)
    except SystemExit as exc:
        failures.append(f"Could not generate the unified multiplayer GameRules selector: {exc}")
        generated_gamerules = ""
    if generated_gamerules:
        ordered_tokens = (
            "GunmodModes_CaptureRequestedCoop();",
            'SERVER_COMMAND( "exec game.cfg\\n" );',
            "SERVER_EXECUTE();",
            "Gunmod_RestoreTransitionRules();",
            "GunmodModes_ApplyPendingBeforeGameRules();",
            'if (CVAR_GET_FLOAT("mp_zombie")',
            'if (CVAR_GET_FLOAT("coop") != 0.0f || CVAR_GET_FLOAT("mp_gunmod_coop") != 0.0f)',
            "if( !gpGlobals->deathmatch && !gpGlobals->coop )",
        )
        positions = [generated_gamerules.find(token) for token in ordered_tokens]
        if any(position < 0 for position in positions) or positions != sorted(positions):
            failures.append("Generated GameRules order must capture Co-op before game.cfg, apply modes after transition restore, and bypass stock maxClients Co-op gate")
    for token in ("GunmodModes_ApplyPendingBeforeGameRules();",
                  "GunmodModes_EnforceExclusive();",
                  "return GunmodCoop_InstallGameRules();"):
        if token not in ctf_rules_patch:
            failures.append(f"Unified multiplayer GameRules selector is missing: {token}")
    apply_pending_position = ctf_rules_patch.find("GunmodModes_ApplyPendingBeforeGameRules();")
    zombie_selector_position = ctf_rules_patch.find('if (CVAR_GET_FLOAT("mp_zombie")')
    coop_selector_position = ctf_rules_patch.find('if (CVAR_GET_FLOAT("mp_gunmod_coop")')
    enforce_position = ctf_rules_patch.find("GunmodModes_EnforceExclusive();")
    if (apply_pending_position < 0 or enforce_position < apply_pending_position or
        zombie_selector_position < enforce_position or coop_selector_position < zombie_selector_position):
        failures.append("GameRules selector must apply pending modes before ordered Zombie/CTF/Co-op selection")
    mode_source = (ROOT / "port" / "gunmod" / "multiplayer_modes.cpp").read_text(encoding="utf-8")
    if "const bool hadCapturedCoopRequest = g_requestedCoopCaptured;" not in mode_source or "g_requestedCoopCaptured = false;" not in mode_source:
        failures.append("Pre-game.cfg Co-op snapshot is not consumed on every GameRules installation")
    coop_source = (ROOT / "port" / "gunmod" / "coop.cpp").read_text(encoding="utf-8")
    for token in ("class CGunmodCoopGameRules : public CHalfLifeMultiplay",
                  "bool IsMultiplayer() override { return true; }",
                  "bool IsDeathmatch() override { return false; }",
                  "bool IsCoOp() override { return true; }",
                  "gpGlobals->coop = 1;",
                  "CGameRules* GunmodCoop_InstallGameRules()"):
        if token not in coop_source:
            failures.append(f"Independent Co-op GameRules implementation is missing: {token}")
    bot_ai = (ROOT / "port" / "gunmod" / "bot_ai.cpp").read_text(encoding="utf-8")
    for token in ("BOT_ZOMBIE_SPRINT_SPEED", "UpdateZombieSprintOverride",
                  "GunmodZombie_IsPlayerZombie(player)",
                  "forwardMove = distance > 80.0f",
                  "distance < 680.0f",
                  "m_maxSpeedOverrideIsAbsolute"):
        if token not in bot_ai:
            failures.append(f"Zombie Infection Bot role movement is missing: {token}")
    zombie_pickup_patch = (ROOT / "scripts" / "apply-featureful-zombie-pickup-guard.py").read_text(encoding="utf-8")
    for token in ("GunmodZombie_IsActive()", "GunmodZombie_IsPlayerZombie(this)",
                  'stricmp(pItem->pszName(), "weapon_crowbar")', "return DID_NOT_GET_ITEM;"):
        if token not in zombie_pickup_patch:
            failures.append(f"Zombie weapon inventory guard is missing: {token}")
    if "apply-featureful-zombie-pickup-guard.py" not in build_script:
        failures.append("Zombie weapon inventory guard is not applied by the Android build")
    zombie_mode_source = (ROOT / "port" / "gunmod" / "zombie_mode.cpp").read_text(encoding="utf-8")
    for token in ("player->SetJustSuit();", "EnforceZombieEquipment(player)",
                  'player->SelectItem("weapon_crowbar")',
                  'stricmp(weaponName, "weapon_crowbar")',
                  "g_zombieEquipmentNextCheck",
                  "const bool allZombiesEliminated = livingZombies == 0 && livingHumans > 0;"):
        if token not in zombie_mode_source:
            failures.append(f"Zombie suit/crowbar enforcement is missing: {token}")

    for token in ("kBlackMesaModels", "kOpposingForceModels",
                  '"cl_suit"', '"beret"', '"ctf_barney"', '"shephard"', "CTFPlayerModelExists",
                  "SetCTFPlayerModel(player, true)", "SetCTFPlayerModel(player, false)",
                  "PrecacheCTFPlayerModels", "PRECACHE_MODEL(path)", "ResetSequenceInfo()",
                  "CHalfLifeMultiplay::PlayerSpawn(player);"):
        if token not in ctf_mode:
            failures.append(f"CTF faction character model randomization is missing: {token}")

    for token in ("g_bCTFActiveRules = true;", "g_bCTFActiveRules = false;",
                  "bool GunmodCTF_ShouldIgnoreTeammateCollision(",
                  "int GunmodCTF_GetPlayerTeamIndex(CBasePlayer* player)",
                  "firstIsCTFTeam && secondIsCTFTeam && !stricmp(firstTeam, secondTeam)"):
        if token not in ctf_mode:
            failures.append(f"CTF teammate collision policy is incomplete: {token}")
    bot_collision = (GUNMOD / "bot_collision.cpp").read_text(encoding="utf-8")
    if "GunmodCTF_ShouldIgnoreTeammateCollision(touched, other)" in bot_collision:
        failures.append("CTF players must retain normal native collision interactions")

    if "GunmodCTF_DropPlayerFlag(player);" not in ctf_mode:
        failures.append("CTF team changes must drop the carried flag before changing sides")
    if "if (!requestedTeam)" not in ctf_mode:
        failures.append("CTF team changes must reject unknown team names")
    if "if (!teamName || !teamName[0])" not in ctf_mode:
        failures.append("CTF team changes must preserve Featureful's spectator transition path")
    if "class CGunmodCTFGameRules : public CHalfLifeMultiplay" not in ctf_mode:
        failures.append("CTF must use its isolated CHalfLifeMultiplay rules base")
    if 'CVAR_SET_STRING("teamlist"' in ctf_mode:
        failures.append("CTF must not mutate Featureful's global teamlist")
    if ("g_iPreviousTeamplay = g_teamplay;" not in ctf_mode or
        "g_teamplay = 1;" not in ctf_mode or
        "g_teamplay = g_iPreviousTeamplay;" not in ctf_mode):
        failures.append("CTF must scope and restore the legacy teamplay logging flag")
    for token in ("GetTeamID(CBaseEntity* entity)", "GetTeamIndex(const char* teamName)",
                  "GetIndexedTeamName(int teamIndex)", "PlayerRelationship(CBaseEntity* player, CBaseEntity* target)",
                  "MESSAGE_BEGIN(MSG_ONE, gmsgTeamNames"):
        if token not in ctf_mode:
            failures.append(f"CTF isolated team interface is incomplete: {token}")
    if "ChangePlayerTeam(player, kCTFTeams[team], false, false);" not in ctf_mode:
        failures.append("CTF automatic team assignment must use the network-synchronized team-change path")
    if "void BaseThink()" not in ctf_entities or "flag.entity->IsHome() ? 0 : 1" not in ctf_entities:
        failures.append("OP4 CTF base model must reflect its flag's home/carried/dropped state")
    if "GameDLL_ExtensionImpulse101" in rules:
        failures.append("obsolete direct impulse-101 callback remains; use Featureful's native weapon registry")
    if "void GameDLL_ExtensionPlayerSpawn(CBasePlayer* player)" not in rules:
        failures.append("Gunmod non-Co-op spawn-loadout callback is missing")
    if "GunmodRules_GiveSpawnLoadout(player);" not in rules:
        failures.append("Gunmod spawn callback does not invoke its configured loadout helper")
    precache_start = rules.find("bool GunmodRules_PrecacheWeapons()")
    precache_end = rules.find("\n}", precache_start)
    if precache_start < 0 or precache_end < 0 or "GunmodRules_RegisterCVars();" not in rules[precache_start:precache_end]:
        failures.append("Gunmod server CVars are not registered during world initialization for Co-op")
    if "bool GunmodRules_SemClipEnabled()" not in rules or "return mp_semclip.value != 0;" not in rules:
        failures.append("Server-side Semiclip rule accessor is missing")
    if "cvar_t mp_coop_noangry" not in rules or "bool GunmodRules_CoopNoAngryEnabled()" not in rules:
        failures.append("Co-op NPC no-angry server CVar/accessor is missing")
    if 'cvar_t mp_coop_checkpoints = {"mp_coop_checkpoints", "1", FCVAR_SERVER};' not in rules or "GunmodRules_CoopCheckpointsEnabled()" not in rules:
        failures.append("Co-op checkpoint enable/disable CVar is missing")
    if "GunmodRules_CoopCheckpointsEnabled()" not in coop:
        failures.append("Co-op checkpoint commands and respawn do not respect the checkpoint CVar")
    autosave_patch = (ROOT / "scripts" / "apply-featureful-coop-autosave.py").read_text(encoding="utf-8")
    if "GunmodCoop_OnAutosave" not in autosave_patch or '"autosave' not in autosave_patch or "GunmodModes_CoopEnabled()" not in autosave_patch:
        failures.append("Native trigger_autosave checkpoint hook is missing")
    coop_ai_patch = (ROOT / "scripts" / "apply-featureful-coop-ai.py").read_text(encoding="utf-8")
    if "ReactToPlayerHit" not in coop_ai_patch or "GunmodRules_CoopNoAngryEnabled()" not in coop_ai_patch:
        failures.append("Talk-monster no-angry hook is missing")
    semclip_patch = (ROOT / "scripts" / "apply-featureful-semclip.py").read_text(encoding="utf-8")
    if "#ifndef CLIENT_DLL" not in semclip_patch or "GunmodRules_SemClipEnabled()" not in semclip_patch:
        failures.append("Semiclip collision hook is not server-only")

    for source in ("gunmod_entity_registry.cpp", "gunmod_script_entity.cpp"):
        if text.count('${_gunmod_root}/' + source) != 1:
            failures.append(f"Dynamic entity source must appear exactly once in CMake server list: {source}")

    # Single-player companions must be positively identified as Gunmod NPCs,
    # not inferred from the absence of FL_FAKECLIENT alone.
    bot_ai = (GUNMOD / "bot_ai.cpp").read_text(encoding="utf-8")
    identity_start = bot_ai.find("bool IsServerOwnedNpcBot(const edict_t* bot) {")
    identity_end = bot_ai.find("\n}", identity_start)
    if identity_start < 0 or identity_end < 0:
        failures.append("Strict single-player NPC identity predicate is missing")
    else:
        identity = bot_ai[identity_start:identity_end]
        for token in (
            "GetBotRuntimeMode() != BotRuntimeMode::SinglePlayer",
            "FL_CLIENT | FL_FAKECLIENT",
            "FL_MONSTER",
            '"gunmod_bot"',
            "IsLiveBotEntity(bot)",
        ):
            if token not in identity:
                failures.append(f"Single-player NPC identity check is missing: {token}")
    singleplayer = (GUNMOD / "bot_singleplayer.cpp").read_text(encoding="utf-8")
    for token in (
        "class CGunmodServerBotPlayer : public CBasePlayer",
        "bool IsNetClient() override { return false; }",
        "bool IsPlayer() override { return true; }",
        "int DefaultClassify() override { return CLASS_PLAYER_ALLY; }",
        "int Classify() override { return CLASS_PLAYER_ALLY; }",
        "LINK_ENTITY_TO_CLASS(gunmod_bot, CGunmodServerBotPlayer)",
        "void Spawn() override",
        "pev->solid = SOLID_SLIDEBOX;",
        "pev->movetype = MOVETYPE_STEP;",
        "pev->takedamage = DAMAGE_AIM;",
        "void PreThink() override",
        "void PostThink() override",
        "ItemPreFrame();",
        "ItemPostFrame();",
        "WaterMove();",
        "m_afButtonPressed = buttonsChanged & pev->button;",
        "m_afButtonReleased = buttonsChanged & ~pev->button;",
        "player->PreThink();",
        "player->PostThink();",
    ):
        if token not in singleplayer:
            failures.append(f"Single-player NPC lifecycle implementation is missing: {token}")
    for forbidden in (
        "CBasePlayer::Spawn(",
        "g_pGameRules->PlayerSpawn(",
        "g_pGameRules->GetPlayerSpawnSpot(",
        "g_pGameRules->SetDefaultPlayerTeam(",
        "SET_VIEW(edict(), edict())",
        "g_pGameRules->PlayerThink(",
        "MESSAGE_BEGIN(MSG_ONE",
    ):
        if forbidden in singleplayer:
            failures.append(f"Single-player NPC must not execute player-only lifecycle code: {forbidden}")
    model_setup = bot_ai.find("SET_MODEL(entity, modelPath);")
    hull_setup = bot_ai.find("UTIL_SetSize(&entity->v")
    animation_setup = bot_ai.find("npcPlayer->SetAnimation(PLAYER_IDLE);")
    if model_setup < 0 or hull_setup < model_setup or animation_setup < hull_setup:
        failures.append("Single-player NPC model, collision hull, and animation must initialize in that order")

    create_start = bot_ai.find("bool CreateBot(")
    npc_start = bot_ai.find("if (singlePlayerNpc) {", create_start)
    multiplayer_start = bot_ai.find("} else {", npc_start)
    if create_start < 0 or npc_start < 0 or multiplayer_start < 0:
        failures.append("Single-player and multiplayer Bot creation branches are not isolated")
    elif "ClientPutInServer" in bot_ai[npc_start:multiplayer_start]:
        failures.append("Single-player NPC creation path must not enter ClientPutInServer")

    # The per-mod shim constructor selects a runtime identity in the one
    # canonical server DSO before Xash3D resolves GameDLL exports.
    identity_header = (GUNMOD / "gunmod_mod_identity.h").read_text(encoding="utf-8")
    identity_source = (GUNMOD / "gunmod_mod_identity.cpp").read_text(encoding="utf-8")
    identity_patch = (ROOT / "scripts" / "apply-featureful-mod-identity.py").read_text(encoding="utf-8")
    shim_source = (GUNMOD / "mod_library_shim.c").read_text(encoding="utf-8")
    for token in (
        "#define GUNMOD_MOD_ID_FEATUREFUL 0",
        "#define GUNMOD_MOD_ID_OPFOR 1",
        "#define GUNMOD_MOD_ID_BSHIFT 2",
        "#define GUNMOD_MOD_ID_SPIRIT 3",
        "Gunmod_SetModIdentity",
        "Gunmod_GetModIdentity",
        "Gunmod_ApplyModDefaults",
    ):
        if token not in identity_header:
            failures.append(f"Runtime mod identity interface is missing: {token}")
    for token in (
        '#include "enginecallback.h"',
        "g_gunmodModIdentity = GUNMOD_MOD_ID_FEATUREFUL",
        "case GUNMOD_MOD_ID_OPFOR: return \"Opposing Force\"",
        "case GUNMOD_MOD_ID_BSHIFT: return \"Blue Shift\"",
        "case GUNMOD_MOD_ID_SPIRIT: return \"Spirit\"",
        "g_modFeatures.tripmines_solid = false;",
        "g_modFeatures.opfor_grunts_dislike_civilians = true;",
        "g_modFeatures.opfor_deadhaz = true;",
        "g_modFeatures.tentacle_opfor_height = true;",
        "Gunmod_GetModName()",
    ):
        if token not in identity_source:
            failures.append(f"Runtime mod identity implementation is missing: {token}")
    for token in (
        'identity_include = \'#include "gunmod_mod_identity.h"\\n\'',
        "Gunmod_ApplyModDefaults();",
        "ReadServerFeatures();",
    ):
        if token not in identity_patch:
            failures.append(f"Featureful runtime identity adapter is missing: {token}")
    if identity_patch.find("Gunmod_ApplyModDefaults();") > identity_patch.find("ReadServerFeatures();"):
        failures.append("Runtime mod defaults must be applied before Featureful server config is read")
    for token in (
        '#include <dlfcn.h>',
        '#include "gunmod_mod_identity.h"',
        "__attribute__((constructor))",
        "dlopen(GUNMOD_SERVER_LIBRARY_NAME, RTLD_NOW)",
        'dlsym(server, "GiveFnptrsToDll")',
        'dlsym(server, "GetEntityAPI2")',
        'dlsym(server, "Gunmod_SetModIdentity")',
        "set_identity(GUNMOD_SHIM_MOD_ID)",
        "void GiveFnptrsToDll(",
        "int GetEntityAPI(",
        "int GetEntityAPI2(",
        "int GetNewDLLFunctions(",
        "int Server_GetPhysicsInterface(",
        '#error "Each per-mod shim must define GUNMOD_SHIM_MOD_ID"',
        '#error "Each per-mod shim must define GUNMOD_SERVER_LIBRARY_NAME"',
    ):
        if token not in shim_source:
            failures.append(f"Per-mod shim identity constructor is missing: {token}")
    if "gunmod_mod_identity.cpp" not in lists["server"] or "gunmod_mod_identity.cpp" in lists["client"]:
        failures.append("Runtime mod identity implementation must be server-only")
    for token in (
        'target_include_directories(${_shim_target} PRIVATE "${_gunmod_root}")',
        "GUNMOD_SHIM_MOD_ID=${_gunmod_mod_identity}",
        'if(_mod STREQUAL "opfor")',
        "set(_gunmod_mod_identity 1)",
        'elseif(_mod STREQUAL "bshift")',
        "set(_gunmod_mod_identity 2)",
        "set(_gunmod_mod_identity 3)",
    ):
        if token not in text:
            failures.append(f"CMake per-mod identity selection is missing: {token}")
    if "apply-featureful-mod-identity.py" not in build_script:
        failures.append("Android build must inject the runtime mod identity defaults")
    ctf_mode = (GUNMOD / "ctf_mode.cpp").read_text(encoding="utf-8")
    ctf_entities = (GUNMOD / "ctf_entities.cpp").read_text(encoding="utf-8")
    ctf_hook = (ROOT / "scripts" / "apply-featureful-ctf-rules.py").read_text(encoding="utf-8")
    for token in (
        "class CGunmodCTFGameRules : public CHalfLifeMultiplay",
        "bool IsMultiplayer() override { return true; }",
        "bool IsTeamplay() override { return true; }",
        "mp_ctf_scorelimit",
        "class CGunmodCTFMatch",
        "GetCaptures(1)",
        "GetCaptures(2)",
        "m_teamCaptures[3]",
        "m_ctfMatch.TryBeginIntermission()",
        "GunmodCTF_RestoreTeamList()",
        "GunmodCTF_OnMapChanged()",
        "void GunmodCTF_RegisterCVars()",
    ):
        if token not in ctf_mode:
            failures.append(f"Independent CTF GameRules implementation is missing: {token}")
    for token in (
        "LINK_ENTITY_TO_CLASS(item_gunmod_ctf_flag, CGunmodCTFFlag)",
        "LINK_ENTITY_TO_CLASS(item_ctfflag, CGunmodCTFFlag)",
        "LINK_ENTITY_TO_CLASS(info_ctfspawn, CGunmodCTFSpawnPoint)",
        "LINK_ENTITY_TO_CLASS(item_ctfbase, CGunmodCTFBaseModel)",
        "LINK_ENTITY_TO_CLASS(info_ctfdetect, CGunmodCTFDetect)",
        "goal_no",
        "team_no",
        "flagreturntime",
        "map_score_max",
        "GunmodCTF_OnMapChanged()",
        "TryCapture(player, team)",
        "m_state == CTF_FLAG_DROPPED",
        "GunmodCTF_FindTeamSpawn",
    ):
        if token not in ctf_entities:
            failures.append(f"OP4-compatible CTF entity/state implementation is missing: {token}")
    for token in (
        'gpGlobals->deathmatch && !gpGlobals->coop && CVAR_GET_FLOAT("mp_ctf")',
        "GunmodCTF_InstallGameRules()",
        "GunmodCTF_RestoreTeamList()",
    ):
        if token not in ctf_hook:
            failures.append(f"Featureful CTF GameRules selector hook is missing: {token}")
    if "apply-featureful-ctf-rules.py" not in build_script:
        failures.append("Android build must inject the independent CTF GameRules selector")
    if "ctf_mode.cpp" not in lists["server"] or "ctf_mode.cpp" in lists["client"]:
        failures.append("CTF GameRules must be compiled into the server only")
    if "ctf_entities.cpp" not in lists["server"] or "ctf_entities.cpp" in lists["client"]:
        failures.append("CTF entities must be compiled into the server only")

    # Per-mod shims must be real CMake targets so Android Gradle packages
    # them into the installed APK, not just into the separate CI artifact.
    for token in (
        'add_library(${_shim_target} SHARED "${_gunmod_root}/mod_library_shim.c")',
        "target_link_libraries(${_shim_target} PRIVATE server dl)",
        "GUNMOD_SERVER_LIBRARY_NAME=\\\"${_gunmod_server_library}\\\"",
        'OUTPUT_NAME "${_mod}_android_${_gunmod_server_suffix}"',
        'BUILD_RPATH "$ORIGIN"',
        'INSTALL_RPATH "$ORIGIN"',
        'add_custom_command(TARGET ${_shim_target} POST_BUILD',
        "find_package(Python3 COMPONENTS Interpreter REQUIRED)",
        'set(_gunmod_android_target "aarch64-linux-android${_gunmod_android_api}")',
        'set(_gunmod_android_target "armv7a-linux-androideabi${_gunmod_android_api}")',
        'set(_gunmod_android_target "i686-linux-android${_gunmod_android_api}")',
        '${_gunmod_repo_root}/scripts/relink-android-mod-shim.py',
        '--server "$<TARGET_FILE:server>"',
        '--output "$<TARGET_FILE:${_shim_target}>"',
    ):
        if token not in text:
            failures.append(f"Android APK server-shim target integration is missing: {token}")
    shim_relinker = (ROOT / "scripts" / "relink-android-mod-shim.py").read_text(encoding="utf-8")
    for token in (
        '"-Wl,-rpath,$ORIGIN"',
        "subprocess.run(command, check=True)",
        "args.clang",
        "args.target",
        "args.server",
        "args.output",
        '-ldl',
        '-DGUNMOD_SERVER_LIBRARY_NAME="{Path(args.server).name}"',
    ):
        if token not in shim_relinker:
            failures.append(f"Android shim relinker is missing required behavior: {token}")
    apk_builder = (ROOT / "scripts" / "build-android-baseline.sh").read_text(encoding="utf-8")
    for token in (
        'libopfor_android_${suffix}.so',
        'libbshift_android_${suffix}.so',
        'libspirit_android_${suffix}.so',
        'grep -Fxq "lib/$abi/$library"',
        'readelf -d "$native_check_dir/$shim"',
        "Shared library: [libhl_android_",
        "grep -Eq 'Library (runpath|rpath): \[\$ORIGIN\]'",
        'for symbol in GiveFnptrsToDll GetEntityAPI GetEntityAPI2 GetNewDLLFunctions Server_GetPhysicsInterface Gunmod_SetModIdentity; do',
        'awk -v sym="$symbol" \'$7 != "UND" && $8 == sym { found=1 } END { exit !found }\'',
        'for symbol in GiveFnptrsToDll GetEntityAPI GetEntityAPI2 GetNewDLLFunctions Server_GetPhysicsInterface; do',
        'awk -v sym="$symbol" \'$7 != "UND" && $8 == sym { found=1 } END { exit !found }\'',
        'readelf -S "$native_check_dir/$shim" | grep -Fq ".init_array"',
    ):
        if token not in apk_builder:
            failures.append(f"APK packaging verification is missing: {token}")

    # Verify the host ELF loader can resolve GameDLL exports through each shim's DT_NEEDED server dependency.
    shim_loader_test = ROOT / "scripts" / "test-android-mod-shim-loader.py"
    if not shim_loader_test.is_file():
        failures.append("Android mod-shim dynamic-loader smoke test is missing")
    else:
        smoke_test_source = shim_loader_test.read_text(encoding="utf-8")
        for token in (
            "ctypes.CDLL",
            "GiveFnptrsToDll",
            "GetEntityAPI2",
            "GetNewDLLFunctions",
            "Server_GetPhysicsInterface",
            "GUNMOD_SERVER_LIBRARY_NAME",
            '"-ldl"',
            "library.GetEntityAPI(None, 1)",
            "library.GetEntityAPI2(None, ctypes.byref(version))",
            "library.GetNewDLLFunctions(None, ctypes.byref(version))",
            "library.Server_GetPhysicsInterface(1, None, None)",
            "Gunmod_GetModIdentity",
            '"-Wl,-rpath,$ORIGIN"',
        ):
            if token not in smoke_test_source:
                failures.append(f"Android mod-shim loader smoke test is missing: {token}")
    for token in (
        "- name: Smoke-test per-mod shim dynamic loading",
        "python3 scripts/test-android-mod-shim-loader.py",
    ):
        if token not in native_workflow:
            failures.append(f"Native workflow is missing the mod-shim loader smoke test: {token}")

    # Android must extract native libraries from the APK so Xash3D's dlopen path can reach them.
    featureful_gradle = (ROOT / "upstream" / "halflife-featureful" / "android" / "app" / "build.gradle").read_text(encoding="utf-8")
    for token in ("jniLibs", "useLegacyPackaging = true"):
        if token not in featureful_gradle:
            failures.append(f"Featureful Android APK native-library packaging contract is missing: {token}")

    # Pin the upstream Xash3D loader contract relied on by the tiny per-mod DSO.
    xash_root = ROOT / "upstream" / "xash3d-fwgs"
    android_loader = (xash_root / "engine" / "platform" / "android" / "lib_android.c").read_text(encoding="utf-8")
    server_loader = (xash_root / "engine" / "server" / "sv_game.c").read_text(encoding="utf-8")
    common_library = (xash_root / "engine" / "common" / "lib_common.c").read_text(encoding="utf-8")
    for token in (
        "const char *name = COM_FileWithoutPath( path );",
        'getenv( "XASH3D_GAMELIBDIR" )',
        "dlopen( fullpath, RTLD_NOW )",
        "FS_FindLibrary( path, false )",
        "dlopen( name, RTLD_NOW )",
        "void *p = dlsym( hInstance, name );",
        "#ifndef XASH_64BIT",
        "p = dlsym_weak( hInstance, name );",
    ):
        if token not in android_loader:
            failures.append(f"Upstream Android library loader contract changed: {token}")
    for token in (
        'COM_GetProcAddress( svgame.hInstance, "GetEntityAPI2" )',
        'COM_GetProcAddress( svgame.hInstance, "GiveFnptrsToDll" )',
        "COM_GetProcAddress( svgame.hInstance, pszClassName )",
    ):
        if token not in server_loader:
            failures.append(f"Upstream GameDLL symbol lookup contract changed: {token}")
    for token in (
        "COM_GenerateServerLibraryPath",
        "GI->game_dll_linux",
        "COM_GenerateCommonLibraryName( base_dllname, libname",
    ):
        if token not in common_library:
            failures.append(f"Upstream Android GameDLL filename generation changed: {token}")

    # Enforce the one-client/one-GameDLL/three-tiny-server-shim packaging contract.
    shim_source = GUNMOD / "mod_library_shim.c"
    if not shim_source.is_file() or "GunmodModLibraryShimAnchor" not in shim_source.read_text(encoding="utf-8"):
        failures.append("Minimal per-mod server shim source is missing")
    if (ROOT / "scripts" / "package-android-mod-gamedll-aliases.py").exists():
        failures.append("Obsolete full-library alias packager must be removed")
    if any(name in native_workflow for name in ("libclient_opfor", "libclient_bshift", "libclient_spirit")) or "package-android-mod-gamedll-aliases.py" in native_workflow:
        failures.append("Native workflow must not create duplicate client libraries or call the old full-copy packager")
    for token in (
        "for mod in opfor bshift spirit",
        'opfor) mod_id=1 ;;',
        'bshift) mod_id=2 ;;',
        'spirit) mod_id=3 ;;',
        '-DGUNMOD_SHIM_MOD_ID="$mod_id"',
        '-DGUNMOD_SERVER_LIBRARY_NAME=\\"$(basename "$SERVER")\\" -fPIC -shared \\',
        '-Wl,--no-as-needed "$SERVER" -ldl \\',
        'for symbol in GiveFnptrsToDll GetEntityAPI GetEntityAPI2 GetNewDLLFunctions Server_GetPhysicsInterface; do',
        'readelf -S "$shim" | grep -Fq ".init_array"',
        'for symbol in GiveFnptrsToDll GetEntityAPI GetEntityAPI2 GetNewDLLFunctions Server_GetPhysicsInterface; do',
        'shim="$OUT/lib${mod}_android_${suffix}.so"',
        'readelf -d "$shim"',
        'grep -Fq "$(basename "$SERVER")"',
        "libclient*_android_*.so",
        "client_count",
        "GunmodModLibraryShimAnchor",
        "-Wl,-rpath,'$ORIGIN'",
        "grep -Fq '$ORIGIN'",
    ):
        if token not in native_workflow:
            failures.append(f"Native workflow shim/client packaging validation is missing: {token}")
    for relative in ("assets/cfg/gunmod/entities.cfg", "assets/cfg/gunmod/entities.json"):
        if not (GUNMOD / relative).is_file():
            failures.append(f"Packaged dynamic entity sample definition is missing: {relative}")
    cfg_examples = (GUNMOD / "assets/cfg/gunmod/entities.cfg").read_text(encoding="utf-8")
    for classname in ("gm_healthkit", "gm_armor_pickup", "gm_9mm_ammo", "gm_mp5_alias", "gm_generic_scientist"):
        if f"entity {classname}" not in cfg_examples:
            failures.append(f"CFG dynamic entity example is missing: {classname}")
    try:
        json_examples = json.loads((GUNMOD / "assets/cfg/gunmod/entities.json").read_text(encoding="utf-8"))
        json_by_name = {item.get("classname"): item for item in json_examples}
        for classname in ("gm_healthkit_json", "gm_armor_pickup_json", "gm_9mm_ammo_json",
                          "gm_mp5_alias_json", "gm_generic_scientist_json"):
            if classname not in json_by_name:
                failures.append(f"JSON dynamic entity example is missing: {classname}")
    except (ValueError, TypeError):
        failures.append("Packaged dynamic entity JSON examples are not valid JSON")
    packager = (ROOT / "scripts" / "package-gunmod-assets.py").read_text(encoding="utf-8")
    if "INTEGRATION_ASSETS.rglob" not in packager:
        failures.append("Android asset packager does not include integration-owned dynamic entity configs")

    dynamic_registry = (GUNMOD / "gunmod_entity_registry.cpp").read_text(encoding="utf-8")
    dynamic_header = (GUNMOD / "gunmod_entity_registry.h").read_text(encoding="utf-8")
    dynamic_factory = (GUNMOD / "gunmod_script_entity.cpp").read_text(encoding="utf-8")
    for token in ("LoadCFG", "LoadJSON", "FindById", "duplicate entity classname", "duplicate entity id", "LOAD_FILE_FOR_ME", "FREE_FILE"):
        if token not in dynamic_registry:
            failures.append(f"Dynamic entity registry/parser is missing: {token}")
    for token in ("duplicate JSON entity property", "duplicate CFG entity property",
                  "CFG classname is declared after 'entity' and cannot be overridden in its block"):
        if token not in dynamic_registry:
            failures.append(f"Dynamic entity parser strictness check is missing: {token}")
    for token in ("gunmod_script_entity", "gm_classname", "GunmodEntityRegistry::Find", "pev->iuser4 = definition->id"):
        if token not in dynamic_factory:
            failures.append(f"Generic server-side dynamic entity factory is missing: {token}")
    if "LoadDefaultFiles" not in dynamic_header:
        failures.append("Dynamic entity VFS loader declaration is missing")
    give_patch = (ROOT / "scripts" / "apply-featureful-dynamic-give.py").read_text(encoding="utf-8")
    for token in ("GunmodEntityRegistry_AllowGive", "GiveNamedItem", "not a weapon or item"):
        if token not in give_patch:
            failures.append(f"GiveNamedItem dynamic classname policy is missing: {token}")
    if "GunmodEntityRegistry_AllowGive" not in dynamic_registry:
        failures.append("Dynamic entity registry GiveNamedItem policy bridge is missing")
    for token in ('key == "item_effect"', 'key == "pickup_health"', 'key == "pickup_armor"', 'key == "ammo_type"', 'key == "ammo_amount"', 'key == "weapon_base"', 'definition->itemEffect == "health"', 'definition->itemEffect == "armor"', 'definition->itemEffect == "ammo"'):
        if token not in dynamic_registry:
            failures.append(f"Dynamic health pickup definition validation is missing: {token}")
    for token in ("class CGunmodDynamicItem : public CItem",
                  "player->TakeHealth(this, definition->pickupHealth, DMG_GENERIC)",
                  "player->TakeArmor(this, definition->pickupArmor, 0)",
                  "player->GiveAmmo(definition->pickupAmmoAmount, definition->ammoType.c_str())",
                  "GetClassPtr((CGunmodDynamicItem*)&ent->v)"):
        if token not in dynamic_factory:
            failures.append(f"Dynamic Featureful CItem adapter is missing: {token}")
    if "definition->type == \"item\"" not in dynamic_factory:
        failures.append("Dynamic classname factory does not dispatch item definitions to CItem adapter")
    for token in ("class CGunmodDynamicNPC : public CBaseMonster", "MonsterInit();",
                  "GetClassPtr((CGunmodDynamicNPC*)&ent->v)", 'definition->type == "npc"'):
        if token not in dynamic_factory:
            failures.append(f"Dynamic Featureful CBaseMonster adapter is missing: {token}")
    if 'd.type == "npc"' not in dynamic_registry or "dynamic npc requires a monster model" not in dynamic_registry:
        failures.append("Dynamic NPC definition validation is missing")
    for token in ("class CGunmodDynamicWeapon : public CConfigurableWeapon",
                  "GetWeaponIdByName(definition->weaponBase.c_str())",
                  "baseInfo.pWeapon->GetItemInfo(info)",
                  "baseInfo.pWeapon->PrecacheDefaultModelSounds()",
                  "WeaponParameters::Fire::NATIVE",
                  "CConfigurableWeapon::Spawn()",
                  "GetClassPtr((CGunmodDynamicWeapon*)&ent->v)"):
        if token not in dynamic_factory:
            failures.append(f"Dynamic configurable weapon adapter is missing: {token}")
    if "IsSupportedDynamicWeapon" not in dynamic_registry or "weapon_base must name a registered parameter-driven configurable weapon" not in dynamic_registry:
        failures.append("Dynamic configurable weapon base validation is missing")
    for token in ("child.ammoType.empty()", "child.weaponBase.empty()",
                  "!child.hasPickupArmor && parent.hasPickupArmor",
                  "!child.hasPickupAmmoAmount && parent.hasPickupAmmoAmount"):
        if token not in dynamic_registry:
            failures.append(f"Dynamic item/weapon inheritance field is missing: {token}")
    if "definition->type == \"weapon\"" not in dynamic_factory:
        failures.append("Dynamic classname factory does not dispatch supported weapon definitions")
    for token in ("IMPLEMENT_SAVERESTORE(CGunmodScriptEntity, CBaseEntity)",
                  "IMPLEMENT_SAVERESTORE(CGunmodDynamicItem, CItem)",
                  "IMPLEMENT_SAVERESTORE(CGunmodDynamicNPC, CBaseMonster)",
                  "IMPLEMENT_SAVERESTORE(CGunmodDynamicWeapon, CConfigurableWeapon)",
                  "DEFINE_FIELD(CGunmodDynamicWeapon, m_weaponId, FIELD_INTEGER)"):
        if token not in dynamic_factory:
            failures.append(f"Dynamic entity save/restore identity support is missing: {token}")
    # Verify the save descriptors themselves, not only the implementation
    # macros. Each adapter must serialize its definition key so savegames can
    # resolve the same registry entry after restoring private data.
    for token in (
        "static TYPEDESCRIPTION m_SaveData[];",
        "int Save(CSave& save) override;",
        "int Restore(CRestore& restore) override;",
        "DEFINE_ARRAY(CGunmodScriptEntity, m_szDefinition, FIELD_CHARACTER, 64)",
        "DEFINE_ARRAY(CGunmodDynamicItem, m_szDefinition, FIELD_CHARACTER, 64)",
        "DEFINE_ARRAY(CGunmodDynamicNPC, m_szDefinition, FIELD_CHARACTER, 64)",
        "DEFINE_ARRAY(CGunmodDynamicWeapon, m_szDefinition, FIELD_CHARACTER, 64)",
    ):
        if token not in dynamic_factory:
            failures.append(f"Dynamic entity save descriptor is incomplete: {token}")
    if dynamic_factory.count("static TYPEDESCRIPTION m_SaveData[];") != 4:
        failures.append("All four dynamic adapters must declare their own save descriptor")
    if dynamic_factory.count("int Save(CSave& save) override;") != 4 or dynamic_factory.count("int Restore(CRestore& restore) override;") != 4:
        failures.append("All four dynamic adapters must inherit Featureful save/restore through explicit overrides")
    if "DEFINE_FIELD(CGunmodDynamicWeapon, m_weaponId, FIELD_INTEGER)" not in dynamic_factory:
        failures.append("Dynamic weapon save descriptor must preserve its resolved Featureful weapon ID")
    if "apply-featureful-dynamic-give.py" not in build_script:
        failures.append("Android build must apply the temporary GiveNamedItem dynamic-type guard")
    for token in ("ParseVector3", 'key == "mins"', 'key == "maxs"', "entity bounds require both mins and maxs"):
        if token not in dynamic_registry:
            failures.append(f"Dynamic entity collision-bounds parser is missing: {token}")
    if "definition->hasMins && definition->hasMaxs" not in dynamic_factory or "Vector mins(-16.0f, -16.0f, 0.0f)" not in dynamic_factory:
        failures.append("Dynamic prop factory must apply configured bounds or safe default collision bounds")
    if "GunmodEntityRegistry::LoadDefaultFiles();" not in rules:
        failures.append("Dynamic entity definitions are not loaded during world precache")
    if "gunmod_entity_registry.cpp" not in lists["server"] or "gunmod_script_entity.cpp" not in lists["server"]:
        failures.append("Dynamic entity runtime must be compiled only into server DLL")
    if "gunmod_entity_registry.cpp" in lists["client"] or "gunmod_script_entity.cpp" in lists["client"]:
        failures.append("Dynamic entity runtime must not be compiled into client DLL")

    registry = (ROOT / "scripts" / "apply-featureful-weapon-registry.py").read_text(encoding="utf-8")
    for token in (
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
        "weapons[WEAPON_GRAVGUN] = true;",
        "weapons[WEAPON_AR2] = true;",
        "weapons[WEAPON_BIG_COCK] = true;",
        "weapons[WEAPON_GATEOFBABYLON] = true;",
        "weapons[WEAPON_PORTALGUN] = true;",
        "weapons[WEAPON_PISTOL3] = false;",
        "weapons[WEAPON_SMG3] = false;",
        "weapons[WEAPON_RIFLE3] = false;",
        "weapons[WEAPON_SHOTGUN3] = false;",
        "weapons[WEAPON_SNIPERRIFLE3] = false;",
        "weapons[WEAPON_TOOL] = true;",
        "GunmodRules_RegisterCVars();",
        "GunmodRules_CustomWeaponsEnabled()",
    ):
        if token not in registry:
            failures.append(f"Featureful native weapon-registry adapter is missing: {token}")

    portal = (GUNMOD / "portalgun.cpp").read_text(encoding="utf-8")
    for token in (
        "LINK_ENTITY_TO_CLASS(portal_surface, CPortalSurface)",
        "LINK_WEAPON_TO_CLASS(weapon_portalgun, CPortalGun)",
        "void CPortalGun::PrimaryAttack()",
        "FirePortal(0);",
        "void CPortalGun::SecondaryAttack()",
        "FirePortal(1);",
        "m_vecNormal = Normalize(trace.vecPlaneNormal)",
        "Vector exitVelocity",
        "player->pev->velocity = exitVelocity;",
        "m_flTeleportCooldown[clientIndex]",
        "hullHalfSize",
        "supportRadius(m_vecNormal)",
        "currentDistance > entryRadius + 4.0f",
        "movedIntoPortal",
        "velocityIntoPortal",
        "pressingIntoPortal",
        "void GunmodPortalGun_OnMapTransition()",
    ):
        if token not in portal:
            failures.append(f"Portal Gun implementation is missing: {token}")
    allowed_client_sources = {"gunmod_client_weapons.cpp", "buildblock_client.cpp"}
    if lists["client"] != allowed_client_sources:
        failures.append(f"Featureful client may compile only extension-owned weapon metadata and explicit render/prediction adapters; got {sorted(lists['client'])}")
    if "portalgun.cpp" not in lists["server"]:
        failures.append("Portal Gun implementation must be server-authoritative")
    if "WEAPON_PORTALGUN 36" not in (GUNMOD / "gunmod_weapon_ids.h").read_text(encoding="utf-8"):
        failures.append("Portal Gun extension weapon ID is missing")
    if "weapon_portalgun" not in rules or "GunmodPortalGun_OnMapTransition();" not in rules:
        failures.append("Portal Gun map lifecycle or spawn allow-list integration is missing")
    package_script = (ROOT / "scripts" / "package-gunmod-assets.py").read_text(encoding="utf-8")
    if '"sprites/weapon_portalgun.txt"' not in package_script:
        failures.append("Portal Gun HUD metadata is missing from Android PAK requirements")
    if not (GUNMOD / "assets" / "sprites" / "weapon_portalgun.txt").is_file():
        failures.append("Portal Gun HUD sprite manifest file is missing")
    ar2 = (GUNMOD / "ar2.cpp").read_text(encoding="utf-8")
    if '#include "ar2_server.h"' not in ar2:
        failures.append("server-only ar2.cpp does not use isolated AR2 server service API")
    for name in ("ar2.cpp", "big_cock.cpp", "ar2ball.cpp"):
        if name not in lists["server"] or name in lists["client"]:
            failures.append(f"{name} must be compiled only into the server library")

    gate = (GUNMOD / "gateofbabylon.cpp").read_text(encoding="utf-8")
    for token in (
        "LINK_WEAPON_TO_CLASS(weapon_gateofbabylon, CGateOfBabylon)",
        "LINK_ENTITY_TO_CLASS(gateofbabylon_spawner, CGateOfBabylonSpawner)",
        "LINK_ENTITY_TO_CLASS(gateofbabylon_bolt, CGateOfBabylonBolt)",
        "MAX_GATE_SPAWNERS = 7",
        "SecondaryFireType::ALTERNATIVE_FIRE",
        "FireBolt(true)",
        "GATE_BOLT_AIR_SPEED = 2700.0f",
        "GATE_BOLT_WATER_SPEED = 2000.0f",
        "GunmodGateBoltTouchGravGun",
        "if (stage == 3)",
        "g_pGameRules->IsMultiplayer()",
        "pev->renderamt -= 2.0f",
        "DEFINE_ARRAY(CGateOfBabylon, m_hSpawners, FIELD_EHANDLE, MAX_GATE_SPAWNERS)",
    ):
        if token not in gate:
            failures.append(f"Gate of Babylon implementation is missing: {token}")
    if "gateofbabylon.cpp" not in lists["server"]:
        failures.append("Gate of Babylon weapon must be server-only")
    gravgun = (GUNMOD / "gravgun.cpp").read_text(encoding="utf-8")
    if "GunmodGateBoltTouchGravGun(target, attacker, stage)" not in gravgun:
        failures.append("Gravity Gun does not dispatch Gate of Babylon bolt interaction")
    for token in (
        "target->pev->movetype = MOVETYPE_BOUNCE;",
        "target->pev->friction = 1.0f;",
        "Use the same native bounce movement as Gunmod grenades and satchels.",
    ):
        if token not in gravgun:
            failures.append(f"Gravity Gun grenade-style movement is missing: {token}")
    if "CGunmodTossMotionController" in gravgun or "GunmodTrackTossEntity" in gravgun:
        failures.append("obsolete custom toss-motion controller must be removed")

    ar2ball = (GUNMOD / "ar2ball.cpp").read_text(encoding="utf-8")
    for token in (
        "LINK_ENTITY_TO_CLASS(ar2grenade, CAR2Ball)",
        "m_flFuseTime",
        "TouchGravGun",
        "DMG_DISINTEGRATE",
        "RadiusDamageInfo(DamageInfo(30.0f, DMG_SHOCK), 200.0f)",
        "RadiusDamageInfo(DamageInfo(200.0f, DMG_SHOCK), 30.0f)",
        "DEFINE_FIELD(CAR2Ball, m_flFuseTime, FIELD_TIME)",
    ):
        if token not in ar2ball:
            failures.append(f"AR2 energy-ball implementation is missing: {token}")

    for token in (
        "LINK_WEAPON_TO_CLASS(weapon_ar2, CAR2)",
        "WeaponId() const override { return WEAPON_AR2; }",
        "void CAR2::PrimaryAttack()",
        "void CAR2::SecondaryAttack()",
        "FireBulletsPlayer(",
        "GunmodAR2_LaunchEnergyBall(",
        "m_flNextSecondaryAttack = gpGlobals->time + 2.0f",
    ):
        if token not in ar2:
            failures.append(f"AR2 weapon implementation is missing: {token}")

    ar2_server = (GUNMOD / "ar2_server.cpp").read_text(encoding="utf-8")
    if 'UTIL_PrecacheOther("ar2grenade")' not in ar2_server:
        failures.append("AR2 server precache does not register the energy-ball entity")

    packager = (ROOT / "scripts" / "package-gunmod-assets.py").read_text(encoding="utf-8")
    for token in (
        '"models/ar2grenade.mdl"', '"models/w_ar2.mdl"', '"models/v_ar2.mdl"',
        '"models/p_ar2.mdl"', '"sprites/weapon_ar2.txt"',
        '"sound/ar2/ar2explosion.wav"', '"sound/ar2/ar2launch1.wav"',
    ):
        if token not in packager:
            failures.append(f"AR2 resource packaging requirement is missing: {token}")

    # The Featureful client is intentionally not extended or linked with Gunmod code.
    if "apply-featureful-weapon-placeholders.py" not in build_script or "WEAPONS_SHARED_BACKUP" not in build_script:
        failures.append("Five animated placeholders must be injected into and restored from the server-only weapons_shared.cpp build copy")

    # Jump Kit pickup and deterministic shared movement prediction.
    jumpkit_item = (GUNMOD / "jumpkit.cpp").read_text(encoding="utf-8")
    for token in ("LINK_ENTITY_TO_CLASS(item_jumpkit, CItemJumpKit)", "GUNMOD_JUMPKIT_OWNED", "models/w_longjump.mdl"):
        if token not in jumpkit_item:
            failures.append(f"Jump Kit pickup implementation is missing: {token}")
    jumpkit_shared = (GUNMOD / "jumpkit_shared.cpp").read_text(encoding="utf-8")
    for token in (
        "JUMPKIT_DOUBLE_JUMP_SPEED = 350.0f",
        "JUMPKIT_SLIDE_START_SPEED = 170.0f", "JUMPKIT_SLIDE_END_SPEED = 80.0f",
        "JUMPKIT_WALL_RUN_ACCEL",
        "GunmodJumpKit_PreMove",
        "GunmodJumpKit_PostMove",
    ):
        if token not in jumpkit_shared:
            failures.append(f"Jump Kit shared movement implementation is missing: {token}")
    if "jumpkit_shared.cpp" not in lists["server"] or "jumpkit_shared.cpp" in lists["client"]:
        failures.append("Jump Kit shared movement implementation must be compiled into the server only")
    if "jumpkit.cpp" not in lists["server"] or "jumpkit.cpp" in lists["client"]:
        failures.append("Jump Kit pickup entity must be server-only")

    # Validate the restored contact-aware wallrun controller: one-way horizontal
    # attraction, vertical-only damping, tangent steering, and brief
    # trace-miss tolerance must all remain present.
    for token in (
        "void ApplyWallRunAdhesion(playermove_s* move, float wallDistance)",
        "JUMPKIT_WALL_TARGET_DISTANCE",
        "JUMPKIT_WALL_ADHESION_STIFFNESS",
        "JUMPKIT_WALL_VERTICAL_DAMPING",
        "JUMPKIT_WALL_ADHESION_MAX_ACCEL",
        "void ApplyWallSlideVerticalControl(playermove_s* move)",
        "const float damping = std::exp(-JUMPKIT_WALL_VERTICAL_DAMPING * frameTime);",
        "move->velocity.z *= damping;",
        "void ApplyWallRunTangentControl(playermove_s* move)",
        "move->maxspeed * JUMPKIT_WALL_RUN_SPEED_SCALE",
        "ApplyWallRunAdhesion(move, wallDistance);",
        "ApplyWallSlideVerticalControl(move);",
        "ApplyWallRunTangentControl(move);",
        "JUMPKIT_WALL_CONTACT_GRACE",
        "move->vuser3.x = CurrentTimeSeconds(move);",
        "move->vuser2 = Vector(lastWallNormal.x, lastWallNormal.y, 1.0f);",
        "if (FindWallAlongNormal(move, lockedNormal, lockedDistance))",
        "if (addSpeed > 0.0f)",
    ):
        if token not in jumpkit_shared:
            failures.append(f"Wallrun contact/adhesion implementation is missing: {token}")
    if jumpkit_shared.count("ApplyWallRunAdhesion(move, wallDistance);") != 1:
        failures.append("Wallrun adhesion must be applied exactly once per active pre-move frame")
    if "move->gravity = 0.001f;" in jumpkit_shared or "move->gravity = 0.0f;" in jumpkit_shared:
        failures.append("Wallrun must preserve world gravity and compensate through vertical stabilization")
    if "JUMPKIT_WALL_RUN_DURATION = 1.75f" not in jumpkit_shared or "ApplyWallRunTimedExit(move);" not in jumpkit_shared:
        failures.append("Wallrun must preserve the configured 1.75-second duration and timed exit")
    if "JUMPKIT_WALL_MAX_DURATION" in jumpkit_shared or "WALL_LOCKED" in jumpkit_shared:
        failures.append("Wallrun must not use obsolete locked-steering state")

    # The double jump is edge-armed by a released-jump state followed by a
    # fresh held input; wall exits clear that state so the player must release.
    for token in (
        "bool JumpPressed(const playermove_s* move)",
        "GUNMOD_JUMPKIT_AIRBORNE",
        "if (!(move->iuser4 & GUNMOD_JUMPKIT_AIRBORNE))",
        "move->iuser4 |= GUNMOD_JUMPKIT_JUMP_RELEASED;",
        "(move->iuser4 & GUNMOD_JUMPKIT_JUMP_RELEASED)",
        "!(move->iuser4 & GUNMOD_JUMPKIT_DOUBLE_USED)",
        "move->iuser4 &= ~GUNMOD_JUMPKIT_JUMP_RELEASED;",
        "PlayDoubleJumpSound(move);",
        "PlayRechargeSound(move);",
    ):
        if token not in jumpkit_shared:
            failures.append(f"Double-jump release/press or recharge behavior is missing: {token}")

    # Movement samples are sound-directory-relative and match the server
    # precache list. The server must not gate playback on runfuncs or perform
    # COM_FileSize preflight checks against a potentially different filesystem.
    for token in (
        '"sound/tf2/jumpjet_dj_1.wav"',
        '"sound/tf2/jumpjet_jumpstart_1.wav"',
        '"sound/tf2/jumpjet_wallrunbody_1.wav"',
        '"sound/tf2/jumpjet_chuff_1.wav"',
        'EMIT_SOUND_DYN(player, channel, sample,',
        "INDEXENT(move->player_index + 1)",
        "if (!player || player->free)",
        "JUMPKIT_SOUND_CHANNEL_ITEM",
        "g_rechargeSounds, 3, JUMPKIT_SOUND_CHANNEL_ITEM",
        "PlayWallRunSound(move);",
        "PlayWallLeaveSound(move);",
        "PlayRechargeSound(move);",
    ):
        if token not in jumpkit_shared:
            failures.append(f"Jump Kit sound mapping or playback is missing: {token}")
    for forbidden in ("AuditJumpKitSounds", "move->COM_FileSize", "missing sound:", "move->runfuncs"):
        if forbidden in jumpkit_shared:
            failures.append(f"Obsolete Jump Kit sound gate/audit remains: {forbidden}")
    if "FrameDelta(move)" not in jumpkit_shared or "move->frametime" in jumpkit_shared:
        failures.append("Jump Kit pre-move physics must use the current cmd.msec, not stale frametime")
    for token in (
        "const float gapError = wallDistance - JUMPKIT_WALL_TARGET_DISTANCE;",
        "float acceleration = gapError > 0.0f",
        "? -JUMPKIT_WALL_ADHESION_STIFFNESS * gapError",
        "ApplyWallRunViewTilt(move);",
    ):
        if token not in jumpkit_shared:
            failures.append(f"Jump Kit no-input wall attachment or camera tilt is missing: {token}")
    pm_hook = (ROOT / "scripts" / "apply-gunmod-jumpkit-pm.py").read_text(encoding="utf-8")
    for token in ("GunmodJumpKit_PreMove(pmove);", "GunmodJumpKit_PostMove(pmove);"):
        if token not in pm_hook:
            failures.append(f"Featureful PM_Move Jump Kit hook is missing: {token}")
    if "apply-gunmod-jumpkit-pm.py" not in build_script or "PM_SHARED_BACKUP" not in build_script:
        failures.append("Android build must apply and restore the temporary Jump Kit PM_Move adapter")
    if "apply-featureful-hud-colorful.py" not in build_script or "PLAYER_BACKUP" not in build_script:
        failures.append("Android build must apply and restore the server-side HUD color update hook")
    if "apply-gunmod-hud-colorful.py" not in build_script:
        failures.append("Android build must inject the client HUD color receiver")
    for backup in ("HUD_UTIL_BACKUP", "HUD_RENDERER_BACKUP", "HUD_MSG_BACKUP"):
        if backup not in build_script:
            failures.append(f"Android build must restore temporary Featureful HUD source: {backup}")

    hud_hook = (ROOT / "scripts" / "apply-featureful-hud-colorful.py").read_text(encoding="utf-8")
    for token in ("GunmodHudColor_Update(this);", "CBasePlayer::PreThink()", "SetMovementMode();"):
        if token not in hud_hook:
            failures.append(f"Server HUD color player hook is missing: {token}")
    hud_client = (ROOT / "scripts" / "apply-gunmod-hud-colorful.py").read_text(encoding="utf-8")
    for token in (
        "HudColorfulSetState",
        "m_forcedHudDrawNoSuit = drawNoSuit & 0x7f;",
        "(drawNoSuit & 0x80) != 0",
        "HudColorfulTransform(r, g, b);",
    ):
        if token not in hud_client:
            failures.append(f"Server-driven HUD color receiver is missing: {token}")
    if "GetClientTime" in hud_client or 'CVAR_CREATE("hud_colorful"' in hud_client:
        failures.append("HUD rainbow phase must not be calculated or enabled by a client-side CVar")
    for token in (
        'cvar_t hud_colorful = {"hud_colorful", "0", FCVAR_SERVER};',
        'cvar_t hud_colorful_speed = {"hud_colorful_speed", "0.35", FCVAR_SERVER};',
        'cvar_t hud_colorful_mode = {"hud_colorful_mode", "0", FCVAR_SERVER};',
        "CVAR_REGISTER(&hud_colorful_mode);",
        "Color3 GunmodHudColorfulColor(float time, int slot)",
        "if (mode == 0)",
        "else if (mode == 1)",
        "else if (mode == 2)",
        "else if (mode == 3)",
        "else if (mode == 4)",
        "else if (mode >= 5 && mode <= 13)",
        "static const int families[9][3]",
        "CVAR_REGISTER(&hud_colorful);",
        "GunmodHudColor_Update(CBasePlayer* player)",
        "GunmodHudColorfulColor(gpGlobals->time, slot)",
        "GunmodHudColorfulSend(player, GunmodHudColorfulColor(gpGlobals->time, slot), true);",
        "state.nextUpdate = gpGlobals->time + 0.1f;",
        "g_hudColorfulLastTime",
        "gpGlobals->time < g_hudColorfulLastTime",
        "g_hudColorfulSlots[i].nextUpdate = 0.0f;",
        "WRITE_BYTE(hudDrawNoSuit);",
        "hudDrawNoSuit |= 0x80;",
    ):
        if token not in rules:
            failures.append(f"Server-authoritative HUD colorful implementation is missing: {token}")

    if "if(NOT TARGET server)" not in text:
        failures.append("CMake does not fail when the server target is absent")

    # Human chat is hooked after Featureful validates and broadcasts it. The
    # server interaction policy requires explicit bot targeting for insults,
    # excludes FakeClient senders, and arbitrates a single responder.
    bot_chat = (ROOT / "port" / "gunmod" / "bot_chat_interaction.cpp").read_text(encoding="utf-8")
    for token in (
        "BotChat_ClassifyPlayerMessage",
        "ExplicitlyTargetsBot(message, botName)",
        "state->lastEventToken[responderSlot] == eventToken",
        "state->nextBotReplyTime[responderSlot] = now + 8.0f;",
        "if (GunmodBot_IsBotEntity(sender))",
        "BotChat_SelectInteractionResponder",
        "GunmodBotChat_QueueReply",
        "g_nextBotToBotChat",
        "g_botChatReplyTime",
        "MESSAGE_BEGIN(MSG_ONE, gmsgSayText",
    ):
        if token not in bot_chat:
            failures.append(f"Bot chat interaction safeguard is missing: {token}")
    if "candidates[i]" not in bot_chat or "BotChatInteraction::Greeting" not in bot_chat:
        failures.append("Multi-bot greeting response path is missing")
    if "BotChatInteraction::Insult" not in bot_chat:
        failures.append("Single-target insult response path is missing")
    bot_chat_patch = (ROOT / "scripts" / "apply-featureful-bot-chat.py").read_text(encoding="utf-8")
    if "GunmodBotChat_OnPlayerMessage(pEntity, p, teamonly);" not in bot_chat_patch or "GunmodBotChat_Think();" not in bot_chat_patch:
        failures.append("Featureful Host_Say/StartFrame bot-chat integration hooks are missing")
    if "apply-featureful-bot-chat.py" not in build_script or "CLIENT_BACKUP" not in build_script:
        failures.append("Android build must apply and restore the temporary Featureful bot-chat adapter")
    if "bot_chat_interaction.cpp" not in lists["server"] or "bot_chat_interaction.cpp" in lists["client"]:
        failures.append("Bot chat interaction must be compiled into the server DLL only")

    # The Bot runtime is server-only and mode-separated: single-player uses
    # server-owned NPC-style player edicts; DM and Co-op retain FakeClient
    # lifecycle so their normal multiplayer spawn and client-frame behavior
    # cannot be replaced by the single-player implementation.
    bot_ai = (ROOT / "port" / "gunmod" / "bot_ai.cpp").read_text(encoding="utf-8")
    bot_singleplayer = (ROOT / "port" / "gunmod" / "bot_singleplayer.cpp").read_text(encoding="utf-8")
    for token in (
        "pfnCreateNamedEntity",
        'ALLOC_STRING("gunmod_bot")',
        "DispatchSpawn(entity)",
        "pfnCreateFakeClient",
        "ClientConnect(entity, name",
        "ClientPutInServer(entity)",
        "if (singlePlayerNpc) {",
        "if (!singlePlayerNpc && entity->pvPrivateData)",
        "pfnWalkMove(bot",
        "pfnRunPlayerMove",
        "FindEnemy(bot)",
        "HasLineOfSight",
        "gm_bot_quota",
        "bot_add",
        "bot_kick",
        "bot_pause",
        "bot_resume",
    ):
        if token not in bot_ai:
            failures.append(f"Mode-separated server Bot AI runtime is missing: {token}")
    if "const bool singlePlayerNpc = !g_pGameRules->IsMultiplayer();" not in bot_ai:
        failures.append("Single-player NPC creation is not explicitly isolated from multiplayer")
    for token in (
        "class CGunmodServerBotPlayer : public CBasePlayer",
        "bool IsNetClient() override { return false; }",
        "bool IsPlayer() override { return true; }",
        "LINK_ENTITY_TO_CLASS(gunmod_bot, CGunmodServerBotPlayer)",
        "player->SetAnimation(PLAYER_ATTACK1)",
        "player->SetAnimation(PLAYER_WALK)",
        "player->SetAnimation(PLAYER_IDLE)",
    ):
        if token not in bot_singleplayer:
            failures.append(f"Single-player NPC runtime is missing: {token}")
    if ("bot_ai.cpp" not in lists["server"] or "bot_ai.cpp" in lists["client"] or
        "bot_singleplayer.cpp" not in lists["server"] or "bot_singleplayer.cpp" in lists["client"]):
        failures.append("Bot AI and the isolated single-player NPC module must be compiled into the server DLL only")
    bot_sound_patch = (ROOT / "scripts" / "apply-featureful-server-bot-sound.py").read_text(encoding="utf-8")
    if "apply-featureful-server-bot-sound.py" not in build_script or "SOUNDENT_BACKUP" not in build_script or "ClientSoundIndex" not in bot_sound_patch:
        failures.append("Server-owned Bot sound-slot guard must be applied and restored by the Android build")
    bot_player_patch = (ROOT / "scripts" / "apply-featureful-server-bot-player.py").read_text(encoding="utf-8")
    if "apply-featureful-server-bot-player.py" not in build_script or "PLAYER_BACKUP" not in build_script or "IsNetClient()" not in bot_player_patch:
        failures.append("Server-owned Bot player-frame sound guard must be applied and restored by the Android build")
    bot_ai_patch = (ROOT / "scripts" / "apply-featureful-bot-ai.py").read_text(encoding="utf-8")
    for token in ("GunmodBot::GunmodBot_Think();", "GunmodBot::GunmodBot_RegisterCommands();",
                  "void StartFrame()", "void GameDLLInit()"):
        if token not in bot_ai_patch:
            failures.append(f"Featureful Bot AI lifecycle adapter is missing: {token}")
    if "apply-featureful-bot-ai.py" not in build_script or "GAME_BACKUP" not in build_script or "CLIENT_BACKUP" not in build_script:
        failures.append("Android build must apply and restore temporary Bot AI lifecycle hooks")

    if failures:
        for failure in failures:
            print("FAIL:", failure, file=sys.stderr)
        return 1
    print("OK: Gunmod gameplay is server-authoritative; client weapon metadata and shared prediction are registered")
    print(f"Server units: {len(lists['server'])}; client metadata/shared units: {len(lists['client'])}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
