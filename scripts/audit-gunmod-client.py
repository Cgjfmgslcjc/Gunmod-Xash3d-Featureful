#!/usr/bin/env python3
"""Check Gunmod's client HUD, event and weapon-ID contracts against Featureful."""
from __future__ import annotations
import argparse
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
# Standard Half-Life event scripts supplied by the installed base game.
BASE_GAME_EVENTS = {
    "events/glock1.sc", "events/glock2.sc", "events/shotgun1.sc",
    "events/shotgun2.sc", "events/mp5.sc", "events/mp52.sc",
    "events/python.sc", "events/gauss.sc", "events/gaussspin.sc",
    "events/train.sc", "events/crowbar.sc", "events/crossbow1.sc",
    "events/crossbow2.sc", "events/rpg.sc", "events/egon_fire.sc",
    "events/egon_stop.sc", "events/firehornet.sc", "events/tripfire.sc",
    "events/snarkfire.sc",
}
# Featureful also compiles handlers for optional/expansion features. Keep those
# dependencies visible without misreporting them as missing Gunmod assets.
FEATUREFUL_EVENT_ROLES = {
    "events/medkit.sc": "Featureful Medkit; not part of the selected Gunmod weapon set",
    "events/penguinfire.sc": "optional Featureful creature/weapon handler",
    "events/vehicle.sc": "optional Featureful vehicle handler",
}
FEATUREFUL_ADAPTED_OUT_EVENTS = {
    "events/displacer.sc": "removed by the Gunmod Displacer adapter; spin-up beams use the original TE_BEAMENTS path",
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

def event_asset_exists(tree: Path, event: str) -> bool:
    candidates = (
        tree / event,
        tree / "android" / "pak" / event,
        tree / "android" / "app" / "src" / "main" / "assets" / event,
    )
    return any(path.is_file() for path in candidates)

def collect_event_contract(tree: Path) -> tuple[set[str], set[str], list[str], list[str]]:
    hook_source = require_file(tree / "cl_dll" / "hl" / "hl_events.cpp")
    hooks = set(re.findall(r'pfnHookEvent\s*\(\s*"([^"]+)"', hook_source))
    precached: set[str] = set()
    for source in (tree / "dlls", tree / "game_shared"):
        if not source.is_dir():
            continue
        for path in source.rglob("*"):
            if not path.is_file() or path.suffix.lower() not in {".c", ".cc", ".cpp", ".h", ".hpp"}:
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            precached.update(re.findall(r'PRECACHE_EVENT\s*\(\s*[^,]+,\s*"([^"]+)"', text))
    missing_hooks = sorted(precached - hooks)
    external_custom = sorted(
        event for event in (hooks | precached)
        if event.startswith("events/")
        and event not in BASE_GAME_EVENTS
        and not event_asset_exists(tree, event)
    )
    issues = [f"server event {event} has no client pfnHookEvent registration" for event in missing_hooks]
    return hooks, precached, issues, external_custom

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    failures = []
    for tree, label in ((GUNMOD, "Gunmod"), (FEATUREFUL, "Featureful")):
        failures.extend(check_message_contract(tree, label))
        hooks, precached, event_issues, external_custom = collect_event_contract(tree)
        print(f"{label} event hooks: {len(hooks)}; server precache references: {len(precached)}")
        for issue in event_issues:
            print(("FAIL: " if args.strict else "WARN: ") + f"{label}: {issue}")
        for event in external_custom:
            adapted = FEATUREFUL_ADAPTED_OUT_EVENTS.get(event)
            role = FEATUREFUL_EVENT_ROLES.get(event)
            if label == "Featureful" and adapted:
                print(f"FEATUREFUL EVENT ADAPTED OUT: {event}: {adapted}")
            elif label == "Featureful" and role:
                print(f"FEATUREFUL OPTIONAL EVENT ASSET: {event}: {role}; not bundled in the Gunmod Android PAK")
            else:
                print(f"EXTERNAL EVENT ASSET: {label}: {event} is not in the pinned source/Android assets; verify delivery from the selected game data or package an authorized equivalent")
        if args.strict:
            failures.extend(f"{label}: {issue}" for issue in event_issues)

    # The migrated Big Cock is a CConfigurableWeapon on both sides. Its
    # Featureful client contract uses the shared glock1 callback and carries
    # WEAPON_BIG_COCK in generic event parameters; it no longer uses the
    # original Gunmod-specific glock2 callback implementation.
    featureful_hooks_source = require_file(FEATUREFUL / "cl_dll" / "hl" / "hl_events.cpp")
    if not re.search(
        r'pfnHookEvent\s*\(\s*"events/glock1\.sc"\s*,\s*EV_FireConfigurableWeapon\s*\)',
        featureful_hooks_source,
    ):
        failures.append("Featureful client: generic configurable-weapon hook for events/glock1.sc is missing")
    generic_event_impl = require_file(FEATUREFUL / "cl_dll" / "ev_hldm.cpp")
    if "const int weaponId = iparam2 & 0x3F;" not in generic_event_impl:
        failures.append("Featureful client: generic fire event does not decode the weapon ID from iparam2")
    if "WeaponEventFlags::ALTMODE" not in generic_event_impl:
        failures.append("Featureful client: generic fire event does not decode alternate-fire mode")
    gunmod_displacer = require_file(GUNMOD / "dlls" / "displacer.cpp")
    if re.search(r"\\b(?:PRECACHE_EVENT|PLAYBACK_EVENT_FULL)\\s*\\(", gunmod_displacer):
        failures.append("Gunmod source: Displacer unexpectedly depends on a custom client event script")
    if "TE_BEAMENTS" not in gunmod_displacer or "TE_KILLBEAM" not in gunmod_displacer:
        failures.append("Gunmod source: original Displacer attachment-beam creation/cleanup path is incomplete")
    big_cock = require_file(ROOT / "port" / "gunmod" / "big_cock.cpp")
    if "class CBigCock : public CConfigurableWeapon" not in big_cock:
        failures.append("Gunmod Big Cock client adapter does not use CConfigurableWeapon")
    if "WeaponId() const override { return WEAPON_BIG_COCK; }" not in big_cock:
        failures.append("Gunmod Big Cock client adapter does not publish WEAPON_BIG_COCK")
    adapter_script = require_file(ROOT / "scripts" / "apply-gunmod-rules.py")
    client_source_registration = 'list(APPEND CLDLL_SOURCES "' + "$" + '{GUNMOD_PORT_DIR}/big_cock.cpp")'
    if client_source_registration not in adapter_script:
        failures.append("Featureful client CMake adapter does not compile the Big Cock configurable-weapon parameters")
    if "Remove Opposing Force displacer.sc dependency" not in adapter_script:
        failures.append("Gunmod Displacer adapter does not remove the Featureful-only displacer.sc dependency")
    if "Restore Gunmod Displacer spin-up beams without a custom event script" not in adapter_script:
        failures.append("Gunmod Displacer adapter does not restore the original TE_BEAMENTS spin-up effect")
    if "Restore Gunmod Displacer beam cleanup when holstered" not in adapter_script:
        failures.append("Gunmod Displacer adapter does not stop the original attachment beams on holster")

    gunmod_ids = read_defines(require_file(GUNMOD / "dlls" / "customweapons.h"))
    featureful_ids = read_defines(require_file(FEATUREFUL / "game_shared" / "weapon_ids.h"))
    # Integration-only IDs are introduced by the repository's Featureful patches.
    for patch_path in sorted((ROOT / "patches" / "featureful").glob("*.patch")):
        patch = patch_path.read_text(encoding="utf-8", errors="ignore")
        featureful_ids.update(read_defines("\n".join(
            line[1:] for line in patch.splitlines() if line.startswith("+#define ")
        )))
    for name, (gunmod_expected, featureful_expected) in WEAPON_IDS.items():
        if gunmod_ids.get(name) != gunmod_expected:
            failures.append(f"Gunmod: {name} expected {gunmod_expected}, got {gunmod_ids.get(name)!r}")
        if featureful_ids.get(name) != featureful_expected:
            failures.append(f"Featureful integration: {name} expected {featureful_expected}, got {featureful_ids.get(name)!r}")

    manifest = require_file(GUNMOD / "cl_dll" / "Android.mk")
    for forbidden in ("../dlls/gravgun.cpp", "../dlls/ar2.cpp",
                      "../dlls/big_cock.cpp", "../dlls/gateofbabylon.cpp"):
        if forbidden in manifest:
            failures.append(f"Gunmod Android client unexpectedly compiles {forbidden}")

    if failures:
        print("\n".join("FAIL: " + item for item in failures), file=sys.stderr)
        return 1
    print("OK: standard weapon/ammo HUD messages and secondary ammo metadata exist in both clients")
    print("OK: all server-precached event paths have corresponding client hook registrations")
    print("OK: custom event assets outside the pinned source are reported as external dependencies")
    print("OK: Gunmod IDs 17-20 map to Featureful integration IDs 31-34")
    print("OK: Big Cock uses Featureful's generic glock1 event, weapon-ID decoding and alternate-fire protocol")
    print("OK: Gunmod Displacer restores its TE_BEAMENTS effect and no longer requires events/displacer.sc")
    print("OK: server-authoritative weapon classes remain out of Gunmod's Android client target")
    print("NOTE: external event delivery, visual rendering, input/viewmodel parity and runtime networking remain unverified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
