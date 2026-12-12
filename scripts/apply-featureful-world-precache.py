#!/usr/bin/env python3
"""Apply a per-worldspawn Gunmod weapon precache hook to pinned Featureful."""
from __future__ import annotations
import sys
from pathlib import Path

if len(sys.argv) != 2:
    raise SystemExit("usage: apply-featureful-world-precache.py <Featureful>/dlls/world.cpp")

path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8")
decl_anchor = 'extern void W_Precache( CBaseEntity* pWorld );\n'
declaration = """#ifdef GUNMOD_EXTENSION_BUILD
bool GunmodRules_PrecacheWeapons();
#endif
"""
call_anchor = '\tW_Precache(this);\t\t\t\t// get weapon precaches\n'
call = """#ifdef GUNMOD_EXTENSION_BUILD
\t// Rebuild Gunmod-only ItemInfo entries after Featureful clears the table
\t// for each map. This does not grant weapons or alter player ammo.
\tGunmodRules_PrecacheWeapons();
#endif
"""
if "GunmodRules_PrecacheWeapons" in source and call.strip() in source:
    print("Per-map Gunmod weapon precache hook already applied")
else:
    if "GunmodRules_PrecacheWeapons" in source or source.count(decl_anchor) != 1 or source.count(call_anchor) != 1:
        raise SystemExit("Could not uniquely apply per-map Gunmod weapon precache hook")
    source = source.replace(decl_anchor, decl_anchor + declaration, 1)
    source = source.replace(call_anchor, call_anchor + call_anchor, 1)
    path.write_text(source, encoding="utf-8")
    print("Applied per-map Gunmod weapon precache hook")
