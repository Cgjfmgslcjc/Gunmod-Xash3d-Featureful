#!/usr/bin/env python3
from pathlib import Path
import sys

path = Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
if "GunmodApplyPhysicsFriction();" in text:
    raise SystemExit(0)
needle = "void StartFrame()\n{"
if needle not in text:
    raise SystemExit("Could not find Featureful StartFrame() in dlls/client.cpp")
text = text.replace(needle, "extern void GunmodApplyPhysicsFriction();\n\n" + needle + "\n\tGunmodApplyPhysicsFriction();", 1)
path.write_text(text, encoding="utf-8")
print("Installed Gunmod dynamic entity friction hook")
