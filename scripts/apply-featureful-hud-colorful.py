#!/usr/bin/env python3
"""Inject the server-authoritative HUD color update into Featureful player prediction."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: apply-featureful-hud-colorful.py player.cpp")

path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8")


def replace_once(text: str, anchor: str, replacement: str, label: str) -> str:
    count = text.count(anchor)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label}: found {count}")
    return text.replace(anchor, replacement, 1)


source = replace_once(
    source,
    '#include "player.h"\n',
    '#include "player.h"\n#include "gunmod_rules.h"\n',
    "player.h include",
)
source = replace_once(
    source,
    "void CBasePlayer::PreThink()\n{\n\tSetMovementMode();",
    "void CBasePlayer::PreThink()\n{\n\tSetMovementMode();\n\tGunmodHudColor_Update(this);",
    "CBasePlayer::PreThink movement setup",
)

path.write_text(source, encoding="utf-8")
print("Injected server-authoritative Gunmod HUD color update into CBasePlayer::PreThink")
