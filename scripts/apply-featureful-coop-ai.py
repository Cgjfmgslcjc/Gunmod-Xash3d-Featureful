#!/usr/bin/env python3
"""Temporarily apply Gunmod's Co-op no-angry rule to Featureful talk monsters."""
from __future__ import annotations
import argparse
from pathlib import Path

INCLUDE_ANCHOR = '#include\t"string_utils.h"\n'
INCLUDE_ADD = '#include "gunmod_rules.h"\n#include "multiplayer_modes.h"\n'
FUNCTION_START = 'void CTalkMonster::ReactToPlayerHit('
FUNCTION_END = '\nvoid CTalkMonster::TalkMonsterInit()'
REMEMBER = 'Remember( bits_MEMORY_PROVOKED );'
REPLACEMENT = 'if (!GunmodModes_CoopEnabled() || !GunmodRules_CoopNoAngryEnabled())\n\t\t\tRemember( bits_MEMORY_PROVOKED );'

def transform(source: str) -> str:
    if INCLUDE_ADD not in source:
        if source.count(INCLUDE_ANCHOR) != 1:
            raise SystemExit("Could not locate Featureful talkmonster include block")
        source = source.replace(INCLUDE_ANCHOR, INCLUDE_ANCHOR + INCLUDE_ADD, 1)

    start = source.find(FUNCTION_START)
    end = source.find(FUNCTION_END, start)
    if start < 0 or end < 0:
        raise SystemExit("Could not locate Featureful ReactToPlayerHit function")
    function = source[start:end]
    if REPLACEMENT not in function:
        if function.count(REMEMBER) != 2:
            raise SystemExit("Expected exactly two player-hit provocation points")
        function = function.replace(REMEMBER, REPLACEMENT)
        source = source[:start] + function + source[end:]
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("talkmonster_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.talkmonster_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful talk-monster no-angry hook can be applied")
    else:
        args.talkmonster_cpp.write_text(updated, encoding="utf-8")
        print("Applied server-side Co-op NPC no-angry rule")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
