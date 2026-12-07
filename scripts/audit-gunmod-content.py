#!/usr/bin/env python3
"""Inventory Gunmod maps and configuration content and classify Android delivery."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
PAK = GUNMOD / "android" / "pak"
MAP_SUFFIXES = {".bsp", ".map", ".rmf"}
CONFIG_SUFFIXES = {".cfg", ".rc", ".res", ".txt", ".ent", ".fgd", ".json"}
SKIP_PARTS = {".git", "build", "cmake-build-debug"}

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    if not GUNMOD.is_dir() or not PAK.is_dir():
        raise SystemExit("Pinned Gunmod source or android/pak directory is unavailable")

    pak_files = {p.relative_to(PAK).as_posix().lower(): p for p in PAK.rglob("*") if p.is_file()}
    maps, configs = [], []
    for path in GUNMOD.rglob("*"):
        if not path.is_file() or any(part in SKIP_PARTS for part in path.parts):
            continue
        suffix = path.suffix.lower()
        if suffix not in MAP_SUFFIXES | CONFIG_SUFFIXES:
            continue
        rel = path.relative_to(GUNMOD).as_posix()
        if rel.startswith("android/pak/"):
            continue
        category = "map" if suffix in MAP_SUFFIXES else "config"
        record = {
            "path": rel,
            "category": category,
            "bytes": path.stat().st_size,
            "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            "in_android_pak": rel.removeprefix("android/pak/").lower() in pak_files,
            "delivery": "external-map-or-game-data" if category == "map" else "source-config-needs-packaging-review",
        }
        (maps if category == "map" else configs).append(record)

    report = {
        "pinned_source": "nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1",
        "maps": sorted(maps, key=lambda x: x["path"].lower()),
        "configs": sorted(configs, key=lambda x: x["path"].lower()),
        "summary": {"maps": len(maps), "configs": len(configs),
                    "maps_in_android_pak": sum(x["in_android_pak"] for x in maps),
                    "configs_in_android_pak": sum(x["in_android_pak"] for x in configs)},
    }
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        print("Gunmod map/config inventory")
        print(json.dumps(report["summary"], ensure_ascii=False))
        for section in ("maps", "configs"):
            print(f"\\n{section.upper()}:")
            for item in report[section]:
                print(f"  {item['path']} [{item['bytes']} bytes] - {item['delivery']}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
