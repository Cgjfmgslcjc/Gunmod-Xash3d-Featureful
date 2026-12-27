#!/usr/bin/env python3
"""Prevent server-owned player entities from borrowing client sound slots."""
from __future__ import annotations

import argparse
from pathlib import Path


def replace_function(source: str, signature: str, replacement: str) -> str:
    start = source.find(signature)
    if start < 0:
        raise SystemExit("soundent.cpp: ClientSoundIndex was not found")
    opening = source.find("{", start)
    if opening < 0:
        raise SystemExit("soundent.cpp: ClientSoundIndex opening brace was not found")

    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[:opening] + replacement + source[index + 1:]

    raise SystemExit("soundent.cpp: ClientSoundIndex closing brace was not found")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("soundent_cpp", type=Path)
    args = parser.parse_args()

    source = args.soundent_cpp.read_text(encoding="utf-8")
    marker = "return clientIndex - 1;"
    if marker in source:
        print("Server Bot sound-slot guard already applied.")
        return 0

    replacement = """{
    // Only real engine clients own reserved player sound slots. A server-owned
    // CBasePlayer Bot must not reset an unrelated dynamic sound-list entry.
    if (!gpGlobals || !pClient)
        return -1;

    const int clientIndex = ENTINDEX(pClient);
    if (clientIndex < 1 || clientIndex > gpGlobals->maxClients)
        return -1;

    return clientIndex - 1;
}"""
    source = replace_function(
        source, "int CSoundEnt::ClientSoundIndex( edict_t *pClient )",
        replacement)
    args.soundent_cpp.write_text(source, encoding="utf-8")
    print("Applied server-owned Bot client-sound-slot guard.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
