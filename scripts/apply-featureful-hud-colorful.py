#!/usr/bin/env python3
"""Inject the server-authoritative Gunmod HUD color update into Featureful."""
from __future__ import annotations

import argparse
from pathlib import Path

INCLUDE = '#include "weapon_carry_categories.h"'
DECLARATION = """#if defined(GUNMOD_EXTENSION_BUILD) && !defined(CLIENT_DLL)
void GunmodHudColor_Update(CBasePlayer* player);
#endif
"""
PRETHINK = "void CBasePlayer::PreThink()"
HOOK = """#if defined(GUNMOD_EXTENSION_BUILD) && !defined(CLIENT_DLL)
	// The server owns the HUD color phase and synchronizes it through PlTemplate.
	GunmodHudColor_Update(this);
#endif
"""

def transform(source: str) -> str:
    if "GunmodHudColor_Update(this);" in source:
        if DECLARATION not in source or HOOK not in source:
            raise SystemExit("HUD color hook is partially applied or malformed")
        return source

    if source.count(INCLUDE) != 1:
        raise SystemExit("player.cpp weapon_carry_categories.h include anchor is not unique")
    source = source.replace(INCLUDE, INCLUDE + "\n\n" + DECLARATION.rstrip(), 1)

    start = source.find(PRETHINK)
    if start < 0:
        raise SystemExit("CBasePlayer::PreThink() was not found")
    end = source.find("\nvoid CBasePlayer::", start + len(PRETHINK))
    if end < 0:
        end = len(source)
    body = source[start:end]
    anchor = "\tSetMovementMode();"
    if body.count(anchor) != 1:
        raise SystemExit("CBasePlayer::PreThink() SetMovementMode anchor is not unique")
    body = body.replace(anchor, anchor + "\n\n" + HOOK.rstrip(), 1)
    return source[:start] + body + source[end:]

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        if updated != original:
            raise SystemExit("Featureful player.cpp is missing the server-authoritative HUD color hook")
        print("OK: server HUD color update hook is present")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Applied server-authoritative HUD color update hook")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
