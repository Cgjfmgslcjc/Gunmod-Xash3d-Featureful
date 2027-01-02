#!/usr/bin/env python3
"""Use the stock player status bar for multiplayer player identification."""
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
NEW_SHOW = """// Player targets use the stock status bar below; MonsterInfo is reserved for NPCs.
\t\t\t\t\t\t\tshowMonsterInfo = !isPlayer &&
\t\t\t\t\t\t\t    ((allowMonsterInfoValue == 1) ||
\t\t\t\t\t\t\t     (allowMonsterInfoValue == 2 && isFriendMonster) ||
\t\t\t\t\t\t\t     (allowMonsterInfoValue == 3 && isFriendMonster && m_pActiveItem != 0 && m_pActiveItem->WeaponId() == WEAPON_MEDKIT));"""
OLD_TEAM_VITALS = """if( g_pGameRules->PlayerRelationship( this, pEntity ) == GR_TEAMMATE )
\t\t\t{"""
NEW_TEAM_VITALS = """if( g_pGameRules->PlayerRelationship( this, pEntity ) == GR_TEAMMATE ||
\t\t\t    g_pGameRules->IsCoOp() ||
			    (g_pGameRules->IsDeathmatch() && !g_pGameRules->IsTeamplay()) )
\t\t\t{"""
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
    source = replace_once(source, OLD_TEAM_VITALS, NEW_TEAM_VITALS, "stock player status-bar vitals")
    return source


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        required = (NEW_GATE, NEW_VALID, NEW_SHOW, NEW_NAME, NEW_TEAM_VITALS)
        if not all(token in updated for token in required):
            raise SystemExit("Multiplayer stock player target status-bar patch is incomplete")
        print("OK: player targets use stock status bar; COOP players, team allies and DM targets expose vitals")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Routed multiplayer player identification through the stock status bar")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
