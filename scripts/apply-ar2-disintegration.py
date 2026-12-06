#!/usr/bin/env python3
"""Apply the AR2 disintegration adaptation to the pinned Featureful worktree.

The upstream patch file was based on stale hunk offsets/context. This script
uses exact semantic anchors and is idempotent, so CI can validate and apply
the same transformation against the pinned source snapshot.
"""
from pathlib import Path
import argparse
import sys

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if old in text:
        if text.count(old) != 1:
            raise SystemExit(f"{label}: expected one source anchor, found {text.count(old)}")
        return text.replace(old, new, 1)
    if new in text:
        return text
    raise SystemExit(f"{label}: neither original nor already-patched source anchor found")


def transform_monsters(text: str) -> str:
    pairs = [
        ("static void SpawnHeadGib( entvars_t *pevVictim, const Visual& gibVisual);",
         "static void SpawnHeadGib( entvars_t *pevVictim, const Visual& gibVisual, bool disintegrate = false);"),
        ("static void SpawnHumanGibs(entvars_t *pevVictim, int cGibs, const Visual& gibVisual );",
         "static void SpawnHumanGibs(entvars_t *pevVictim, int cGibs, const Visual& gibVisual, bool disintegrate = false );"),
        ("static void SpawnRandomGibs( entvars_t *pevVictim, int cGibs, const Visual& gibVisual );",
         "static void SpawnRandomGibs( entvars_t *pevVictim, int cGibs, const Visual& gibVisual, bool disintegrate = false );"),
        ("static void SpawnGibsByGibInfo( entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibInfo& gibInfo );",
         "static void SpawnGibsByGibInfo( entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibInfo& gibInfo, bool disintegrate = false );"),
        ("static void SpawnGibsByDisposition( entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibDisposition& gibDisposition);",
         "static void SpawnGibsByDisposition( entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibDisposition& gibDisposition, bool disintegrate = false);"),
    ]
    for i, (old, new) in enumerate(pairs):
        text = replace_once(text, old, new, f"monsters.h declaration {i+1}")
    return text


def transform_combat(text: str) -> str:
    pairs = [
        ("void CGib::SpawnHeadGib( entvars_t *pevVictim, const Visual& gibVisual )",
         "void CGib::SpawnHeadGib( entvars_t *pevVictim, const Visual& gibVisual, bool disintegrate )"),
        ("void CGib::SpawnHumanGibs(entvars_t *pevVictim, int cGibs, const Visual& gibVisual)",
         "void CGib::SpawnHumanGibs(entvars_t *pevVictim, int cGibs, const Visual& gibVisual, bool disintegrate)"),
        ("void CGib::SpawnRandomGibs(entvars_t *pevVictim, int cGibs, const Visual& gibVisual)",
         "void CGib::SpawnRandomGibs(entvars_t *pevVictim, int cGibs, const Visual& gibVisual, bool disintegrate)"),
        ("void CGib::SpawnGibsByGibInfo(entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibInfo &gibInfo)",
         "void CGib::SpawnGibsByGibInfo(entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibInfo &gibInfo, bool disintegrate)"),
        ("void CGib::SpawnGibsByDisposition(entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibDisposition &gibDisposition)",
         "void CGib::SpawnGibsByDisposition(entvars_t *pevVictim, const Visual& mainGibVisual, const EntTemplate::GibDisposition &gibDisposition, bool disintegrate)"),
        ("SpawnGibsByGibInfo(pevVictim, gibVisual, gibInfo);",
         "SpawnGibsByGibInfo(pevVictim, gibVisual, gibInfo, disintegrate);"),
        ("SpawnGibsByGibInfo(pevVictim, mainGibVisual, gibInfo);",
         "SpawnGibsByGibInfo(pevVictim, mainGibVisual, gibInfo, disintegrate);"),
    ]
    for i, (old, new) in enumerate(pairs):
        if old in text:
            text = text.replace(old, new)
        elif new not in text:
            raise SystemExit(f"combat.cpp helper {i+1}: source anchor missing")

    gib_loop_anchor = """\t\t//pGib->pev->solid = SOLID_BBOX;
\t\t//UTIL_SetSize( pGib->pev, Vector( 0, 0, 0 ), Vector( 0, 0, 0 ) );
\t\tpGib->LimitVelocity();
"""
    gib_loop_new = gib_loop_anchor + """\t\tif (disintegrate)
\t\t{
\t\t\tpGib->m_lifeTime = 0.3f;
\t\t\tpGib->pev->renderfx = kRenderFxGlowShell;
\t\t\tpGib->pev->renderamt = 100;
\t\t\tpGib->pev->rendermode = kRenderTransTexture;
\t\t\tpGib->pev->solid = SOLID_NOT;
\t\t\tpGib->pev->nextthink = gpGlobals->time + 0.1f;
\t\t\tpGib->SetThink(&CBaseEntity::SUB_FadeOut);
\t\t}
"""
    text = replace_once(text, gib_loop_anchor, gib_loop_new, "combat.cpp gib glow/fade insertion")

    start = text.index("void CBaseMonster::GibMonster()")
    end = text.index("Activity CBaseMonster::GetDeathActivity()", start)
    block = text[start:end]
    block = replace_once(block, "\tbool gibbed = false;\n",
                         "\tbool gibbed = false;\n\tconst bool disintegrate = FBitSet(m_bitsDamageType, DMG_DISINTEGRATE);\n",
                         "GibMonster damage flag")
    calls = [
        ("CGib::SpawnHeadGib(pev, gibVisual);", "CGib::SpawnHeadGib(pev, gibVisual, disintegrate);"),
        ("CGib::SpawnHumanGibs(pev, 4, gibVisual);", "CGib::SpawnHumanGibs(pev, 4, gibVisual, disintegrate);"),
        ("CGib::SpawnRandomGibs( pev, GibCount(), gibVisual );", "CGib::SpawnRandomGibs( pev, GibCount(), gibVisual, disintegrate );"),
        ("CGib::SpawnGibsByDisposition(pev, gibVisual, gibDisposition);", "CGib::SpawnGibsByDisposition(pev, gibVisual, gibDisposition, disintegrate);"),
    ]
    for i, (old, new) in enumerate(calls):
        if old in block:
            block = block.replace(old, new)
        elif new not in block:
            raise SystemExit(f"GibMonster call-site {i+1}: source anchor missing")
    text = text[:start] + block + text[end:]
    return text


def transform_player(text: str) -> str:
    return replace_once(
        text,
        "if( iWeaponRules == GR_PLR_DROP_GUN_NO && iAmmoRules == GR_PLR_DROP_AMMO_NO )",
        "if( iWeaponRules == GR_PLR_DROP_GUN_NO && iAmmoRules == GR_PLR_DROP_AMMO_NO && !(m_bitsDamageType & DMG_DISINTEGRATE) )",
        "player death item-packing exception",
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="validate anchors without writing files")
    args = parser.parse_args()
    targets = [
        (FEATUREFUL / "dlls" / "monsters.h", transform_monsters),
        (FEATUREFUL / "dlls" / "combat.cpp", transform_combat),
        (FEATUREFUL / "dlls" / "player.cpp", transform_player),
    ]
    for path, transform in targets:
        if not path.is_file():
            raise SystemExit(f"Required Featureful source is missing: {path}")
        original = path.read_text()
        updated = transform(original)
        if not args.check and updated != original:
            path.write_text(updated)
        print(f"OK: {'validated' if args.check else 'applied'} {path.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
