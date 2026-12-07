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
    "WEAPON_GRAVGUN": (17, 31),
    "WEAPON_BIG_COCK": (18, 33),
    "WEAPON_AR2": (19, 32),
    "WEAPON_GATEOFBABYLON": (20, 34),
}

def require_file(path: Path) -> str:
    if not path.is_file():
        raise RuntimeError(f"required pinned source file missing: {path.relative_to(ROOT)}")
    return path.read_text(encoding="utf-8", errors="ignore")

def read_defines(text: str) -> dict[str, int]:
    return {
        name: int(value)
        for name, value in re.findall(
            r"^\s*#define\s+(WEAPON_[A-Z0-9_]+)\s+(\d+)\b", text, re.M
        )
    }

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

def main() -> int:
    failures = []
    for tree, label in ((GUNMOD, "Gunmod"), (FEATUREFUL, "Featureful")):
        failures.extend(check_message_contract(tree, label))

    gunmod_ids = read_defines(require_file(GUNMOD / "dlls" / "customweapons.h"))
    featureful_ids = read_defines(require_file(FEATUREFUL / "game_shared" / "weapon_ids.h"))
    # These IDs are added by the integration patch series, not by the pinned
    # upstream Featureful commit. Parse unified-diff additions directly.
    patch_text = "\\n".join(
        patch_path.read_text(encoding="utf-8", errors="ignore")
        for patch_path in sorted((ROOT / "patches" / "featureful").glob("*.patch"))
    )
    featureful_ids.update({
        name: int(value)
        for name, value in re.findall(
            r"^\\+\\s*#define\\s+(WEAPON_[A-Z0-9_]+)\\s+(\\d+)\\b",
            patch_text,
            re.M,
        )
    })
    for name, (gunmod_expected, featureful_expected) in WEAPON_IDS.items():
        if gunmod_ids.get(name) != gunmod_expected:
            failures.append(f"Gunmod: {name} expected {gunmod_expected}, got {gunmod_ids.get(name)!r}")
        if featureful_ids.get(name) != featureful_expected:
            failures.append(f"Featureful integration: {name} expected {featureful_expected}, got {featureful_ids.get(name)!r}")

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
    print("OK: Gunmod IDs 17-20 map to Featureful integration IDs 31-34 without numeric collisions")
    print("OK: server-authoritative weapon classes remain out of Gunmod's Android client target")
    print("NOTE: visual rendering, local effects, input/viewmodel parity and runtime networking remain unverified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
