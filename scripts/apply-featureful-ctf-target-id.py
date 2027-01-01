#!/usr/bin/env python3
"""Enable teammate name/health/armor identification in Co-op and team modes."""
from __future__ import annotations

import argparse
from pathlib import Path

OLD_GATE = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp()))"
NEW_GATE = "if (pEntity && (isSingleplayer || g_pGameRules->IsCoOp() || g_pGameRules->IsTeamplay()))"

OLD_DECLARATIONS = """\t\tCBaseMonster* pMonster = pEntity->MyMonsterPointer();
\t\tbool validInfoTarget = false;"""
NEW_DECLARATIONS = """\t\tCBaseMonster* pMonster = pEntity->MyMonsterPointer();
\t\tconst bool isPlayer = pEntity->IsPlayer();
\t\tconst bool isFriendPlayer = isPlayer &&
\t\t\tg_pGameRules->PlayerRelationship(this, pEntity) == GR_TEAMMATE;
\t\tbool validInfoTarget = false;"""

OLD_VALID = """\t\t\tvalidInfoTarget = allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive();"""
NEW_VALID = """\t\t\tvalidInfoTarget = isFriendPlayer ||
\t\t\t\t(allowMonsterInfoValue > 0 && pMonster && pMonster->IsFullyAlive());"""

OLD_DUPLICATE = """\t\t\tconst bool isPlayer = pEntity->IsPlayer();
\t\t\tconst bool isFriendPlayer = isPlayer && g_pGameRules->PlayerRelationship(this, pEntity) == GR_TEAMMATE;
\t\t\tconst bool isFriendMonster"""
NEW_DUPLICATE = """\t\t\tconst bool isFriendMonster"""


def replace_once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    if source.count(old) != 1:
        raise SystemExit(f"Could not uniquely locate {label} (found {source.count(old)})")
    return source.replace(old, new, 1)


def transform(source: str) -> str:
    source = replace_once(source, OLD_GATE, NEW_GATE, "teamplay target HUD gate")
    source = replace_once(source, OLD_DECLARATIONS, NEW_DECLARATIONS, "teammate player detection")
    source = replace_once(source, OLD_VALID, NEW_VALID, "teammate target eligibility")
    # NEW_DUPLICATE is a prefix of the retained isFriendMonster declaration,
    # so it cannot be used as an idempotence marker by replace_once().
    if OLD_DUPLICATE in source:
        source = source.replace(OLD_DUPLICATE, NEW_DUPLICATE, 1)
    elif source.count("const bool isFriendPlayer") > 1:
        raise SystemExit("Duplicate teammate target declarations remain")
    return source


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.player_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        if NEW_GATE not in updated or NEW_VALID not in updated:
            raise SystemExit("Teammate target HUD patch is incomplete")
        print("OK: teamplay teammates expose name, health and armor through MonsterInfo")
    else:
        args.player_cpp.write_text(updated, encoding="utf-8")
        print("Enabled teammate name/health/armor target HUD in team modes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
