#!/usr/bin/env python3
"""Temporarily add server-authoritative Co-op Semiclip to Featureful CBaseEntity."""
from __future__ import annotations
import argparse
from pathlib import Path

OLD = """virtual bool ShouldCollide(CBaseEntity* pOther) {
\t\tif (IsTinyCreature())
\t\t\treturn pOther->ShouldCollideWithTinyCreatures();
\t\treturn true;
\t}"""
NEW = """virtual bool ShouldCollide(CBaseEntity* pOther) {
#ifndef CLIENT_DLL
		if (pOther && gpGlobals->coop) {
			if (IsPlayer() && pOther->IsPlayer() && GunmodRules_CoopPlayerNoCollisionEnabled())
				return false;
			if (GunmodCoop_IsSpawnCollisionProtected(this) ||
				GunmodCoop_IsSpawnCollisionProtected(pOther)) {
				// Keep collision with world geometry, doors and other BSP brushes.
				if (!IsBSPModel() && !pOther->IsBSPModel() &&
					pev->solid != SOLID_TRIGGER && pOther->pev->solid != SOLID_TRIGGER)
					return false;
			}
			if (IsPlayer() && pOther->IsPlayer() && GunmodRules_SemClipEnabled())
				return false;
		}
#endif
		if (IsTinyCreature())
			return pOther->ShouldCollideWithTinyCreatures();
		return true;
	}"""
DECL = "bool GunmodRules_SemClipEnabled();"
COOP_PLAYER_DECL = "bool GunmodRules_CoopPlayerNoCollisionEnabled();"
COOP_DECL = "class CBaseEntity;\nbool GunmodCoop_IsSpawnCollisionProtected(CBaseEntity* entity);"

def transform(source: str) -> str:
    if NEW not in source:
        if source.count(OLD) != 1:
            raise SystemExit("Could not uniquely locate Featureful ShouldCollide implementation")
        source = source.replace(OLD, NEW, 1)
    if DECL not in source or COOP_DECL not in source or COOP_PLAYER_DECL not in source:
        anchor = '#include "extdll.h"'
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate CBaseEntity header declaration anchor")
        declarations = "\n\n#ifndef CLIENT_DLL\n" + DECL + "\n" + COOP_DECL + "\n" + COOP_PLAYER_DECL + "\n#endif"
        if DECL not in source:
            source = source.replace(anchor, anchor + declarations, 1)
        else:
            if COOP_DECL not in source:
                source = source.replace(DECL, DECL + "\n" + COOP_DECL, 1)
            if COOP_PLAYER_DECL not in source:
                source = source.replace(DECL, DECL + "\n" + COOP_PLAYER_DECL, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cbase_h", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.cbase_h.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful server-side Semiclip hook can be applied")
    else:
        args.cbase_h.write_text(updated, encoding="utf-8")
        print("Applied server-only Co-op Semiclip collision rule")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
