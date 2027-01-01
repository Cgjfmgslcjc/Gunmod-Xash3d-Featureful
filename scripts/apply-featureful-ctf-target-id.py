#!/usr/bin/env python3
"""Enable Featureful's ally target-identification HUD for team-based modes."""
from __future__ import annotations

import argparse
from pathlib import Path

OLD = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp()))"
NEW = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp() || g_pGameRules->IsTeamplay()))"


def transform(source: str) -> str:
    if NEW in source:
        return source
    count = source.count(OLD)
    if count != 1:
        raise SystemExit(
            "Could not uniquely locate Featureful's monster/ally target HUD mode gate "
            f"(expected 1, found {count})"
        )
    return source.replace(OLD, NEW, 1)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        if NEW not in updated:
            raise SystemExit("CTF ally target-identification HUD patch is missing")
        print("OK: teamplay modes use Featureful ally target-identification HUD")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Enabled ally target-identification HUD for teamplay modes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
