#!/usr/bin/env python3
"""Apply the isolated Gunmod timed-grenade adapter to pinned Featureful."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one anchor, found {count}")
    return text.replace(old, new, 1)


def main() -> None:
    cmake = FEATUREFUL / "dlls" / "CMakeLists.txt"
    text = cmake.read_text()
    anchor = "include_directories (. wpn_shared ../common ../engine ../pm_shared ../game_shared ../public)"
    insertion = """if(GUNMOD_PORT_ENABLE_GRAVGUN)
\tlist(APPEND SVDLL_SOURCES "${GUNMOD_PORT_DIR}/gm_grenade.cpp")
endif()

"""
    text = replace_once(text, anchor, insertion + anchor, "server source registration")
    cmake.write_text(text)

    grenade = FEATUREFUL / "dlls" / "handgrenade.cpp"
    text = grenade.read_text()
    text = replace_once(text,
                        'params.fire.projectileName = "hand grenade";',
                        'params.fire.projectileName = "gm_grenade";',
                        "hand grenade projectile adapter")
    text = replace_once(text,
                        "params.fire.projectileGrenadePhysics = WeaponParameters::Fire::GRENADEPHYS_AUTO;",
                        "params.fire.projectileGrenadePhysics = WeaponParameters::Fire::GRENADEPHYS_CLASSIC;",
                        "Gunmod classic throw physics")
    grenade.write_text(text)


if __name__ == "__main__":
    main()
