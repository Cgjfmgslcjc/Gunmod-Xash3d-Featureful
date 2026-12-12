#!/usr/bin/env python3
"""Apply the small, temporary Featureful game-DLL extension hook.

The pinned SDK remains unchanged in Git. The Android build backs up player.cpp,
applies this hook only for the native build, and restores the exact source file
before its integrity check.
"""
from __future__ import annotations

import sys
from pathlib import Path

if len(sys.argv) != 2:
    raise SystemExit("usage: apply-featureful-extension-hook.py <Featureful>/dlls/player.cpp")

path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8")

declaration = """\n#ifdef GUNMOD_EXTENSION_BUILD
// Optional extension callback. The base SDK has no knowledge of Gunmod;
// external game-DLL overlays may provide this symbol when enabled.
void GameDLL_ExtensionImpulse101(CBasePlayer* player);
#endif
"""
call = """\t\t// Let an external game-DLL extension add its own impulse-101 items.
#ifdef GUNMOD_EXTENSION_BUILD
\t\tGameDLL_ExtensionImpulse101(this);
#endif
"""

decl_marker = '#include "error_collector.h"\n'
call_marker = "\t\tgEvilImpulse101 = false;\n"

has_decl = "void GameDLL_ExtensionImpulse101(CBasePlayer* player);" in source
has_call = "GameDLL_ExtensionImpulse101(this);" in source
if has_decl and has_call:
    print("Featureful impulse-101 extension hook is already applied")
    raise SystemExit(0)
if has_decl or has_call:
    raise SystemExit("Featureful player.cpp contains an incomplete extension hook; refusing to modify it")
if source.count(decl_marker) != 1:
    raise SystemExit("Could not uniquely locate Featureful player.cpp include anchor")
if source.count(call_marker) != 1:
    raise SystemExit("Could not uniquely locate Featureful impulse-101 completion anchor")

source = source.replace(decl_marker, decl_marker + declaration, 1)
source = source.replace(call_marker, call + call_marker, 1)
path.write_text(source, encoding="utf-8")
print("Applied temporary GameDLL_ExtensionImpulse101 hook")
