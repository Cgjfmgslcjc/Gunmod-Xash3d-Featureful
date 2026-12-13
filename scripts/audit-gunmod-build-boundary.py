#!/usr/bin/env python3
"""Validate Gunmod client/server translation-unit ownership."""
from __future__ import annotations
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "cmake" / "GunmodProjectInclude.cmake"
GUNMOD = ROOT / "port" / "gunmod"

EXPECTED = {
    "shared_weapon": {"ar2.cpp", "big_cock.cpp"},
    "server": {
        "gunmod_rules.cpp", "prop.cpp", "gravgun.cpp", "ar2ball.cpp",
        "ar2_ammo.cpp", "ar2_server.cpp", "big_cock_ammo.cpp",
        "flying_crowbar.cpp", "bottle.cpp", "gmgrenade.cpp", "gateofbabylon.cpp", "portalgun.cpp",
    },
    "client": {"gunmod_client_weapons.cpp"},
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
        "shared_weapon": source_list(text, "shared_weapon"),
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

    if lists["shared_weapon"] & (lists["server"] | lists["client"]):
        failures.append("shared weapon source is redundantly listed in a private source set")
    if "target_sources(client PRIVATE ${_gunmod_shared_weapon_sources} ${_gunmod_client_sources})" not in text:
        failures.append("Gunmod shared weapon and metadata sources are not compiled into the client target")
    if len(lists["server"] | lists["client"] | lists["shared_weapon"]) != sum(map(len, lists.values())):
        failures.append("a translation unit is assigned to multiple ownership sets")

    for name in ("ar2_ammo.cpp", "ar2_server.cpp", "big_cock_ammo.cpp"):
        source = (GUNMOD / name).read_text(encoding="utf-8")
        if "#ifndef CLIENT_DLL" not in source or "#error" not in source:
            failures.append(f"{name} lacks a compile-time server-only guard")

    for name in ("ar2.cpp", "ar2_server.cpp", "ar2_ammo.cpp", "ar2ball.cpp",
                 "big_cock.cpp", "big_cock_ammo.cpp", "gunmod_client_weapons.cpp"):
        failures.extend(check_preprocessor_balance(GUNMOD / name))

    for name in ("ar2.cpp", "big_cock.cpp"):
        source = (GUNMOD / name).read_text(encoding="utf-8")
        if "LINK_WEAPON_TO_CLASS" not in source or "CLIENT_DLL" not in source:
            failures.append(f"{name} is not a CLIENT_DLL-aware shared weapon translation unit")

    rules = (GUNMOD / "gunmod_rules.cpp").read_text(encoding="utf-8")
    if "GameDLL_ExtensionImpulse101" in rules:
        failures.append("obsolete direct impulse-101 callback remains; use Featureful's native weapon registry")
    if "void GameDLL_ExtensionPlayerSpawn(CBasePlayer* player)" not in rules:
        failures.append("Gunmod non-Co-op spawn-loadout callback is missing")
    if "GunmodRules_GiveSpawnLoadout(player);" not in rules:
        failures.append("Gunmod spawn callback does not invoke its configured loadout helper")

    registry = (ROOT / "scripts" / "apply-featureful-weapon-registry.py").read_text(encoding="utf-8")
    for token in (
        'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)',
        'WeaponNameAndId("ar2", WEAPON_AR2)',
        'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)',
        'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)',
        'WeaponNameAndId("portalgun", WEAPON_PORTALGUN)',
        "weapons[WEAPON_GRAVGUN] = true;",
        "weapons[WEAPON_AR2] = true;",
        "weapons[WEAPON_BIG_COCK] = true;",
        "weapons[WEAPON_GATEOFBABYLON] = true;",
        "weapons[WEAPON_PORTALGUN] = true;",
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
        "PORTAL_PLAYER_HALF_WIDTH",
        "m_vecPreviousCenter",
        "previous <= 0.0f || currentDistance > 0.0f",
        "crossingFraction = previous / denominator",
        "void GunmodPortalGun_OnMapTransition()",
    ):
        if token not in portal:
            failures.append(f"Portal Gun implementation is missing: {token}")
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
    client = (GUNMOD / "gunmod_client_weapons.cpp").read_text(encoding="utf-8")
    if "LINK_WEAPON_TO_CLASS(weapon_portalgun, CPortalGunClient)" not in client:
        failures.append("Portal Gun client weapon metadata registration is missing")
    ar2 = (GUNMOD / "ar2.cpp").read_text(encoding="utf-8")
    if '#include "ar2_server.h"' not in ar2:
        failures.append("shared ar2.cpp does not use isolated AR2 server service API")
    if "ar2.cpp" not in lists["shared_weapon"] or "ar2.cpp" in lists["server"] | lists["client"]:
        failures.append("AR2 weapon implementation must be shared between client and server")
    if "big_cock.cpp" not in lists["shared_weapon"] or "big_cock.cpp" in lists["server"] | lists["client"]:
        failures.append("Big Cock weapon implementation must be shared between client and server")
    if "ar2ball.cpp" not in lists["server"] or "ar2ball.cpp" in lists["client"] | lists["shared_weapon"]:
        failures.append("AR2 energy-ball implementation must be server-only")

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
        "class CGunmodTossMotionController",
        'CVAR_GET_FLOAT("sv_friction")',
        'CVAR_GET_FLOAT("sv_stopspeed")',
        "entry.lastVelocity",
        "GunmodTrackTossEntity(target);",
        "reboundZ = -incomingZ * 0.35f",
        "entity->pev->flags &= ~FL_ONGROUND",
        "entity->pev->movetype != MOVETYPE_TOSS",
    ):
        if token not in gravgun:
            failures.append(f"Gravity Gun toss-motion handling is missing: {token}")
    if "target->pev->movetype = MOVETYPE_BOUNCE" in gravgun:
        failures.append("ordinary Gravity Gun loose entities must not be converted to MOVETYPE_BOUNCE")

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

    client = (GUNMOD / "gunmod_client_weapons.cpp").read_text(encoding="utf-8")
    if "LINK_WEAPON_TO_CLASS(weapon_gravgun, CGravGunClient)" not in client:
        failures.append("Gravity Gun client metadata mirror is missing")
    for forbidden in ("CAR2Client", "CBigCockClient", "weapon_ar2", "weapon_big_cock"):
        if forbidden in client:
            failures.append(f"shared weapon class incorrectly replaced by a client mirror: {forbidden}")

    if "if(NOT TARGET server)" not in text or "if(NOT TARGET client)" not in text:
        failures.append("CMake does not fail when required targets are absent")

    if failures:
        for failure in failures:
            print("FAIL:", failure, file=sys.stderr)
        return 1
    print("OK: Gunmod shared weapon and client/server source ownership matches Featureful's model")
    print(f"Shared weapons: {len(lists['shared_weapon'])}; server-only units: {len(lists['server'])}; client-only metadata units: {len(lists['client'])}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
