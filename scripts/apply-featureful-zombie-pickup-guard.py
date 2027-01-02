#!/usr/bin/env python3
"""Reject zombie weapon pickups at the final player-inventory insertion point."""
from __future__ import annotations

import argparse
from pathlib import Path

DECL = """#ifdef GUNMOD_EXTENSION_BUILD
extern bool GunmodZombie_IsActive();
extern bool GunmodZombie_IsPlayerZombie(CBasePlayer* player);
#endif"""

HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
	// GameRules::CanHavePlayerItem covers normal touch pickups. Guard the
	// inventory insertion point as well so custom weapons and scripted pickup
	// paths cannot bypass the Infection role restriction.
	if (GunmodZombie_IsActive() && GunmodZombie_IsPlayerZombie(this) &&
		(!pItem || !pItem->pszName() ||
		 stricmp(pItem->pszName(), "weapon_crowbar") != 0))
		return DID_NOT_GET_ITEM;
#endif"""

def transform(source: str) -> str:
    include = '#include "weapon_carry_categories.h"'
    if DECL not in source:
        if source.count(include) != 1:
            raise SystemExit("player.cpp include anchor missing for zombie pickup guard")
        source = source.replace(include, include + "\n\n" + DECL, 1)

    signature = "int CBasePlayer::AddPlayerItem( CBasePlayerWeapon *pItem )\n{"
    if HOOK in source:
        return source
    if source.count(signature) != 1:
        raise SystemExit("Could not uniquely locate CBasePlayer::AddPlayerItem")
    source = source.replace(signature, signature + "\n" + HOOK, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        required = (DECL, HOOK, "GunmodZombie_IsPlayerZombie(this)",
                    'stricmp(pItem->pszName(), "weapon_crowbar")')
        if not all(token in updated for token in required):
            raise SystemExit("Zombie weapon pickup guard is incomplete")
        print("OK: zombie weapons are restricted at inventory insertion")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Applied zombie-only crowbar inventory guard")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
