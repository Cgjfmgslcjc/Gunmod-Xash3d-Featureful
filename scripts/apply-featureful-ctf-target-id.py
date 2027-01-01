#!/usr/bin/env python3
"""Show player target identity in all multiplayer modes and teammate vitals."""
from __future__ import annotations

import argparse
from pathlib import Path

OLD_GATE = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp()))"
NEW_GATE = "if (pEntity && (isSingleplayer || pEntity->IsPlayer() || g_pGameRules->IsCoOp() || g_pGameRules->IsTeamplay()))"
OLD_VALID = "validInfoTarget = allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive();"
NEW_VALID = "validInfoTarget = pEntity->IsPlayer() || (allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive());"
OLD_SHOW = """showMonsterInfo = isFriendPlayer || (allowMonsterInfoValue == 1 && !isPlayer) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 2 && isFriendMonster) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 3 && isFriendMonster && m_pActiveItem != 0 && m_pActiveItem->WeaponId() == WEAPON_MEDKIT);"""
NEW_SHOW = """showMonsterInfo = isFriendPlayer ||
\t\t\t\t\t\t\t  (isPlayer && g_pGameRules->IsDeathmatch() && !g_pGameRules->IsTeamplay()) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 1 && !isPlayer) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 2 && isFriendMonster) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 3 && isFriendMonster && m_pActiveItem != 0 && m_pActiveItem->WeaponId() == WEAPON_MEDKIT);"""
OLD_NAME = "if (isFriendPlayer) {"
NEW_NAME = "if (isPlayer) {"


def replace_once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label} (expected 1, found {count})")
    return source.replace(old, new, 1)


def transform(source: str) -> str:
    source = replace_once(source, OLD_GATE, NEW_GATE, "target HUD mode gate")
    source = replace_once(source, OLD_VALID, NEW_VALID, "player target validity")
    source = replace_once(source, OLD_SHOW, NEW_SHOW, "player target visibility")
    source = replace_once(source, OLD_NAME, NEW_NAME, "player netname selection")
    return source


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        required = (NEW_GATE, NEW_VALID, NEW_SHOW, NEW_NAME)
        if not all(token in updated for token in required):
            raise SystemExit("Multiplayer player target HUD patch is incomplete")
        print("OK: DM targets expose player name/vitals; Co-op and CTF expose teammate name/vitals")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Enabled multiplayer player target identity and teammate vitals")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
