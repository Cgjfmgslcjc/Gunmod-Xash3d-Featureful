#!/usr/bin/env python3
"""Use the stock player status bar for multiplayer player identification."""
from __future__ import annotations

import argparse
from pathlib import Path

OLD_GATE = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp()))"
NEW_GATE = "if (pEntity && (isSingleplayer || pEntity->IsPlayer() || (pEntity->pev->flags & FL_FAKECLIENT) != 0 || g_pGameRules->IsCoOp() || g_pGameRules->IsTeamplay()))"
OLD_VALID = "validInfoTarget = allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive();"
NEW_VALID = "validInfoTarget = isPlayer || (allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive());"
OLD_SHOW = """showMonsterInfo = isFriendPlayer || (allowMonsterInfoValue == 1 && !isPlayer) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 2 && isFriendMonster) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 3 && isFriendMonster && m_pActiveItem != 0 && m_pActiveItem->WeaponId() == WEAPON_MEDKIT);"""
NEW_SHOW = """// FakeClient Bots use MonsterInfo directly because they may not have a
							// normal network player-info entry on every client. Human players keep
							// the stock status bar path; NPCs retain the configured MonsterInfo rules.
							showMonsterInfo = (isPlayer && isFakeClient && isFriendPlayer) ||
							    (!isPlayer && ((allowMonsterInfoValue == 1) ||
							     (allowMonsterInfoValue == 2 && isFriendMonster) ||
							     (allowMonsterInfoValue == 3 && isFriendMonster && m_pActiveItem != 0 && m_pActiveItem->WeaponId() == WEAPON_MEDKIT)));"""
OLD_TEAM_VITALS = """if( g_pGameRules->PlayerRelationship( this, pEntity ) == GR_TEAMMATE )
\t\t\t{"""
NEW_TEAM_VITALS = """if( g_pGameRules->PlayerRelationship( this, pEntity ) == GR_TEAMMATE ||
			    g_pGameRules->IsCoOp() ||
			    (g_pGameRules->IsTeamplay() && m_szTeamName[0] &&
			     static_cast<CBasePlayer*>(pEntity)->m_szTeamName[0] &&
			     !stricmp(m_szTeamName, static_cast<CBasePlayer*>(pEntity)->m_szTeamName)) ||
			    (g_pGameRules->IsDeathmatch() && !g_pGameRules->IsTeamplay()) )
			{"""
OLD_FRIEND = "const bool isFriendPlayer = isPlayer && g_pGameRules->PlayerRelationship(this, pEntity) == GR_TEAMMATE;"
NEW_FRIEND = """const bool isFriendPlayer = isPlayer &&
				(g_pGameRules->PlayerRelationship(this, pEntity) == GR_TEAMMATE ||
				 g_pGameRules->IsCoOp() ||
				 (g_pGameRules->IsTeamplay() && m_szTeamName[0] &&
				  static_cast<CBasePlayer*>(pEntity)->m_szTeamName[0] &&
				  !stricmp(m_szTeamName, static_cast<CBasePlayer*>(pEntity)->m_szTeamName)));"""

OLD_NAME = "if (isFriendPlayer) {"
NEW_NAME = "if (isPlayer) {"
BOT_NAME_FALLBACK = """displayName = STRING(pEntity->pev->netname);
					if ((!displayName || !*displayName) && isFakeClient)
					{
						snprintf(buf, sizeof(buf), "Bot %d", entityIndex);
						displayName = buf;
					}"""


def replace_once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label} (expected 1, found {count})")
    return source.replace(old, new, 1)


def transform(source: str) -> str:
    source = replace_once(source, OLD_GATE, NEW_GATE, "target HUD mode gate")
    old_player_detect = "bool validInfoTarget = false;"
    new_player_detect = """const bool isFakeClient = (pEntity->pev->flags & FL_FAKECLIENT) != 0;
		const bool isPlayer = pEntity->IsPlayer() || isFakeClient ||
			(pEntity->pev->flags & FL_CLIENT) != 0;
		bool validInfoTarget = false;"""
    source = replace_once(source, old_player_detect, new_player_detect, "player and FakeClient target detection")
    source = replace_once(source, OLD_VALID, NEW_VALID, "player target validity")
    player_type_line = "const bool isPlayer = pEntity->IsPlayer();"
    if source.count(player_type_line) != 2:
        raise SystemExit("Expected the two stock player target checks in UpdateStatusBar")
    source = source.replace(player_type_line, "", 1)
    source = source.replace(player_type_line,
        "const bool isPlayer = pEntity->IsPlayer() || (pEntity->pev->flags & (FL_CLIENT | FL_FAKECLIENT)) != 0;", 1)
    source = replace_once(source, OLD_SHOW, NEW_SHOW, "player target visibility")
    if source.count(OLD_FRIEND) != 2:
        raise SystemExit("Expected both player and lingering teammate relationship checks")
    source = source.replace(OLD_FRIEND, NEW_FRIEND)
    source = replace_once(source, OLD_NAME, NEW_NAME, "player netname selection")
    source = replace_once(source, "displayName = STRING(pEntity->pev->netname);",
        BOT_NAME_FALLBACK, "FakeClient Bot display-name fallback")
    source = replace_once(source, OLD_TEAM_VITALS, NEW_TEAM_VITALS, "stock player status-bar vitals")
    source = replace_once(source, "if (pEntity)\n\t{\n\t\tif (pEntity->IsPlayer())",
        "if (pEntity)\n\t{\n\t\tif (pEntity->IsPlayer() || (pEntity->pev->flags & (FL_CLIENT | FL_FAKECLIENT)) != 0)",
        "FakeClient stock status-bar target")
    return source


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        required = (NEW_GATE, NEW_VALID, NEW_SHOW, NEW_FRIEND, NEW_NAME, NEW_TEAM_VITALS,
                    "const bool isFakeClient = (pEntity->pev->flags & FL_FAKECLIENT) != 0;",
                    "Bot %d", "FL_CLIENT | FL_FAKECLIENT", BOT_NAME_FALLBACK)
        if not all(token in updated for token in required):
            raise SystemExit("Multiplayer stock player target status-bar patch is incomplete")
        print("OK: player targets use stock status bar; COOP players, team allies and DM targets expose vitals")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Routed multiplayer player identification through the stock status bar")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
