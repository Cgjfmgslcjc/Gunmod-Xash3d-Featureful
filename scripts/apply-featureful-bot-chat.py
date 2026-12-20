#!/usr/bin/env python3
"""Temporarily hook validated human chat into Gunmod's server-only bot replies."""
from __future__ import annotations
import argparse
from pathlib import Path

INCLUDE_ANCHOR = '#include "error_collector.h"'
DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
namespace GunmodBot { void GunmodBotChat_OnPlayerMessage(::edict_s* sender, const char* message, int teamOnly); void GunmodBotChat_OnPlayerJoin(::edict_s* player); void GunmodBotChat_Think(); }
#endif
"""
HOST_START = "void Host_Say( edict_t *pEntity, int teamonly )"
HOST_END = "/*\n===========\nClientCommand"
HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
\t// Only validated human chat can trigger bot replies.
\tGunmodBot::GunmodBotChat_OnPlayerMessage(pEntity, p, teamonly);
#endif
"""

def transform(source: str) -> str:
    if "GunmodBotChat_OnPlayerMessage(pEntity, p, teamonly);" in source:
        if DECLARATION not in source or HOOK not in source or "GunmodBotChat_OnPlayerJoin(pEntity);" not in source:
            raise SystemExit("Bot chat hooks are partially applied or malformed")
        return source

    if source.count(INCLUDE_ANCHOR) != 1:
        raise SystemExit("Featureful client.cpp include anchor is not unique")
    source = source.replace(INCLUDE_ANCHOR, INCLUDE_ANCHOR + "\n\n" + DECLARATION.rstrip(), 1)

    start = source.find(HOST_START)
    end = source.find(HOST_END, start)
    if start < 0 or end < 0:
        raise SystemExit("Could not locate Featureful Host_Say function")
    function = source[start:end]
    close = function.rfind("\n}")
    if close < 0:
        raise SystemExit("Could not locate Host_Say closing brace")
    function = function[:close] + "\n\n" + HOOK.rstrip() + function[close:]
    source = source[:start] + function + source[end:]

    # A real player is greeted immediately after the server has spawned them.
    spawn_anchor = "\\tpPlayer->Spawn();"
    if source.count(spawn_anchor) != 1:
        raise SystemExit("Could not locate unique ClientPutInServer spawn point")
    join_hook = """\\n#ifdef GUNMOD_EXTENSION_BUILD
    // Greet newly spawned human players; fake clients are filtered by the handler.
    GunmodBot::GunmodBotChat_OnPlayerJoin(pEntity);
#endif"""
    source = source.replace(spawn_anchor, spawn_anchor + join_hook, 1)

    start_frame = source.find("void StartFrame()")
    if start_frame < 0:
        raise SystemExit("Could not locate Featureful StartFrame")
    frame_end = source.find("\n}", start_frame)
    if frame_end < 0:
        raise SystemExit("Could not locate StartFrame closing brace")
    frame_hook = """#ifdef GUNMOD_EXTENSION_BUILD
    // Run the server-side social chatter scheduler once per server frame.
    GunmodBot::GunmodBotChat_Think();
#endif
"""
    if "GunmodBotChat_Think();" not in source[start_frame:frame_end]:
        source = source[:frame_end] + "\n" + frame_hook.rstrip() + source[frame_end:]
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.client_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful Host_Say bot chat hook can be applied")
    else:
        args.client_cpp.write_text(updated, encoding="utf-8")
        print("Applied server-side Host_Say bot chat hook")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
