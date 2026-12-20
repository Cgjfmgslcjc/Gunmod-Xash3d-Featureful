#!/usr/bin/env python3
"""Prefer Featureful's scalable system fonts over optional bitmap VGUI atlases."""
from __future__ import annotations

import argparse
from pathlib import Path

OLD = 'g_CV_BitmapFonts = gEngfuncs.pfnRegisterVariable("bitmapfonts", "1", 0);'
NEW = 'g_CV_BitmapFonts = gEngfuncs.pfnRegisterVariable("bitmapfonts", "0", 0);'


def transform(source: str) -> str:
    if source.count(NEW) == 1 and OLD not in source:
        return source
    if source.count(OLD) != 1 or NEW in source:
        raise SystemExit("Featureful bitmapfonts default anchor is missing, duplicated, or modified")
    return source.replace(OLD, NEW, 1)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("scheme_manager_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.scheme_manager_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        print("OK: VGUI bitmap font atlases are opt-in; scalable font fallback is the default")
    else:
        args.scheme_manager_cpp.write_text(updated, encoding="utf-8")
        print("Set Featureful bitmapfonts default to 0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
