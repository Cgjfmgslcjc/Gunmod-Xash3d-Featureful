#!/usr/bin/env python3
"""Preserve Xash3D fake-client identity when Featureful respawns a player."""
from __future__ import annotations
import argparse
from pathlib import Path

OLD = "\tpev->flags &= FL_PROXY;\t// keep proxy flag sey by engine"
NEW = """#ifdef GUNMOD_EXTENSION_BUILD
\t// Featureful normally clears every flag except FL_PROXY on spawn. That
\t// also clears FL_FAKECLIENT, causing Cbot to lose its registry entry and
\t// the quota manager to create a duplicate bot after the original respawns.
\tpev->flags &= (FL_PROXY | FL_FAKECLIENT);
#else
\tpev->flags &= FL_PROXY;\t// keep proxy flag sey by engine
#endif"""

def transform(source: str) -> str:
    if NEW in source:
        return source
    if source.count(OLD) != 1:
        raise SystemExit("Could not uniquely locate the server player spawn flag reset")
    return source.replace(OLD, NEW, 1)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Cbot fake-client identity will survive Featureful player respawn")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Preserved FL_FAKECLIENT across Featureful player respawn")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
