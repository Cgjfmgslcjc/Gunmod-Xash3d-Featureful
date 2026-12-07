#!/usr/bin/env python3
"""Validate all custom Gunmod weapon HUD manifests against the pinned Android PAK.

The Featureful client loads sprites/weapon_<classname>.txt through its generic
weapon HUD. This check validates the manifest structure and classifies sprite
sheets as either Gunmod-owned (in android/pak) or supplied by the Half-Life
base game. It does not replace an in-game HUD rendering test.
"""
from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPRITES = ROOT / "upstream" / "gunmod" / "android" / "pak" / "sprites"
INTEGRATION_SPRITES = ROOT / "port" / "gunmod" / "assets" / "sprites"


def manifest_path(name: str) -> Path:
    integration = INTEGRATION_SPRITES / name
    return integration if integration.is_file() else SPRITES / name

MANIFESTS = (
    "weapon_ar2.txt",
    "weapon_big_cock.txt",
    "weapon_displacer.txt",
    "weapon_grapple.txt",
    "weapon_gravgun.txt",
    "weapon_knife.txt",
    "weapon_m249.txt",
    "weapon_shockrifle.txt",
    "weapon_gateofbabylon.txt",
)

# These sheets are not shipped in Gunmod's Android PAK; they are standard
# Half-Life/Valve HUD assets and must be provided by the installed base game.
BASE_GAME_SHEETS = {
    "320hud1",
    "320hud2",
    "640hud1",
    "640hud4",
    "640hud7",
    "crosshairs",
    "crowbar",
}


def parse_manifest(path: Path) -> tuple[int, list[tuple[str, int, str, int, int, int, int]]]:
    records: list[tuple[str, int, str, int, int, int, int]] = []
    declared_count: int | None = None

    for raw_line in path.read_text(encoding="ascii").splitlines():
        line = raw_line.split("//", 1)[0].strip()
        if not line:
            continue
        fields = line.split()
        if declared_count is None:
            if len(fields) != 1:
                raise ValueError(f"{path.name}: invalid sprite-count header: {raw_line}")
            declared_count = int(fields[0], 10)
            continue
        if len(fields) != 7:
            raise ValueError(f"{path.name}: expected 7 fields, got {len(fields)}: {raw_line}")

        name, resolution_text, sprite, x_text, y_text, width_text, height_text = fields
        resolution = int(resolution_text, 10)
        x, y, width, height = map(int, (x_text, y_text, width_text, height_text))
        if resolution not in (320, 640):
            raise ValueError(f"{path.name}: unsupported resolution {resolution}")
        if min(x, y) < 0 or min(width, height) <= 0:
            raise ValueError(f"{path.name}: invalid sprite rectangle: {raw_line}")
        if "/" in sprite or "\\" in sprite or sprite.endswith(".spr"):
            raise ValueError(f"{path.name}: expected a sprite basename, got {sprite}")
        records.append((name, resolution, sprite, x, y, width, height))

    if declared_count is None:
        raise ValueError(f"{path.name}: missing sprite-count header")
    if declared_count != len(records):
        raise ValueError(
            f"{path.name}: header declares {declared_count} entries, found {len(records)}"
        )
    resolutions = {record[1] for record in records}
    if resolutions != {320, 640}:
        raise ValueError(f"{path.name}: expected both 320 and 640 entries, found {sorted(resolutions)}")
    return declared_count, records


def main() -> int:
    if not SPRITES.is_dir():
        raise SystemExit(f"Pinned Gunmod sprite directory is missing: {SPRITES}")

    pak_sheets = {path.stem for path in SPRITES.glob("*.spr")}
    missing_manifests = [name for name in MANIFESTS if not manifest_path(name).is_file()]
    if missing_manifests:
        raise SystemExit("Missing custom HUD manifests: " + ", ".join(missing_manifests))

    total_entries = 0
    used_pak: set[str] = set()
    used_base: set[str] = set()
    for name in MANIFESTS:
        count, records = parse_manifest(manifest_path(name))
        total_entries += count
        referenced = {record[2] for record in records}
        unresolved = referenced - pak_sheets - BASE_GAME_SHEETS
        if unresolved:
            raise SystemExit(f"{name}: unresolved sprite sheets: {', '.join(sorted(unresolved))}")
        used_pak.update(referenced & pak_sheets)
        used_base.update(referenced & BASE_GAME_SHEETS)
        print(f"OK: {name}: {count} entries; {len(referenced)} sprite sheets")

    print(f"OK: validated {len(MANIFESTS)} manifests and {total_entries} entries")
    print("Gunmod PAK sprite sheets: " + ", ".join(sorted(used_pak)))
    print("Half-Life base-game sprite sheets: " + ", ".join(sorted(used_base)))
    print("Runtime HUD rendering and resolution-specific visual parity remain unverified.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
