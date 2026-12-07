#!/usr/bin/env python3
"""Check Gunmod's client HUD/message contract against the pinned Featureful client.

This is a source-level compatibility gate. It deliberately does not invent
client prediction for weapons whose Gunmod implementation is server-authoritative.
"""
from __future__ import annotations
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"

HUD_MESSAGES = ("WeaponList", "CurWeapon", "AmmoX", "AmmoPickup", "WeapPickup", "ItemPickup")
SECONDARY_MESSAGES = ("SecAmmoVal", "SecAmmoIcon")
WEAPON_IDS = {
    "WEAPON_GRAVGUN": 31,
    "WEAPON_AR2": 32,
    "WEAPON_BIG_COCK": 33,
    "WEAPON_GATEOFBABYLON": 34,
}

def require_file(path: Path) -> str:
    if not path.is_file():
        raise RuntimeError(f"required pinned source file missing: {path.relative_to(ROOT)}")
    return path.read_text(encoding="utf-8", errors="ignore")

def check_message_contract(tree: Path, label: str) -> list[str]:
    ammo = require_file(tree / "cl_dll" / "ammo.cpp")
    secondary = require_file(tree / "cl_dll" / "ammo_secondary.cpp")
    failures = []
    for message in HUD_MESSAGES:
        if not re.search(rf"MsgFunc_{message}\s*\(", ammo):
            failures.append(f"{label}: CHudAmmo lacks MsgFunc_{message}")
    for message in SECONDARY_MESSAGES:
        if not re.search(rf"MsgFunc_{message}\s*\(", secondary):
            failures.append(f"{label}: secondary ammo HUD lacks MsgFunc_{message}")
    if "ammo2" not in ammo:
        failures.append(f"{label}: weapon sprite loader lacks secondary ammo sprite key 'ammo2'")
    if "MAX_SEC_AMMO_VALUES" not in secondary:
        failures.append(f"{label}: secondary ammo display capacity is not declared")
    return failures

def read_weapon_ids(path: Path) -> dict[str, int]:
    text = require_file(path)
    return {
        name: int(value)
        for name, value in re.findall(
            r"^\s*#define\s+(WEAPON_[A-Z0-9_]+)\s+(\d+)\b", text, re.M
        )
    }

def main() -> int:
    failures = []
    for tree, label in ((GUNMOD, "Gunmod"), (FEATUREFUL, "Featureful")):
        failures.extend(check_message_contract(tree, label))

    gunmod_ids = read_weapon_ids(GUNMOD / "game_shared" / "weapon_ids.h")
    featureful_ids = read_weapon_ids(FEATUREFUL / "game_shared" / "weapon_ids.h")
    for name, expected in WEAPON_IDS.items():
        for label, ids in (("Gunmod", gunmod_ids), ("Featureful", featureful_ids)):
            if ids.get(name) != expected:
                failures.append(f"{label}: {name} expected {expected}, got {ids.get(name)!r}")

    # The original Android client does not compile custom server weapon classes.
    manifest = require_file(GUNMOD / "cl_dll" / "Android.mk")
    for forbidden in ("../dlls/gravgun.cpp", "../dlls/ar2.cpp",
                      "../dlls/big_cock.cpp", "../dlls/gateofbabylon.cpp"):
        if forbidden in manifest:
            failures.append(f"Gunmod Android client unexpectedly compiles {forbidden}")

    if failures:
        print("\n".join("FAIL: " + item for item in failures), file=sys.stderr)
        return 1
    print("OK: standard WeaponList/CurWeapon/ammo HUD message handlers exist in both clients")
    print("OK: secondary-ammo message handlers and ammo2 sprite metadata exist in both clients")
    print("OK: custom weapon IDs 31-34 match in both shared headers")
    print("OK: server-authoritative weapon classes remain out of Gunmod's Android client target")
    print("NOTE: visual rendering, local effects, input/viewmodel parity and runtime networking remain unverified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
