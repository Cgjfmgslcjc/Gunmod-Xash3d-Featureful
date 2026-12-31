#!/usr/bin/env python3
"""Temporarily connect the server-side Gunmod Bot manager to Featureful lifecycle hooks."""
from __future__ import annotations
import argparse
from pathlib import Path

CLIENT_INCLUDE_ANCHOR = '#include "error_collector.h"'
GAME_INCLUDE_ANCHOR = '#include "ai_debug.h"'

CLIENT_DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
namespace GunmodBot {
void GunmodBot_Think();
void GunmodBot_BeginPlayerMove(edict_t* player);
void GunmodBot_EndPlayerMove(edict_t* player);
}
void GunmodCoop_Think();
#endif
"""
GAME_DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
namespace GunmodBot { void GunmodBot_RegisterCommands(); }
void GunmodCoop_RegisterCommands();
#endif
"""

def insert_once(source: str, anchor: str, insertion: str, marker: str, label: str) -> str:
    if marker in source:
        return source
    if source.count(anchor) != 1:
        raise SystemExit(f"{label}: include anchor is not unique")
    return source.replace(anchor, anchor + "\n\n" + insertion.rstrip(), 1)

def hook_function(source: str, signature: str, call: str, label: str) -> str:
    if call in source:
        return source
    start = source.find(signature)
    if start < 0:
        raise SystemExit(f"{label}: function was not found")
    opening = source.find("{", start)
    if opening < 0:
        raise SystemExit(f"{label}: function opening brace was not found")
    depth = 0
    quote = None
    escaped = False
    for index in range(opening, len(source)):
        char = source[index]
        if quote:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == quote:
                quote = None
            continue
        if char in ('"', "'"):
            quote = char
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return source[:index] + "\n#ifdef GUNMOD_EXTENSION_BUILD\n\t" + call + "\n#endif\n" + source[index:]
    raise SystemExit(f"{label}: function closing brace was not found")

def hook_function_at_start(source: str, signature: str, call: str, label: str) -> str:
    if call in source:
        return source
    start = source.find(signature)
    if start < 0:
        raise SystemExit(f"{label}: function was not found")
    opening = source.find("{", start)
    if opening < 0:
        raise SystemExit(f"{label}: function opening brace was not found")
    insertion = "\\n#ifdef GUNMOD_EXTENSION_BUILD\\n\\t" + call + "\\n#endif\\n"
    return source[:opening + 1] + insertion + source[opening + 1:]

def transform_client(source: str) -> str:
    source = insert_once(source, CLIENT_INCLUDE_ANCHOR, CLIENT_DECLARATION,
                         "GunmodBot_Think();", "client.cpp")
    source = hook_function_at_start(source, "void PlayerPreThink( edict_t *pEntity )",
                         "GunmodBot::GunmodBot_BeginPlayerMove(pEntity);", "PlayerPreThink")
    source = hook_function_at_start(source, "void PlayerPostThink( edict_t *pEntity )",
                         "GunmodBot::GunmodBot_EndPlayerMove(pEntity);", "PlayerPostThink")
    return hook_function(source, "void StartFrame()", """GunmodBot::GunmodBot_Think();
#ifdef GUNMOD_EXTENSION_BUILD
	GunmodCoop_Think();
#endif""", "StartFrame")

def transform_game(source: str) -> str:
    source = insert_once(source, GAME_INCLUDE_ANCHOR, GAME_DECLARATION,
                         "GunmodBot_RegisterCommands();", "game.cpp")
    return hook_function(source, "void GameDLLInit()", """GunmodBot::GunmodBot_RegisterCommands();
#ifdef GUNMOD_EXTENSION_BUILD
	GunmodCoop_RegisterCommands();
#endif""", "GameDLLInit")

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("game_cpp", type=Path)
    args = parser.parse_args()
    client = args.client_cpp.read_text(encoding="utf-8")
    game = args.game_cpp.read_text(encoding="utf-8")
    args.client_cpp.write_text(transform_client(client), encoding="utf-8")
    args.game_cpp.write_text(transform_game(game), encoding="utf-8")
    print("Applied temporary server-side Gunmod Bot StartFrame and GameDLLInit hooks.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
