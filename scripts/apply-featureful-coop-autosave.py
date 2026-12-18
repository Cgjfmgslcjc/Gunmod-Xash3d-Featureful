#!/usr/bin/env python3
"""Temporarily connect Featureful trigger_autosave to Gunmod Co-op checkpoints."""
from __future__ import annotations
import argparse
from pathlib import Path

INCLUDE_ANCHOR = '#include "graphic_debug.h"\\n'
DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
void GunmodCoop_OnAutosave(CBasePlayer* player);
#endif
"""
SAVE_ANCHOR = 'SERVER_COMMAND( "autosave\\\\n" );'
SAVE_HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
\\tif (g_pGameRules && g_pGameRules->IsCoOp())
\\t\\tGunmodCoop_OnAutosave(static_cast<CBasePlayer*>(pOther));
#endif
\\tSERVER_COMMAND( "autosave\\\\n" );"""

def transform(source: str) -> str:
    if SAVE_HOOK in source and DECLARATION in source:
        return source
    if source.count(INCLUDE_ANCHOR) != 1 or source.count(SAVE_ANCHOR) != 1:
        raise SystemExit("Could not uniquely locate Featureful trigger_autosave hook points")
    source = source.replace(INCLUDE_ANCHOR, INCLUDE_ANCHOR + DECLARATION, 1)
    source = source.replace(SAVE_ANCHOR, SAVE_HOOK, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("triggers_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.triggers_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        if updated != original:
            raise SystemExit("Featureful trigger_autosave is missing the Co-op checkpoint callback")
        print("OK: trigger_autosave Co-op checkpoint callback can be applied")
    else:
        args.triggers_cpp.write_text(updated, encoding="utf-8")
        print("Applied trigger_autosave Co-op checkpoint callback")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
