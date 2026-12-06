#!/usr/bin/env python3
"""Apply the non-Co-op Gunmod spawn-rule integration to pinned Featureful.

Uses exact semantic anchors and is idempotent. Co-op behavior is deliberately
left to the final porting phase.
"""
from pathlib import Path
import argparse
import sys

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if old in text:
        if text.count(old) != 1:
            raise SystemExit(f"{label}: expected one anchor, found {text.count(old)}")
        return text.replace(old, new, 1)
    if new in text:
        return text
    raise SystemExit(f"{label}: source anchor not found")


def transform_cmake(text: str) -> str:
    anchor = "include_directories (. wpn_shared ../common ../engine ../pm_shared ../game_shared ../public)"
    insertion = """if(GUNMOD_PORT_ENABLE_GRAVGUN)
\tlist(APPEND SVDLL_SOURCES "${GUNMOD_PORT_DIR}/gunmod_rules.cpp")
endif()

"""
    return replace_once(text, anchor, insertion + anchor, "dlls/CMakeLists.txt source registration")


def transform_game(text: str) -> str:
    text = replace_once(
        text,
        '#include "weapon_ids.h"\n',
        '#include "weapon_ids.h"\n#include "gunmod_rules.h"\n',
        "game.cpp Gunmod rules include",
    )
    return replace_once(
        text,
        '\tCVAR_REGISTER( &allow_spectators );\n',
        '\tCVAR_REGISTER( &allow_spectators );\n\tGunmodRules_RegisterCVars();\n',
        "game.cpp Gunmod rules initialization",
    )


def transform_multiplay(text: str) -> str:
    text = replace_once(
        text,
        '#include\t"trains.h"\n',
        '#include\t"trains.h"\n#include\t"gunmod_rules.h"\n',
        "multiplay_gamerules.cpp Gunmod rules include",
    )
    anchor = """\tif( addDefault )
\t{
\t\tif (g_modFeatures.IsWeaponEnabled(WEAPON_MEDKIT) && IsCoOp())
"""
    insertion = """\t// Match Gunmod's non-Co-op weapon/ammo allow-lists. The Co-op
\t// inventory and spawn rules are intentionally ported in a later phase.
\tif (!IsCoOp() && GunmodRules_UseCustomSpawnLoadout())
\t{
\t\tGunmodRules_GiveSpawnLoadout(pPlayer);
\t\taddDefault = false;
\t}

"""
    return replace_once(text, anchor, insertion + anchor, "multiplay_gamerules.cpp spawn loadout hook")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    targets = [
        (FEATUREFUL / "dlls" / "CMakeLists.txt", transform_cmake),
        (FEATUREFUL / "dlls" / "game.cpp", transform_game),
        (FEATUREFUL / "dlls" / "multiplay_gamerules.cpp", transform_multiplay),
    ]
    for path, transform in targets:
        if not path.is_file():
            raise SystemExit(f"Required Featureful source is missing: {path}")
        original = path.read_text(encoding="utf-8-sig")
        updated = transform(original)
        if not args.check and updated != original:
            path.write_text(updated, encoding="utf-8")
        print(f"OK: {'validated' if args.check else 'applied'} {path.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
