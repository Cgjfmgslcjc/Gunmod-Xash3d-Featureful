#!/usr/bin/env python3
"""Fade NPC corpses only in multiplayer; keep single-player Featureful behavior."""
from __future__ import annotations
import argparse
from pathlib import Path

OLD_SHOULD_FADE = """bool CBaseMonster::ShouldFadeOnDeath()
{
\t// if flagged to fade out or I have an owner (I came from a monster spawner)
\tif( ( pev->spawnflags & SF_MONSTER_FADECORPSE ) || !FNullEnt( pev->owner ) )
\t\treturn true;

\treturn false;
}"""
NEW_SHOULD_FADE = """bool CBaseMonster::ShouldFadeOnDeath()
{
\t// Keep Featureful's original corpse policy in single-player.
\t// Only multiplayer modes may fade flagged or owner-spawned corpses.
\tif (!gpGlobals->deathmatch && !gpGlobals->coop)
\t\treturn false;

\t// if flagged to fade out or I have an owner (I came from a monster spawner)
\tif( ( pev->spawnflags & SF_MONSTER_FADECORPSE ) || !FNullEnt( pev->owner ) )
\t\treturn true;

\treturn false;
}"""
OLD_DOOR = """\tif (g_modFeatures.DoorsFadeCorpsesWhenBlocked())
\t{"""
NEW_DOOR = """\tif ((gpGlobals->deathmatch || gpGlobals->coop) && g_modFeatures.DoorsFadeCorpsesWhenBlocked())
\t{"""

def once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label} (expected 1, found {count})")
    return source.replace(old, new, 1)

def transform(source: str) -> str:
    source = once(source, OLD_SHOULD_FADE, NEW_SHOULD_FADE, "ShouldFadeOnDeath")
    source = once(source, OLD_DOOR, NEW_DOOR, "door-blocked corpse fade")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("monsters_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.monsters_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        if NEW_SHOULD_FADE not in updated or NEW_DOOR not in updated:
            raise SystemExit("Multiplayer-only corpse fade patch is incomplete")
        print("OK: corpse fade is multiplayer-only; single-player retains Featureful policy")
    else:
        args.monsters_cpp.write_text(updated, encoding="utf-8")
        print("Enabled multiplayer-only NPC corpse fade; single-player remains Featureful-native")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
