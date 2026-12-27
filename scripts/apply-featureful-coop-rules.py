#!/usr/bin/env python3
"""Add a Gunmod Co-op-only friendly-fire CVar to Featureful multiplayer rules."""
from __future__ import annotations
import argparse
from pathlib import Path

INCLUDE = '#include "gunmod_rules.h"'
INCLUDE_ANCHOR = '#include\t"trains.h"\n'
OLD = """bool CHalfLifeMultiplay::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker )
{
\tif( pAttacker && PlayerRelationship( pPlayer, pAttacker ) == GR_TEAMMATE )"""
NEW = """bool CHalfLifeMultiplay::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker )
{
#ifdef GUNMOD_EXTENSION_BUILD
\t// Co-op friendly fire is independent from deathmatch/teamplay settings.
\t// Deathmatch has priority if both global mode flags are accidentally set.\n\tif (IsCoOp() && !gpGlobals->deathmatch && pPlayer && pAttacker && pAttacker != pPlayer &&
\t\tpAttacker->IsPlayer() && !GunmodRules_CoopFriendlyFireEnabled())
\t\treturn false;
#endif
\tif( pAttacker && PlayerRelationship( pPlayer, pAttacker ) == GR_TEAMMATE )"""

def transform(source: str) -> str:
    if INCLUDE not in source:
        if source.count(INCLUDE_ANCHOR) != 1:
            raise SystemExit("Could not uniquely locate Featureful multiplayer include block")
        source = source.replace(INCLUDE_ANCHOR, INCLUDE_ANCHOR + INCLUDE + "\n", 1)
    if NEW not in source:
        if source.count(OLD) != 1:
            raise SystemExit("Could not uniquely locate Featureful FPlayerCanTakeDamage")
        source = source.replace(OLD, NEW, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("multiplay_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.multiplay_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Co-op friendly-fire rule can be applied")
    else:
        args.multiplay_cpp.write_text(updated, encoding="utf-8")
        print("Applied Co-op-only friendly-fire rule")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
