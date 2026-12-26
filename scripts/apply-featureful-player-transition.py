#!/usr/bin/env python3
"""Repair Featureful player weapon state after inventory relinking on map transitions."""
from __future__ import annotations

import argparse
from pathlib import Path

RESET = """\t// A restored future timestamp can block ItemPostFrame for every weapon.
\t// Always release the player-wide attack gate after a level transition.
\tm_flNextAttack = UTIL_WeaponTimeBase();
"""
PRETHINK_DECL = """#ifdef GUNMOD_EXTENSION_BUILD
extern void GunmodCoop_KeepTransitionObserverOrigins();
#endif"""
PRETHINK_CALL = """#ifdef GUNMOD_EXTENSION_BUILD
\t\tGunmodCoop_KeepTransitionObserverOrigins();
#endif"""

CALLBACK = "\t// Rebind Gunmod weapon state after Featureful has relinked the inventory.\n\tGameDLL_ExtensionPlayerRestore(this);"

def transform(source: str) -> str:
    # Observer_FindNextPlayer moves the observer edict to the watched player.
    # Co-op transition observers must keep their own visible model at the
    # original trigger position, so restore it immediately after observer input.
    if PRETHINK_DECL not in source:
        include = '#include "weapon_carry_categories.h"'
        if source.count(include) != 1:
            raise SystemExit("player.cpp include anchor missing for Co-op observer hook")
        source = source.replace(include, include + "\n\n" + PRETHINK_DECL, 1)

    prethink = "void CBasePlayer::PreThink()"
    start = source.find(prethink)
    if start < 0:
        prethink = "void CBasePlayer::PreThink( void )"
        start = source.find(prethink)
    if start < 0:
        raise SystemExit("CBasePlayer::PreThink was not found")
    end = source.find("\nvoid CBasePlayer::", start + len(prethink))
    if end < 0:
        end = len(source)
    body = source[start:end]
    observerCheck = "\t\tObserver_CheckProperties();"
    if PRETHINK_CALL not in body:
        if body.count(observerCheck) != 1:
            raise SystemExit("Observer_CheckProperties hook anchor missing or ambiguous")
        body = body.replace(observerCheck, observerCheck + "\n" + PRETHINK_CALL, 1)
        source = source[:start] + body + source[end:]

    include = '#include "weapon_carry_categories.h"'
    declaration = "extern void GameDLL_ExtensionPlayerRestore(CBasePlayer* player);"
    if declaration not in source:
        if source.count(include) != 1:
            raise SystemExit("player.cpp include anchor missing")
        source = source.replace(include, include + "\n\n" + declaration, 1)

    marker = "int CBasePlayer::Restore( CRestore &restore )"
    start = source.find(marker)
    if start < 0:
        raise SystemExit("CBasePlayer::Restore was not found")
    end = source.find("\nvoid CBasePlayer::", start + len(marker))
    if end < 0:
        end = len(source)
    body = source[start:end]

    assignment = "m_flNextAttack = UTIL_WeaponTimeBase();"
    if "Always release the player-wide attack gate after a level transition." not in body:
        if body.count(assignment) != 1:
            raise SystemExit(f"expected one m_flNextAttack reset in Restore, found {body.count(assignment)}")
        pos = body.index(assignment)
        if_start = body.rfind("#if CLIENT_WEAPONS", 0, pos)
        if_end = body.find("#endif", pos)
        if if_start < 0 or if_end < 0 or "#else" in body[if_start:pos]:
            raise SystemExit("unexpected CLIENT_WEAPONS guard around Restore attack reset")
        if_end += len("#endif")
        body = body[:if_start] + RESET.rstrip("\n") + body[if_end:]

    renew = "RenewItems();"
    if CALLBACK not in body:
        if body.count(renew) != 1:
            raise SystemExit(f"expected one RenewItems() call in Restore, found {body.count(renew)}")
        body = body.replace(renew, renew + "\n" + CALLBACK, 1)

    return source[:start] + body + source[end:]

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        print("OK: Featureful player restore accepts Gunmod transition repair hooks")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Applied player attack-gate and post-inventory transition repair")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
