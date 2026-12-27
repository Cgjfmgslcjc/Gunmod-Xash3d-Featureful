#!/usr/bin/env python3
"""Skip reserved client sound updates for non-networked CBasePlayer Bots."""
from __future__ import annotations

import argparse
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    args = parser.parse_args()

    source = args.player_cpp.read_text(encoding="utf-8")
    signature = "void CBasePlayer::UpdatePlayerSound( void )"
    start = source.find(signature)
    if start < 0:
        raise SystemExit("player.cpp: UpdatePlayerSound was not found")
    opening = source.find("{", start)
    if opening < 0:
        raise SystemExit("player.cpp: UpdatePlayerSound opening brace was not found")

    guard = "if (!IsNetClient())\n\t\treturn;"
    if guard in source[opening:opening + 160]:
        print("Non-networked player sound guard already applied.")
        return 0

    source = source[:opening + 1] + "\n\t" + guard + source[opening + 1:]
    args.player_cpp.write_text(source, encoding="utf-8")
    print("Applied non-networked CBasePlayer sound-update guard.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
