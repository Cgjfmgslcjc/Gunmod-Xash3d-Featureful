#!/usr/bin/env python3
"""Reset the player-wide weapon attack gate after a level transition."""
from __future__ import annotations

import argparse
from pathlib import Path

REPLACEMENT = """\t// A restored future timestamp can block ItemPostFrame for every weapon.
\t// Always release the player-wide attack gate after a level transition.
\tm_flNextAttack = UTIL_WeaponTimeBase();
"""

def transform(source: str) -> str:
    marker = "int CBasePlayer::Restore( CRestore &restore )"
    start = source.find(marker)
    if start < 0:
        raise SystemExit("CBasePlayer::Restore was not found")
    end = source.find("\nvoid CBasePlayer::", start + len(marker))
    if end < 0:
        end = len(source)
    body = source[start:end]
    assignment = "m_flNextAttack = UTIL_WeaponTimeBase();"
    if body.count(assignment) != 1:
        raise SystemExit(f"expected one m_flNextAttack reset in Restore, found {body.count(assignment)}")
    pos = body.index(assignment)
    if_start = body.rfind("#if CLIENT_WEAPONS", 0, pos)
    if_end_marker = "#endif"
    if_end = body.find(if_end_marker, pos)
    if if_start < 0 or if_end < 0:
        raise SystemExit("expected CLIENT_WEAPONS guard around the Restore attack reset")
    if body[if_start:pos].find("#else") >= 0:
        raise SystemExit("unexpected conditional structure around Restore attack reset")
    if_end += len(if_end_marker)
    body = body[:if_start] + REPLACEMENT.rstrip("\n") + body[if_end:]
    # Reattach restored inventory first, then let Gunmod rebind map-local weapon state.
    renew = "RenewItems();"
    if body.count(renew) != 1:
        raise SystemExit(f"expected one RenewItems() call in Restore, found {body.count(renew)}")
    body = body.replace(renew, renew + "\\n" + "\t// Gunmod repairs restored weapon references only after inventory relinking.\\n\\tGameDLL_ExtensionPlayerRestore(this);", 1)
    source = source.replace('#include "weapon_carry_categories.h"',
        '#include "weapon_carry_categories.h"\\n\\nextern void GameDLL_ExtensionPlayerRestore(CBasePlayer* player);', 1)
    return source[:start] + body + source[end:]

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        print("OK: Featureful player restore accepts Gunmod transition repair hooks")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Applied unconditional level-transition attack-gate reset")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
