#!/usr/bin/env python3
"""Validate Gunmod client/server translation-unit ownership."""
from __future__ import annotations
import sys
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "cmake" / "GunmodProjectInclude.cmake"
GUNMOD = ROOT / "port" / "gunmod"

EXPECTED = {
    "server": {
        "ar2.cpp", "big_cock.cpp", "gunmod_rules.cpp", "gunmod_entity_registry.cpp", "gunmod_script_entity.cpp", "gunmod_lua_runtime.cpp", "coop.cpp", "coop_checkpoint_state.cpp", "prop.cpp",
        "gravgun.cpp", "ar2ball.cpp", "ar2_ammo.cpp", "ar2_server.cpp",
        "big_cock_ammo.cpp", "flying_crowbar.cpp", "bottle.cpp",
        "gmgrenade.cpp", "gateofbabylon.cpp", "portalgun.cpp", "jumpkit.cpp", "jumpkit_shared.cpp",
        "bot_drop_memory.cpp", "bot_cliff_behavior.cpp", "bot_panic_fall.cpp", "bot_chat_lines.cpp", "bot_chat_interaction.cpp", "bot_ai.cpp",
    },
    "client": {"gunmod_client_weapons.cpp", "jumpkit_shared.cpp"},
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
    coop_patch = (ROOT / "scripts" / "apply-featureful-coop-pickups.py").read_text(encoding="utf-8")
    for token in ("GunmodCoop_OnPlayerGotWeapon(pPlayer, pWeapon);", "GunmodCoop_OnPlayerGotItem(pPlayer, pItem);", "GunmodCoop_OnPlayerGotAmmo(pPlayer, szName, iCount);", "GunmodCoop_OnPlayerSpawn(pPlayer);", "GunmodCoop_ClientCommand(pPlayer, pcmd)", "GunmodCoop_OnPlayerKilled(pVictim);", "GunmodCoop_OnBeforeChangeLevel();"):
        if token not in coop_patch:
            failures.append(f"Featureful Co-op callback adapter is missing: {token}")

    rules = (GUNMOD / "gunmod_rules.cpp").read_text(encoding="utf-8")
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
    if "GunmodCoop_OnAutosave" not in autosave_patch or '"autosave' not in autosave_patch or "IsCoOp()" not in autosave_patch:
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
    if ("GunmodEntityRegistry::LoadDefaultFiles();" not in rules and
            "GunmodEntityRegistry_LoadDefaultFiles();" not in rules):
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
    allowed_client_sources = {"gunmod_client_weapons.cpp", "jumpkit_shared.cpp"}
    if lists["client"] != allowed_client_sources:
        failures.append(f"Featureful client may compile only weapon metadata/shared prediction sources; got {sorted(lists['client'])}")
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
        "JUMPKIT_SLIDE_MIN_SPEED = 250.0f",
        "JUMPKIT_WALL_RUN_ACCEL",
        "GunmodJumpKit_PreMove",
        "GunmodJumpKit_PostMove",
    ):
        if token not in jumpkit_shared:
            failures.append(f"Jump Kit shared movement implementation is missing: {token}")
    if "jumpkit_shared.cpp" not in lists["server"] or "jumpkit_shared.cpp" not in lists["client"]:
        failures.append("Jump Kit shared movement implementation must be compiled into both DLLs")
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
        'move->PM_PlaySound(channel, sounds[index],',
        "if (!move || !move->PM_PlaySound || count <= 0)",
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
        "if (sender->v.flags & FL_FAKECLIENT)",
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

    # The native bot runtime must remain server-only and use engine FakeClient
    # creation plus RunPlayerMove without extending the client DLL.
    bot_ai = (ROOT / "port" / "gunmod" / "bot_ai.cpp").read_text(encoding="utf-8")
    for token in (
        "pfnCreateFakeClient",
        "pfnRunPlayerMove",
        "ClientConnect(entity, name",
        "ClientPutInServer(entity)",
        "FindEnemy(bot)",
        "HasLineOfSight",
        "gm_bot_quota",
        "bot_add",
        "bot_kick",
        "bot_pause",
        "bot_resume",
    ):
        if token not in bot_ai:
            failures.append(f"Server-side Bot AI runtime is missing: {token}")
    if "bot_ai.cpp" not in lists["server"] or "bot_ai.cpp" in lists["client"]:
        failures.append("Bot AI runtime must be compiled into the server DLL only")
    bot_ai_patch = (ROOT / "scripts" / "apply-featureful-bot-ai.py").read_text(encoding="utf-8")
    for token in ("GunmodBot::GunmodBot_Think();", "GunmodBot::GunmodBot_RegisterCommands();",
                  "void StartFrame()", "void GameDLLInit()"):
        if token not in bot_ai_patch:
            failures.append(f"Featureful Bot AI lifecycle adapter is missing: {token}")
    if "apply-featureful-bot-ai.py" not in build_script or "GAME_BACKUP" not in build_script or "CLIENT_BACKUP" not in build_script:
        failures.append("Android build must apply and restore temporary Bot AI lifecycle hooks")

    # Embedded Lua is a server-only runtime with bounded execution and VFS loading.
    lua_runtime = (GUNMOD / "gunmod_lua_runtime.cpp").read_text(encoding="utf-8")
    lua_header = (GUNMOD / "gunmod_lua_runtime.h").read_text(encoding="utf-8")
    lua_registry = (GUNMOD / "gunmod_entity_registry.cpp").read_text(encoding="utf-8")
    lua_factory = (GUNMOD / "gunmod_script_entity.cpp").read_text(encoding="utf-8")
    lua_cmake = CMAKE.read_text(encoding="utf-8")
    for token in (
        "lua-5.4.9.tar.gz",
        "URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6",
        "add_library(gunmod_lua STATIC",
        "target_link_libraries(server PRIVATE gunmod_lua)",
    ):
        if token not in lua_cmake:
            failures.append(f"Pinned server Lua dependency integration is missing: {token}")
    for token in (
        "lua_newstate(LuaAllocator, &g_luaMemory)",
        "16u * 1024u * 1024u",
        "g_instructionBudget = 200000",
        "lua_sethook(L, LuaInstructionHook",
        '"io", "os", "package", "require"',
        '"pcall", "xpcall"',
        "lua_pushboolean(L, 0)", "PhysicsIsAvailable",
        "LOAD_FILE_FOR_ME",
        "scripts/gunmod/",
        "Entity", "Player", "Item", "Prop", "NPC", "Weapon", "Trace", "Hook", "Event",
        "Timer", "Config", "Resource", "Game", "Command", "Physics",
        "EntityRegisterDefinition", "ItemRegister", "PropRegister", "NPCRegister", "WeaponRegister",
        "ScriptLoad", "g_loadingScripts",
        "LuaDispatchEntity", "LuaDispatchHook", "LuaDispatchCommand", "LuaInitializeState", "g_behaviorHasThink",
        "g_nextHookGeneration", "g_nextTimerGeneration", "it->second.generation != generation",
        "256", "512", "ScriptLoad", "PlayerGetAimVector", "NPCSetSchedule",
        "IsBehaviorCallbackName", "dynamic behavior registry reached", "hook registry reached",
        "IsKnownDefinitionField", "definition contains an unknown or non-string field name",
        "RemoveBehavior", "CommandRemove",
        "luaL_requiref(g_lua", 'luaL_loadbufferx(g_lua, source.c_str(), source.size(), path.c_str(), "t")', "1024 * 1024", "512-file limit", "EntitySetSize", "EntitySetRenderColor",
        "EntityGetGroundEntity", "EntityGetNextThink", "EntitySetNextThink",
        "EntityTakeDamage", "take_damage", "OnEntityTakeDamage",
        "LuaIntegerConstant", "damageConstants", "useTypeConstants",
        "ReadDamageBoolOption", "ReadDamageNumberOption", "ReadDamageIntegerOption",
        "VectorIndex", "VectorNewIndex", "PushFiniteVector", "CheckInt32", "CheckOptionalInt32",
        "moveTypeConstants", "solidConstants",
        "EntityFindAllByTargetname", "EntityFindInSphere",
        "EntitySetSequence", "EntitySetFrame", "EntitySetEffects", "EntitySetRenderFx",
        "PlayerGetHealth", "PlayerGetTeam", "PlayerSetViewAngles", "PlayerIsAlive",
        "PlayerTakeHealth", "PlayerTakeArmor", "EntityTakeHealth", "EntityTakeDamage",
        "PlayerGetButtonsPressed", "PlayerGetMaxArmor", "PlayerSetMaxArmor",
        "PlayerGiveAmmo", "WeaponSetClip", "WeaponGetPlayer", "WeaponGetMaxClip",
        "WeaponGetPrimaryAmmoName", "WeaponGetSlot", "WeaponSendAnimation",
        "WeaponGetTimeWeaponIdle", "WeaponFireBullets",
        "GunmodLuaRuntime_OnMapPrecache", "OnMapStart", "OnMapEnd",
    ):
        if token not in lua_runtime:
            failures.append(f"Lua runtime sandbox/API implementation is missing: {token}")
    for token in ("GunmodLuaRuntime_Initialize", "GunmodLuaRuntime_LoadScript",
                  'GunmodLuaRuntime_LoadScript("init.lua")', "it->script.c_str()"):
        if token not in lua_registry:
            failures.append(f"Lua startup/entity-script loading bridge is missing: {token}")
    script_adapter = lua_factory.split("class CGunmodScriptEntity", 1)[-1].split("class CGunmodDynamicItem", 1)[0]
    npc_adapter = lua_factory.split("class CGunmodDynamicNPC", 1)[-1].split("class CGunmodDynamicWeapon", 1)[0]
    if script_adapter.count("void Think() override") != 1 or "CBaseMonster::Think()" in script_adapter:
        failures.append("Generic dynamic entity must have exactly one non-monster Think override")
    if npc_adapter.count("void MonsterThink() override") != 1 or "CBaseMonster::MonsterThink()" not in npc_adapter:
        failures.append("Dynamic NPC Lua Think must chain to native CBaseMonster::MonsterThink")
    if "GunmodLuaRuntime_CallEntity(m_szDefinition, \"touch\"" not in npc_adapter or "GunmodLuaRuntime_CallEntity(m_szDefinition, \"use\"" not in npc_adapter:
        failures.append("Dynamic NPC Touch/Use Lua callbacks are missing")
    if 'GunmodLuaRuntime_HasEntityCallback(m_szDefinition, "think")' not in script_adapter:
        failures.append("Dynamic prop/entity Think callback scheduling is missing")
    for token in ('"spawn"', '"touch"', '"use"', '"think"', '"take_damage"', '"remove"',
                  '"pickup"', '"killed"', '"primary_attack"', '"secondary_attack"', '"reload"',
                  "GunmodLuaRuntime_EmitHook"):
        if token not in lua_factory:
            failures.append(f"Dynamic entity Lua behavior dispatch is missing: {token}")
    if "gunmod_lua_runtime.cpp" not in lists["server"] or "gunmod_lua_runtime.cpp" in lists["client"]:
        failures.append("Lua runtime must be compiled into the server DLL only")
    if "gunmod_lua" in text.split("set(_gunmod_client_sources", 1)[-1].split(")", 1)[0]:
        failures.append("Lua runtime/library must not be attached to the client target")
    if not (ROOT / "GUNMOD_LUA_API.md").is_file():
        failures.append("Lua API reference document is missing")
    if not (GUNMOD / "assets" / "scripts" / "gunmod" / "init.lua").is_file():
        failures.append("Lua bootstrap script is missing from packaged integration assets")
    if not (GUNMOD / "assets" / "scripts" / "gunmod" / "entities" / "gm_lua_crate.lua").is_file():
        failures.append("Lua dynamic-entity behavior sample is missing")
    if not (GUNMOD / "assets" / "scripts" / "gunmod" / "weapons" / "gm_lua_pulse.lua").is_file():
        failures.append("Lua weapon behavior sample is missing")
    lua_cfg = (GUNMOD / "assets" / "cfg" / "gunmod" / "entities.cfg").read_text(encoding="utf-8")
    if 'entity gm_lua_crate' not in lua_cfg or 'script "entities/gm_lua_crate.lua"' not in lua_cfg:
        failures.append("Lua-driven dynamic entity sample definition is missing")
    lua_pak_builder = (ROOT / "scripts" / "package-gunmod-assets.py").read_text(encoding="utf-8")
    for asset in ("cfg/gunmod/entities.cfg", "cfg/gunmod/entities.json",
                  "scripts/gunmod/init.lua", "scripts/gunmod/entities/gm_lua_crate.lua",
                  "scripts/gunmod/weapons/gm_lua_pulse.lua"):
        if asset not in lua_pak_builder:
            failures.append(f"Lua runtime asset is not required by the PAK builder: {asset}")
    if not (ROOT / "THIRD_PARTY_LICENSES" / "LUA-5.4.9.txt").is_file():
        failures.append("Lua third-party license notice is missing")

    if failures:
        for failure in failures:
            print("FAIL:", failure, file=sys.stderr)
        return 1
    print("OK: Gunmod gameplay is server-authoritative; client weapon metadata and shared prediction are registered")
    print(f"Server units: {len(lists['server'])}; client metadata/shared units: {len(lists['client'])}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
