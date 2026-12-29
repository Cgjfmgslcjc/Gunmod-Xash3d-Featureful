#!/usr/bin/env python3
"""Hold Co-op map entities until a real player joins, then resume their timers."""
from __future__ import annotations

import argparse
from pathlib import Path

DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
void GunmodCoop_ServerActivate(edict_t* edictList, int edictCount, int clientMax);
void GunmodCoop_ServerDeactivate();
void GunmodCoop_StartFrame();
#endif
"""

def function_bounds(source: str, signature: str) -> tuple[int, int]:
    start = source.find(signature)
    if start < 0:
        raise SystemExit("Could not find " + signature)
    opening = source.find("{", start + len(signature))
    if opening < 0:
        raise SystemExit("Could not find function body for " + signature)

    depth = 0
    index = opening
    state = "code"
    while index < len(source):
        ch = source[index]
        nxt = source[index + 1] if index + 1 < len(source) else ""
        if state == "line_comment":
            if ch == "\n":
                state = "code"
        elif state == "block_comment":
            if ch == "*" and nxt == "/":
                state = "code"
                index += 1
        elif state == "string":
            if ch == "\\":
                index += 1
            elif ch == '"':
                state = "code"
        elif state == "char":
            if ch == "\\":
                index += 1
            elif ch == "'":
                state = "code"
        else:
            if ch == "/" and nxt == "/":
                state = "line_comment"
                index += 1
            elif ch == "/" and nxt == "*":
                state = "block_comment"
                index += 1
            elif ch == '"':
                state = "string"
            elif ch == "'":
                state = "char"
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    return opening, index
        index += 1
    raise SystemExit("Unterminated function body for " + signature)

def insert_function_call(source: str, signature: str, call: str, at_start: bool) -> str:
    if call in source:
        return source
    opening, closing = function_bounds(source, signature)
    if at_start:
        return source[:opening + 1] + "\n#ifdef GUNMOD_EXTENSION_BUILD\n\t" + call + "\n#endif\n" + source[opening + 1:]
    return source[:closing] + "\n#ifdef GUNMOD_EXTENSION_BUILD\n\t" + call + "\n#endif\n" + source[closing:]

def transform(source: str) -> str:
    if "void GunmodCoop_ServerActivate(" not in source:
        anchor = '#include "error_collector.h"'
        if source.count(anchor) != 1:
            raise SystemExit("Could not uniquely locate client.cpp include anchor")
        source = source.replace(anchor, anchor + "\n\n" + DECLARATION.rstrip(), 1)

    source = insert_function_call(
        source,
        "void ServerActivate( edict_t *pEdictList, int edictCount, int clientMax )",
        "GunmodCoop_ServerActivate(pEdictList, edictCount, clientMax);",
        False,
    )
    source = insert_function_call(
        source,
        "void ServerDeactivate()",
        "GunmodCoop_ServerDeactivate();",
        False,
    )
    source = insert_function_call(
        source,
        "void StartFrame()",
        "GunmodCoop_StartFrame();",
        True,
    )
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.client_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Co-op map start gate hooks can be applied")
    else:
        args.client_cpp.write_text(updated, encoding="utf-8")
        print("Applied Co-op map start gate hooks to ServerActivate, ServerDeactivate and StartFrame")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
