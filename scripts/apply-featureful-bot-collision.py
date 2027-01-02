#!/usr/bin/env python3
"""Inject the server-only Gunmod Bot collision filter into Featureful's native callback."""
from __future__ import annotations
import argparse
import re
from pathlib import Path

DECL = """#ifdef GUNMOD_EXTENSION_BUILD
int GunmodBot_ShouldCollide(edict_t* touched, edict_t* other);
int GunmodZombie_ShouldCollide(edict_t* touched, edict_t* other);
#endif
"""
CALL = """#ifdef GUNMOD_EXTENSION_BUILD
	const int gunmodBotCollision = GunmodBot_ShouldCollide(pentTouched, pentOther);
	if (gunmodBotCollision >= 0)
		return gunmodBotCollision;
	const int gunmodZombieCollision = GunmodZombie_ShouldCollide(pentTouched, pentOther);
	if (gunmodZombieCollision >= 0)
		return gunmodZombieCollision;
#endif
"""

def transform(source: str) -> str:
    if "GunmodBot_ShouldCollide(pentTouched, pentOther)" in source and "GunmodZombie_ShouldCollide(pentTouched, pentOther)" in source:
        return source
    matches = list(re.finditer(r'^\s*#include\s+"cbase\.h"\s*$', source, re.MULTILINE))
    if len(matches) != 1:
        raise SystemExit("cbase.cpp: unique cbase.h include anchor not found")
    match = matches[0]
    source = source[:match.end()] + "\n\n" + DECL.rstrip() + source[match.end():]
    signature = "int ShouldCollide(edict_t *pentTouched, edict_t *pentOther)"
    start = source.find(signature)
    if start < 0:
        raise SystemExit("cbase.cpp: native ShouldCollide callback not found")
    opening = source.find("{", start)
    if opening < 0:
        raise SystemExit("cbase.cpp: ShouldCollide opening brace not found")
    return source[:opening + 1] + "\n" + CALL + source[opening + 1:]

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cbase_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.cbase_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        print("OK: Featureful native ShouldCollide adapter is ready.")
        return 0
    args.cbase_cpp.write_text(updated, encoding="utf-8")
    print("Applied Gunmod Bot filter inside Featureful's existing ShouldCollide callback.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
