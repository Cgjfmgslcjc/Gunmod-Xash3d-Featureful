#!/usr/bin/env python3
"""Register and precache Gunmod AR2 ammunition in Featureful."""
from pathlib import Path
import argparse
import os
import sys

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = Path(os.environ.get("GUNMOD_FEATUREFUL_DIR", ROOT / "upstream" / "halflife-featureful"))
WEAPONS = FEATUREFUL / "dlls" / "weapons.cpp"


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    if text.count(old) != 1:
        raise SystemExit(f"{label}: expected one source anchor, found {text.count(old)}")
    return text.replace(old, new, 1)


def transform(text: str) -> str:
    text = replace_once(
        text,
        '\tg_AmmoRegistry.Register("Shocks", SHOCK_MAX_CARRY);',
        '\tg_AmmoRegistry.Register("Shocks", SHOCK_MAX_CARRY);\n'
        '\t// Gunmod AR2 primary and energy-sphere ammunition.\n'
        '\tg_AmmoRegistry.Register("AR2", 120);\n'
        '\tg_AmmoRegistry.Register("AR2grenades", 3);',
        "AR2 ammo registry",
    )
    text = replace_once(
        text,
        '\tUTIL_PrecacheOther( "ammo_crossbow" );',
        '\tUTIL_PrecacheOther( "ammo_crossbow" );\n'
        '\t// These custom pickups must be precached before the server becomes active.\n'
        '\tUTIL_PrecacheOther( "ammo_ar2" );\n'
        '\tUTIL_PrecacheOther( "ammo_ar2_altfire" );',
        "AR2 ammo pickup precache",
    )
    return text


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if not WEAPONS.is_file():
        raise SystemExit(f"Featureful weapons.cpp missing: {WEAPONS}")
    original = WEAPONS.read_text(encoding="utf-8-sig")
    updated = transform(original)
    required = (
        'g_AmmoRegistry.Register("AR2", 120);',
        'g_AmmoRegistry.Register("AR2grenades", 3);',
        'UTIL_PrecacheOther( "ammo_ar2" );',
        'UTIL_PrecacheOther( "ammo_ar2_altfire" );',
    )
    if args.check and not all(item in updated for item in required):
        raise SystemExit("Gunmod AR2 ammo registration/precache adapter is incomplete")
    if not args.check and updated != original:
        WEAPONS.write_text(updated, encoding="utf-8")
    print("OK: " + ("validated" if args.check else "applied") + " Gunmod AR2 ammo registration and pickup precache")
    return 0


if __name__ == "__main__":
    sys.exit(main())
