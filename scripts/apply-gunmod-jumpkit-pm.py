#!/usr/bin/env python3
"""Temporarily wire the shared Jump Kit movement extension into Featureful PM_Move."""
from __future__ import annotations
import argparse
from pathlib import Path

INCLUDE = '#include "pm_shared.h"'
HEADER = '#ifndef CLIENT_DLL\n#include "jumpkit_shared.h"\n#endif'
MOVE_MARKER = '\tPM_PlayerMove( ( server != 0 ) ? true : false );'
PRE_CALL = '#ifndef CLIENT_DLL\n\tGunmodJumpKit_PreMove(pmove);\n#endif'
POST_CALL = '#ifndef CLIENT_DLL\n\tGunmodJumpKit_PostMove(pmove);\n#endif'
SLIDE_DUCK_MARKER = '\t\t\tif( pmove->bInDuck )'
SLIDE_DUCK_INSTANT = SLIDE_DUCK_MARKER + '\n#ifndef CLIENT_DLL\n\t\t\t\tif (pmove->iuser4 & GUNMOD_JUMPKIT_SLIDING)\n\t\t\t\t\tpmove->flDuckTime = 0; // Complete an in-progress duck transition immediately for a slide.\n#endif'

def transform(source: str) -> str:
    if HEADER not in source:
        if source.count(INCLUDE) != 1:
            raise SystemExit("pm_shared.h include anchor missing or ambiguous")
        source = source.replace(INCLUDE, INCLUDE + "\n" + HEADER, 1)

    if PRE_CALL not in source:
        marker = '\tg_ServerMaxSpeed = pmove->maxspeed;'
        if source.count(marker) != 1:
            raise SystemExit("PM_Move pre-hook anchor missing or ambiguous")
        source = source.replace(marker, marker + "\n\n" + PRE_CALL, 1)

    if POST_CALL not in source:
        if source.count(MOVE_MARKER) != 1:
            raise SystemExit("PM_PlayerMove call anchor missing or ambiguous")
        source = source.replace(MOVE_MARKER, MOVE_MARKER + "\n\n" + POST_CALL, 1)

    if SLIDE_DUCK_INSTANT not in source:
        if source.count(SLIDE_DUCK_MARKER) != 1:
            raise SystemExit("PM_Duck slide instant-crouch anchor missing or ambiguous")
        source = source.replace(SLIDE_DUCK_MARKER, SLIDE_DUCK_INSTANT, 1)

    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("pm_shared_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.pm_shared_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful PM_Move accepts the shared Jump Kit hooks")
    else:
        args.pm_shared_cpp.write_text(updated, encoding="utf-8")
        print("Applied shared Jump Kit hooks to PM_Move")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
