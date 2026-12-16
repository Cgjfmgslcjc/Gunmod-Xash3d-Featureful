#!/usr/bin/env python3
"""Temporarily register Gunmod-only weapon IDs in Featureful's native registry.

The build script backs up game.cpp, applies this adapter for compilation, then
restores the pinned upstream file. This makes impulse 101 use Featureful's
normal AccessWeaponInfo/IsWeaponEnabled/GiveNamedItem path.
"""
from __future__ import annotations

import argparse
from pathlib import Path

INCLUDE_ANCHOR = '#include "weapon_ids.h"\n'
INCLUDE_ADD = '#include "gunmod_weapon_ids.h"\n#include "gunmod_rules.h"\n'
NAME_ANCHOR = '\t\tWeaponNameAndId("grenadelauncher", WEAPON_GRENADE_LAUNCHER),\n'
NAME_ADD = (
    '\t\tWeaponNameAndId("gravgun", WEAPON_GRAVGUN),\n'
    '\t\tWeaponNameAndId("ar2", WEAPON_AR2),\n'
    '\t\tWeaponNameAndId("big_cock", WEAPON_BIG_COCK),\n'
    '\t\tWeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON),\n'
    '\t\tWeaponNameAndId("portalgun", WEAPON_PORTALGUN),\n'
    '\t\tWeaponNameAndId("pistol3", WEAPON_PISTOL3),\n'
    '\t\tWeaponNameAndId("smg3", WEAPON_SMG3),\n'
    '\t\tWeaponNameAndId("rifle3", WEAPON_RIFLE3),\n'
    '\t\tWeaponNameAndId("shotgun3", WEAPON_SHOTGUN3),\n'
    '\t\tWeaponNameAndId("sniperrifle3", WEAPON_SNIPERRIFLE3),\n'
)
DEFAULT_ANCHOR = '\tweapons[WEAPON_SNARK] = true;\n'
DEFAULT_ADD = (
    '\t// Gunmod-only weapons use extension IDs outside Featureful native slots.\n'
    '\tweapons[WEAPON_GRAVGUN] = true;\n'
    '\tweapons[WEAPON_AR2] = true;\n'
    '\tweapons[WEAPON_BIG_COCK] = true;\n'
    '\tweapons[WEAPON_GATEOFBABYLON] = true;\n'
    '\tweapons[WEAPON_PORTALGUN] = true;\n'
    '\tweapons[WEAPON_PISTOL3] = false;\n'
    '\tweapons[WEAPON_SMG3] = false;\n'
    '\tweapons[WEAPON_RIFLE3] = false;\n'
    '\tweapons[WEAPON_SHOTGUN3] = false;\n'
    '\tweapons[WEAPON_SNIPERRIFLE3] = false;\n'
    '\t// Keep Featureful generic tool weapon registered for its HUD entry.\n'
    '\tweapons[WEAPON_TOOL] = true;\n'
)
CVAR_ANCHOR = '\tCVAR_REGISTER( &allow_spectators );\n'
CVAR_ADD = '\tGunmodRules_RegisterCVars();\n'
ENABLED_OLD = """bool ModFeatures::IsWeaponEnabled(int weaponId) const
{
\treturn weapons[weaponId];
}"""
ENABLED_NEW = """bool ModFeatures::IsWeaponEnabled(int weaponId) const
{
\tif (!GunmodRules_CustomWeaponsEnabled())
\t{
\t\tswitch (weaponId)
\t\t{
\t\tcase WEAPON_GRAVGUN:
\t\tcase WEAPON_AR2:
\t\tcase WEAPON_BIG_COCK:
\t\tcase WEAPON_GATEOFBABYLON:
\t\tcase WEAPON_PORTALGUN:
\t\tcase WEAPON_PISTOL3:
\t\tcase WEAPON_SMG3:
\t\tcase WEAPON_RIFLE3:
\t\tcase WEAPON_SHOTGUN3:
\t\tcase WEAPON_SNIPERRIFLE3:
\t\t\treturn false;
\t\t}
\t}
\treturn weapons[weaponId];
}"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    if new.strip() and new in source:
        return source
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected exactly one anchor, found {count}")
    return source.replace(old, new, 1)

def transform(source: str) -> str:
    source = replace_once(source, INCLUDE_ANCHOR, INCLUDE_ANCHOR + INCLUDE_ADD,
                          "Gunmod weapon ID include")
    source = replace_once(source, NAME_ANCHOR, NAME_ANCHOR + NAME_ADD,
                          "Gunmod weapon-name mapping")
    source = replace_once(source, DEFAULT_ANCHOR, DEFAULT_ANCHOR + DEFAULT_ADD,
                          "Gunmod default weapon enablement")
    source = replace_once(source, CVAR_ANCHOR, CVAR_ANCHOR + CVAR_ADD,
                          "Gunmod CVar registration")
    source = replace_once(source, ENABLED_OLD, ENABLED_NEW,
                          "Gunmod weapon availability gate")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("game_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.game_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful game.cpp accepts the Gunmod weapon-registry adapter")
    else:
        args.game_cpp.write_text(updated, encoding="utf-8")
        print("Applied Gunmod weapon registry: gravgun, ar2, big_cock, gateofbabylon, portalgun, pistol3, smg3, rifle3, shotgun3, sniperrifle3")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
