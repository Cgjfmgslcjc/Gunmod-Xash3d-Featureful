#!/usr/bin/env python3
"""Hook validated human chat messages into the active Gunmod Co-op transition vote."""
from __future__ import annotations

import argparse
from pathlib import Path

INCLUDE_ANCHOR = '#include "error_collector.h"'
DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
bool GunmodCoop_OnChatMessage(CBasePlayer* player, const char* message);
#endif
"""
HOST_START = "void Host_Say( edict_t *pEntity, int teamonly )"
HOST_END = "/*\n===========\nClientCommand"
HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
    // Chat vote words are parsed after the message has been validated and broadcast.
    GunmodCoop_OnChatMessage(player, p);
#endif
"""


def transform(source: str) -> str:
    if "GunmodCoop_OnChatMessage(player, p);" in source:
        if DECLARATION not in source or HOOK not in source:
            raise SystemExit("Co-op chat vote hook is partially applied or malformed")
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
    return source


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.client_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful Co-op chat vote hook can be applied")
    else:
        args.client_cpp.write_text(updated, encoding="utf-8")
        print("Applied Featureful Co-op chat vote hook")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
