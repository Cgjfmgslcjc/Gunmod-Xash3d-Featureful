#!/usr/bin/env python3
"""Temporarily invoke Jump Kit pickup-independent movement state maintenance in PlayerThink."""
from __future__ import annotations
import argparse
from pathlib import Path

def transform(source: str, classname: str) -> str:
    declaration = """#ifdef GUNMOD_EXTENSION_BUILD
void GameDLL_ExtensionPlayerThink(CBasePlayer* player);
#endif
"""
    marker = f"void {classname}::PlayerThink( CBasePlayer *pPlayer )"
    call = """#ifdef GUNMOD_EXTENSION_BUILD
    GameDLL_ExtensionPlayerThink(pPlayer);
#endif
"""
    if "GameDLL_ExtensionPlayerThink(pPlayer);" in source:
        return source
    if source.count(marker) != 1:
        raise SystemExit(f"{classname}::PlayerThink anchor missing or ambiguous")
    if declaration.strip() not in source:
        include_anchor = '#include "gamerules.h"'
        if source.count(include_anchor) != 1:
            raise SystemExit(f"{classname}: gamerules.h include anchor missing or ambiguous")
        source = source.replace(include_anchor, include_anchor + "\n\n" + declaration, 1)
    start = source.index(marker)
    brace = source.index("{", start + len(marker))
    depth = 0
    end = -1
    for index in range(brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                end = index
                break
    if end < 0:
        raise SystemExit(f"{classname}::PlayerThink body is unbalanced")
    source = source[:end] + call + source[end:]
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("gamerules_cpp", type=Path)
    parser.add_argument("--class", dest="classname", required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.gamerules_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original, args.classname)
    if args.check:
        print(f"OK: {args.classname}::PlayerThink accepts the Jump Kit callback")
    else:
        args.gamerules_cpp.write_text(updated, encoding="utf-8")
        print(f"Applied Jump Kit PlayerThink callback to {args.classname}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
