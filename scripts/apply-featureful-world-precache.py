#!/usr/bin/env python3
"""Apply and verify a per-worldspawn Gunmod weapon precache hook to pinned Featureful."""
from __future__ import annotations

import argparse
from pathlib import Path

DECL_ANCHOR = 'extern void W_Precache( CBaseEntity* pWorld );\\n'
DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
bool GunmodRules_PrecacheWeapons();
#endif
"""
CALL_ANCHOR = '\\tW_Precache(this);\\t\\t\\t\\t// get weapon precaches\\n'
HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
\\t// W_Precache rebuilds Featureful's weapon table for every worldspawn.
\\t// Restore Gunmod-only weapon metadata without granting weapons or ammo.
\\tif (!GunmodRules_PrecacheWeapons())
\\t\\tALERT(at_error, "Gunmod: one or more extension weapons failed map initialization\\\\n");
#endif
"""

def transform(source: str) -> str:
    if "GunmodRules_PrecacheWeapons" in source:
        if HOOK in source and source.count(CALL_ANCHOR) == 1 and source.count(DECLARATION) == 1:
            return source
        raise SystemExit("Gunmod map-precache hook is partially applied or malformed")
    if source.count(DECL_ANCHOR) != 1:
        raise SystemExit(f"expected exactly one W_Precache declaration, found {source.count(DECL_ANCHOR)}")
    if source.count(CALL_ANCHOR) != 1:
        raise SystemExit(f"expected exactly one world W_Precache call, found {source.count(CALL_ANCHOR)}")
    source = source.replace(DECL_ANCHOR, DECL_ANCHOR + DECLARATION, 1)
    source = source.replace(CALL_ANCHOR, CALL_ANCHOR + HOOK, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("world_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.world_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        if updated != original:
            raise SystemExit("Featureful world.cpp is missing the per-map Gunmod weapon initialization hook")
        print("OK: per-map Gunmod weapon initialization runs after Featureful W_Precache")
    else:
        args.world_cpp.write_text(updated, encoding="utf-8")
        print("Applied per-map Gunmod weapon initialization hook")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
