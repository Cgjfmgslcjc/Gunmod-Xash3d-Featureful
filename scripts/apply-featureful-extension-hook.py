#!/usr/bin/env python3
"""Apply temporary, narrowly-scoped Featureful game-DLL extension hooks.

The pinned SDK remains unchanged in Git. The Android build backs up both files,
applies these callbacks only for the native build, and restores the exact source
files before its SDK integrity check.
"""
from __future__ import annotations

import sys
from pathlib import Path


def apply_hook(
    path: Path,
    declaration_marker: str,
    declaration: str,
    call_marker: str,
    call: str,
    callback_name: str,
) -> None:
    source = path.read_text(encoding="utf-8")
    has_decl = callback_name in source
    has_call = call_marker.strip() in source and call.strip() in source
    if has_decl and has_call:
        print(f"{path.name}: {callback_name} already applied")
        return
    if has_decl or has_call:
        raise SystemExit(f"{path}: incomplete {callback_name} hook; refusing to modify it")
    if source.count(declaration_marker) != 1:
        raise SystemExit(f"{path}: could not uniquely locate declaration anchor")
    if source.count(call_marker) != 1:
        raise SystemExit(f"{path}: could not uniquely locate call anchor")
    source = source.replace(declaration_marker, declaration_marker + declaration, 1)
    source = source.replace(call_marker, call + call_marker, 1)
    path.write_text(source, encoding="utf-8")
    print(f"{path.name}: applied {callback_name}")


if len(sys.argv) != 3:
    raise SystemExit(
        "usage: apply-featureful-extension-hook.py "
        "<Featureful>/dlls/player.cpp <Featureful>/dlls/multiplay_gamerules.cpp"
    )

player_cpp = Path(sys.argv[1])
multiplay_cpp = Path(sys.argv[2])

apply_hook(
    player_cpp,
    '#include "error_collector.h"\\n',
    """\\n#ifdef GUNMOD_EXTENSION_BUILD
// Optional extension callback. The base SDK has no knowledge of Gunmod;
// external game-DLL overlays may provide this symbol when enabled.
void GameDLL_ExtensionImpulse101(CBasePlayer* player);
#endif
""",
    "\\t\\t gEvilImpulse101 = false;\\n".replace("\\t\\t ", "\\t\\t"),
    """\\t\\t// Let an external game-DLL extension add its own impulse-101 items.
#ifdef GUNMOD_EXTENSION_BUILD
\\t\\tGameDLL_ExtensionImpulse101(this);
#endif
""",
    "GameDLL_ExtensionImpulse101",
)

apply_hook(
    multiplay_cpp,
    '#include\\t"trains.h"\\n',
    """\\n#ifdef GUNMOD_EXTENSION_BUILD
// Optional extension callback for the non-Co-op multiplayer spawn loadout.
void GameDLL_ExtensionPlayerSpawn(CBasePlayer* player);
#endif
""",
    """\\tif( addDefault )
\\t{
\\t\\tif (g_modFeatures.IsWeaponEnabled(WEAPON_MEDKIT) && IsCoOp())
""",
    """#ifdef GUNMOD_EXTENSION_BUILD
\\tif (!IsCoOp())
\\t{
\\t\\tGameDLL_ExtensionPlayerSpawn(pPlayer);
\\t\\t// Gunmod supplies the non-Co-op loadout; do not duplicate
\\t\\t// Featureful's default crowbar/handgun/ammo grant below.
\\t\\taddDefault = false;
\\t}
#endif
""",
    "GameDLL_ExtensionPlayerSpawn",
)
