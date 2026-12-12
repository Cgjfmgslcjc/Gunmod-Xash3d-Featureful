#!/usr/bin/env python3
"""Validate Gunmod client/server translation-unit ownership."""
from __future__ import annotations
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "cmake" / "GunmodProjectInclude.cmake"
GUNMOD = ROOT / "port" / "gunmod"

EXPECTED = {
    "server": {
        "ar2.cpp", "big_cock.cpp", "gunmod_rules.cpp", "prop.cpp",
        "gravgun.cpp", "ar2ball.cpp", "ar2_ammo.cpp", "ar2_server.cpp",
        "big_cock_ammo.cpp", "flying_crowbar.cpp", "bottle.cpp", "gmgrenade.cpp",
    },
    "client": {"gunmod_client_weapons.cpp"},
}

def source_list(text: str, name: str) -> set[str]:
    marker = f"set(_gunmod_{name}_sources"
    start = text.find(marker)
    if start < 0:
        raise RuntimeError(f"missing CMake source list: {name}")
    opening = text.find("(", start)
    closing = text.find(")", opening + 1)
    if opening < 0 or closing < 0:
        raise RuntimeError(f"malformed CMake source list: {name}")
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
        directive = stripped[1:].strip().split(None, 1)[0] if stripped[1:].strip() else ""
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
    lists = {name: source_list(text, name) for name in EXPECTED}
    failures: list[str] = []
    for name, expected in EXPECTED.items():
        actual = lists[name]
        if actual != expected:
            failures.append(f"{name} source ownership mismatch; missing={sorted(expected-actual)}, unexpected={sorted(actual-expected)}")
        for source in actual:
            if not (GUNMOD / source).is_file():
                failures.append(f"{name} source does not exist: {source}")
    all_sources = [source for values in lists.values() for source in values]
    if len(all_sources) != len(set(all_sources)):
        failures.append("a translation unit is assigned to more than one build class")
    for name in ("ar2_ammo.cpp", "ar2_server.cpp", "big_cock_ammo.cpp"):
        source = (GUNMOD / name).read_text(encoding="utf-8")
        if "#ifndef CLIENT_DLL" not in source or "#error" not in source:
            failures.append(f"{name} lacks a compile-time server-only guard")
    for name in ("ar2.cpp", "ar2_server.cpp", "ar2_ammo.cpp", "ar2ball.cpp",
                 "big_cock.cpp", "big_cock_ammo.cpp", "gunmod_client_weapons.cpp"):
        failures.extend(check_preprocessor_balance(GUNMOD / name))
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
        "weapons[WEAPON_GRAVGUN] = true;",
        "weapons[WEAPON_AR2] = true;",
        "weapons[WEAPON_BIG_COCK] = true;",
        "GunmodRules_RegisterCVars();",
        "GunmodRules_CustomWeaponsEnabled()",
    ):
        if token not in registry:
            failures.append(f"Featureful native weapon-registry adapter is missing: {token}")
    ar2 = (GUNMOD / "ar2.cpp").read_text(encoding="utf-8")
    if '#include "ar2_server.h"' not in ar2:
        failures.append("shared ar2.cpp does not use isolated AR2 server service API")
    # Keep the AR2 implementation contract visible to CI: the weapon must be
    # shared, while the energy sphere, ammo pickups and spawn services remain
    # server-owned. These checks are structural, not runtime claims.
    if "ar2.cpp" not in lists["server"] or "ar2.cpp" in lists["client"]:
        failures.append("AR2 weapon implementation must be server-only")
    if "big_cock.cpp" not in lists["server"] or "big_cock.cpp" in lists["client"]:
        failures.append("Big Cock weapon implementation must be server-only")
    if "ar2ball.cpp" not in lists["server"] or "ar2ball.cpp" in lists["client"]:
        failures.append("AR2 energy-ball implementation must be server-only")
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
        '"models/ar2grenade.mdl"',
        '"models/w_ar2.mdl"',
        '"models/v_ar2.mdl"',
        '"models/p_ar2.mdl"',
        '"sprites/weapon_ar2.txt"',
        '"sound/ar2/ar2explosion.wav"',
        '"sound/ar2/ar2launch1.wav"',
    ):
        if token not in packager:
            failures.append(f"AR2 resource packaging requirement is missing: {token}")
    client = (GUNMOD / "gunmod_client_weapons.cpp").read_text(encoding="utf-8")
    for token in (
        "LINK_WEAPON_TO_CLASS(weapon_gravgun, CGravGunClient)",
        "LINK_WEAPON_TO_CLASS(weapon_ar2, CAR2Client)",
        "LINK_WEAPON_TO_CLASS(weapon_big_cock, CBigCockClient)",
        "GetDefaultParameters() const override",
        "bool UseDecrement() override",
    ):
        if token not in client:
            failures.append(f"client metadata mirror is missing: {token}")
    if "if(NOT TARGET server)" not in text or "if(NOT TARGET client)" not in text:
        failures.append("CMake does not fail when required targets are absent")
    if failures:
        for failure in failures:
            print("FAIL:", failure, file=sys.stderr)
        return 1
    print("OK: Gunmod server gameplay and client metadata source ownership is consistent")
    print(f"Server-only units: {len(lists['server'])}; client metadata mirrors: {len(lists['client'])}")
    print("OK: custom attack/projectile implementations are excluded from client.dll")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
