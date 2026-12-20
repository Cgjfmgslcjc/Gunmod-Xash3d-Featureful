#!/usr/bin/env python3
from pathlib import Path
import shutil, sys
root = Path(__file__).resolve().parents[1]
featureful = Path(sys.argv[1])
target = featureful / "freevgui/platform/posix/font.cpp"
header = featureful / "freevgui/platform/posix/stb_truetype.h"
if header.exists():
    raise SystemExit("Refusing to overwrite an existing FreeVGUI stb_truetype.h")
shutil.copyfile(root / "third_party/stb_truetype.h", header)
shutil.copyfile(root / "third_party/freevgui-posix-font.cpp", target)
print("Applied Android POSIX TrueType font backend (Roboto + stb_truetype)")
