#!/usr/bin/env python3
"""Inventory actual map/config payloads and map-resource references in pinned Gunmod."""
from __future__ import annotations
import argparse
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
PAK = GUNMOD / "android" / "pak"
MAP_SUFFIXES = {".bsp", ".map", ".rmf", ".wad", ".nav"}
CONFIG_SUFFIXES = {".cfg", ".res", ".ent", ".fgd", ".json"}
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".inl", ".qc", ".qci", ".cfg", ".res", ".ent", ".fgd", ".json"}
MAP_REFERENCE = re.compile(r"""(?P<path>(?:maps|mapsrc|resource)/[A-Za-z0-9_./+() -]+)""", re.I)
SKIP_PARTS = {".git", "build", "cmake-build-debug"}

def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    if not GUNMOD.is_dir() or not PAK.is_dir():
        raise SystemExit("Pinned Gunmod source or android/pak directory is unavailable")

    payloads = []
    references = {}
    scanned = 0
    for path in GUNMOD.rglob("*"):
        if not path.is_file() or any(part in SKIP_PARTS for part in path.parts):
            continue
        rel = path.relative_to(GUNMOD).as_posix()
        if rel.startswith("android/pak/"):
            continue
        suffix = path.suffix.lower()
        if suffix in MAP_SUFFIXES | CONFIG_SUFFIXES:
            payloads.append({
                "path": rel,
                "kind": "map-or-map-resource" if suffix in MAP_SUFFIXES else "configuration-or-entity-definition",
                "bytes": path.stat().st_size,
                "sha256": digest(path),
            })
        if suffix in SOURCE_SUFFIXES:
            try:
                source = path.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            scanned += 1
            for match in MAP_REFERENCE.finditer(source):
                key = match.group("path").replace("\\\\", "/").lower()
                references.setdefault(key, set()).add(rel)

    pak_names = {p.relative_to(PAK).as_posix().lower() for p in PAK.rglob("*") if p.is_file()}
    for item in payloads:
        item["also_in_android_pak"] = item["path"].lower() in pak_names

    report = {
        "pinned_source": "nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1",
        "source_files_scanned_for_map_refs": scanned,
        "payloads": sorted(payloads, key=lambda x: x["path"].lower()),
        "map_resource_references": [
            {"path": key, "referenced_by": sorted(value)}
            for key, value in sorted(references.items())
        ],
        "summary": {
            "map_and_resource_payloads": sum(x["kind"] == "map-or-map-resource" for x in payloads),
            "config_and_entity_payloads": sum(x["kind"] == "configuration-or-entity-definition" for x in payloads),
            "map_resource_references": len(references),
        },
        "interpretation": "An absent BSP/WAD/nav/map source may be supplied separately by the user/map pack; source references alone do not prove a missing runtime asset.",
    }
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        print("Gunmod map/config payload inventory")
        print(json.dumps(report["summary"], ensure_ascii=False))
        for item in report["payloads"]:
            print(f"{item['kind']}: {item['path']} ({item['bytes']} bytes)")
        for item in report["map_resource_references"]:
            print(f"map reference: {item['path']} <- {', '.join(item['referenced_by'])}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
