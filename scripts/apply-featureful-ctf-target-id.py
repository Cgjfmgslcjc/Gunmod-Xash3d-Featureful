#!/usr/bin/env python3
"""Use the stock player status bar for multiplayer player identification."""
from __future__ import annotations

import argparse
from pathlib import Path

OLD_GATE = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp()))"
NEW_GATE = "if (pEntity && (isSingleplayer || pEntity->IsPlayer() || (pEntity->pev->flags & FL_FAKECLIENT) != 0 || g_pGameRules->IsCoOp() || g_pGameRules->IsTeamplay()))"
OLD_TRACE_TARGET = """\tCBaseEntity *pEntity = NULL;
\tif( tr.flFraction != 1.0f && !FNullEnt( tr.pHit ) )
\t{
\t\tpEntity = CBaseEntity::Instance( tr.pHit );
\t}

\tbool showMonsterInfo = false;"""
NEW_TRACE_TARGET = """\tCBaseEntity *pEntity = NULL;
\tif( tr.flFraction != 1.0f && !FNullEnt( tr.pHit ) )
\t{
\t\tpEntity = CBaseEntity::Instance( tr.pHit );
\t}

\t// Semiclip can remove teammates from the normal entity trace. Recover
\t// teammate targeting independently, but reject candidates hidden by world
\t// geometry so this does not reveal players through BSP walls.
\tif (!pEntity || !pEntity->IsPlayer())
\t{
\t\tCBasePlayer* bestTeammate = nullptr;
\t\tfloat bestAlong = MAX_ID_RANGE;
\t\tfor (int playerIndex = 1; playerIndex <= gpGlobals->maxClients; ++playerIndex)
\t\t{
\t\t\tedict_t* candidateEdict = INDEXENT(playerIndex);
\t\t\tif (FNullEnt(candidateEdict) || candidateEdict == edict() ||
\t\t\t\t(candidateEdict->v.flags & (FL_CLIENT | FL_FAKECLIENT)) == 0)
\t\t\t\tcontinue;
\t\t\tCBasePlayer* candidate = static_cast<CBasePlayer*>(CBasePlayer::Instance(&candidateEdict->v));
\t\t\tif (!candidate || candidate->IsObserver() || !candidate->IsFullyAlive())
\t\t\t\tcontinue;
\t\t\tbool isTeammate = g_pGameRules->IsCoOp();
\t\t\tif (!isTeammate && g_pGameRules->IsTeamplay() &&
\t\t\t\tm_szTeamName[0] && candidate->m_szTeamName[0] &&
\t\t\t\t!stricmp(m_szTeamName, candidate->m_szTeamName))
\t\t\t\tisTeammate = true;
\t\t\tif (!isTeammate &&
\t\t\t\tg_pGameRules->PlayerRelationship(this, candidate) == GR_TEAMMATE)
\t\t\t\tisTeammate = true;
\t\t\tif (!isTeammate)
\t\t\t\tcontinue;
\t\t\tconst Vector targetPoint = candidate->pev->origin + candidate->pev->view_ofs * 0.5f;
\t\t\tconst Vector toTarget = targetPoint - vecSrc;
\t\t\tconst float along = DotProduct(toTarget, gpGlobals->v_forward);
\t\t\tif (along <= 0.0f || along > MAX_ID_RANGE || along >= bestAlong)
\t\t\t\tcontinue;
\t\t\tconst Vector lateral = toTarget - gpGlobals->v_forward * along;
\t\t\tif (lateral.Length() > 30.0f)
\t\t\t\tcontinue;
\t\t\tTraceResult visibility;
\t\t\tUTIL_TraceLine(vecSrc, targetPoint, ignore_monsters, edict(), &visibility);
\t\t\tif (visibility.flFraction < 0.98f)
\t\t\t\tcontinue;
\t\t\tbestAlong = along;
\t\t\tbestTeammate = candidate;
\t\t}
\t\tif (bestTeammate)
\t\t\tpEntity = bestTeammate;
\t}

\tbool showMonsterInfo = false;"""
OLD_VALID = "validInfoTarget = allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive();"
NEW_VALID = "validInfoTarget = isPlayer || (allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive());"
OLD_SHOW = """showMonsterInfo = isFriendPlayer || (allowMonsterInfoValue == 1 && !isPlayer) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 2 && isFriendMonster) ||
\t\t\t\t\t\t\t  (allowMonsterInfoValue == 3 && isFriendMonster && m_pActiveItem != 0 && m_pActiveItem->WeaponId() == WEAPON_MEDKIT);"""
NEW_SHOW = """// FakeClient Bots use MonsterInfo directly because they may not have a
							// normal network player-info entry on every client. Human players keep
							// the stock status bar path; NPCs retain the configured MonsterInfo rules.
							showMonsterInfo = (isPlayer && isFriendPlayer) ||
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
    source = replace_once(source, OLD_TRACE_TARGET, NEW_TRACE_TARGET, "semiclip-independent teammate target scan")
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
    source = replace_once(source, "if (showMonsterInfo)\n\t{\n\t\treturn;\n\t}",
        "if (showMonsterInfo && (!pEntity || (pEntity->pev->flags & (FL_CLIENT | FL_FAKECLIENT)) == 0))\n\t{\n\t\treturn;\n\t}",
        "keep player status bar active alongside MonsterInfo")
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
                    "Bot %d", "FL_CLIENT | FL_FAKECLIENT", BOT_NAME_FALLBACK,
                    "bestTeammate", "ignore_monsters", "candidate->m_szTeamName", NEW_TRACE_TARGET)
        if not all(token in updated for token in required):
            raise SystemExit("Multiplayer stock player target status-bar patch is incomplete")
        print("OK: player targets use stock status bar; COOP players, team allies and DM targets expose vitals")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Routed multiplayer player identification through the stock status bar")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
