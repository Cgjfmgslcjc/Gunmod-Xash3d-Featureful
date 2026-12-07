#!/usr/bin/env python3
"""Audit literal resource references in the pinned Gunmod source tree.

This is an inventory tool, not a missing-file failure: resources absent from
Gunmod's Android PAK may be supplied by the Half-Life base game, Xash3D, a map,
or runtime-generated content. The report keeps those categories unresolved
instead of incorrectly treating every non-PAK reference as a missing asset.
"""
from __future__ import annotations

import argparse
import json
import re
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
PAK_ROOT = GUNMOD / "android" / "pak"
INTEGRATION_ASSETS = ROOT / "port" / "gunmod" / "assets"
SOURCE_SUFFIXES = {
    ".c", ".cc", ".cpp", ".h", ".hpp", ".inl", ".qc", ".qci",
    ".txt", ".cfg", ".rc", ".json", ".fgd", ".ent",
}
RESOURCE_RE = re.compile(
    r"""(?P<path>(?:models|sound|sprites|events|gfx|maps|scripts|resource)/[A-Za-z0-9_./+() -]+)""",
    re.IGNORECASE,
)
DYNAMIC_TOKENS = ("%", "$", "{", "}", "\\", "..")


def normalized(path: str) -> str:
    return path.strip().strip('"').replace("\\", "/").lower()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="emit machine-readable JSON")
    args = parser.parse_args()

    if not GUNMOD.is_dir() or not PAK_ROOT.is_dir():
        raise SystemExit("Pinned Gunmod submodule or android/pak directory is unavailable")

    found: dict[str, set[str]] = defaultdict(set)
    dynamic: list[dict[str, str]] = []
    scanned = 0

    for source in GUNMOD.rglob("*"):
        if not source.is_file() or source.suffix.lower() not in SOURCE_SUFFIXES:
            continue
        if PAK_ROOT in source.parents or ".git" in source.parts:
            continue
        try:
            text = source.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        scanned += 1
        rel = source.relative_to(GUNMOD).as_posix()
        for match in RESOURCE_RE.finditer(text):
            asset = normalized(match.group("path"))
            if any(token in asset for token in DYNAMIC_TOKENS):
                dynamic.append({"source": rel, "reference": asset})
                continue
            found[asset].add(rel)

    pak_files = {
        p.relative_to(PAK_ROOT).as_posix().lower()
        for p in PAK_ROOT.rglob("*") if p.is_file()
    }
    if INTEGRATION_ASSETS.is_dir():
        pak_files.update(
            p.relative_to(INTEGRATION_ASSETS).as_posix().lower()
            for p in INTEGRATION_ASSETS.rglob("*") if p.is_file()
        )
    in_pak = sorted(asset for asset in found if asset in pak_files)
    external = sorted(asset for asset in found if asset not in pak_files)

    report = {
        "pinned_source": "nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1",
        "source_files_scanned": scanned,
        "unique_literal_references": len(found),
        "references_in_android_pak": len(in_pak),
        "references_not_in_android_pak": len(external),
        "dynamic_or_nonliteral_references": len(dynamic),
        "in_android_pak": [
            {"path": asset, "referenced_by": sorted(found[asset])}
            for asset in in_pak
        ],
        "not_in_android_pak_unclassified": [
            {"path": asset, "referenced_by": sorted(found[asset])}
            for asset in external
        ],
        "dynamic_or_nonliteral": dynamic,
        "interpretation": (
            "Not-in-PAK references are unclassified, not automatically missing: "
            "they may belong to the Half-Life base game, Xash3D, maps, or runtime content."
        ),
    }

    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        print(f"Scanned source files: {scanned}")
        print(f"Unique literal resource references: {len(found)}")
        print(f"Present in Gunmod Android PAK: {len(in_pak)}")
        print(f"Not in Android PAK (needs classification): {len(external)}")
        print(f"Dynamic/nonliteral references: {len(dynamic)}")
        print("\nNot in Android PAK (not necessarily missing):")
        for asset in external:
            print(f"  {asset}")
            for source in sorted(found[asset]):
                print(f"    <- {source}")
        if dynamic:
            print("\nDynamic/nonliteral references:")
            for item in dynamic:
                print(f"  {item['reference']} <- {item['source']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
