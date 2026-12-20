#!/usr/bin/env python3
from pathlib import Path
import shutil
import sys

root = Path(sys.argv[1]).resolve()
repo = Path(__file__).resolve().parents[1]
targets = (
    (repo / "third_party/freevgui-xash-unicode-surface.cpp",
     root / "freevgui/platform/xash3d-fwgs/surface.cpp"),
    (repo / "third_party/freevgui-xash-unicode-support.h",
     root / "freevgui/platform/xash3d-fwgs/support.h"),
)
for source, target in targets:
    if not source.is_file() or not target.is_file():
        raise SystemExit(f"Missing Unicode VGUI patch input or target: {source} -> {target}")
    shutil.copyfile(source, target)
print("Installed temporary FreeVGUI Unicode glyph-cache patch")
