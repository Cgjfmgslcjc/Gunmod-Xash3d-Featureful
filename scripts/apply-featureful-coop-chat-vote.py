#!/usr/bin/env python3
"""Hook validated Co-op chat votes and in-game menu selections into Gunmod."""
from __future__ import annotations

import argparse
from pathlib import Path

INCLUDE_ANCHOR = '#include "error_collector.h"'
DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
bool GunmodCoop_OnChatMessage(CBasePlayer* player, const char* message);
bool GunmodCoop_ClientCommand(CBasePlayer* player, const char* command);
#endif
"""
HOST_START = "void Host_Say( edict_t *pEntity, int teamonly )"
HOST_END = "/*\n===========\nClientCommand"
CHAT_HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
    // Chat vote words are parsed after the message has been validated and broadcast.
    GunmodCoop_OnChatMessage(player, p);
#endif
"""
CLIENT_PLAYER_ANCHOR = "\tCBasePlayer* pPlayer = GetClassPtr( (CBasePlayer *)pev );"
CLIENT_HOOK = """#ifdef GUNMOD_EXTENSION_BUILD
    // Route in-game menu selections and Co-op commands to the server-side extension.
    if (GunmodCoop_ClientCommand(pPlayer, pcmd))
        return;
#endif
"""


def transform(source: str) -> str:
    if DECLARATION not in source:
        if source.count(INCLUDE_ANCHOR) != 1:
            raise SystemExit("Featureful client.cpp include anchor is not unique")
        source = source.replace(INCLUDE_ANCHOR, INCLUDE_ANCHOR + "\n\n" + DECLARATION.rstrip(), 1)

    if "GunmodCoop_OnChatMessage(player, p);" not in source:
        start = source.find(HOST_START)
        end = source.find(HOST_END, start)
        if start < 0 or end < 0:
            raise SystemExit("Could not locate Featureful Host_Say function")
        function = source[start:end]
        close = function.rfind("\n}")
        if close < 0:
            raise SystemExit("Could not locate Host_Say closing brace")
        function = function[:close] + "\n\n" + CHAT_HOOK.rstrip() + function[close:]
        source = source[:start] + function + source[end:]

    if "if (GunmodCoop_ClientCommand(pPlayer, pcmd))" not in source:
        if source.count(CLIENT_PLAYER_ANCHOR) != 1:
            raise SystemExit("Could not uniquely locate Featureful ClientCommand player initialization")
        source = source.replace(CLIENT_PLAYER_ANCHOR, CLIENT_PLAYER_ANCHOR + "\n\n" + CLIENT_HOOK.rstrip(), 1)

    return source


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.client_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Featureful Co-op chat and client-command hooks can be applied")
    else:
        args.client_cpp.write_text(updated, encoding="utf-8")
        print("Applied Featureful Co-op chat and client-command hooks")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
