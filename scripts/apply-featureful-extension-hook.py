#!/usr/bin/env python3
"""Apply only the temporary non-Co-op multiplayer spawn extension hook."""
from __future__ import annotations
import sys
from pathlib import Path

if len(sys.argv) != 2:
    raise SystemExit("usage: apply-featureful-extension-hook.py <Featureful>/dlls/multiplay_gamerules.cpp")
path = Path(sys.argv[1])
marker = '#include\t"trains.h"\n'
declaration = """
#ifdef GUNMOD_EXTENSION_BUILD
void GameDLL_ExtensionPlayerSpawn(CBasePlayer* player);
#endif
"""
call_markers = (
    """\tif( addDefault )
\t{
\t\tif (g_modFeatures.IsWeaponEnabled(WEAPON_MEDKIT) && IsCoOp())
""",
    """\tif( addDefault )
\t{
\t\tif (g_modFeatures.IsWeaponEnabled(WEAPON_MEDKIT) && (IsCoOp() && !gpGlobals->deathmatch))
""",
)
call = """#ifdef GUNMOD_EXTENSION_BUILD
\tif (!IsCoOp() || gpGlobals->deathmatch)
\t{
\t\tGameDLL_ExtensionPlayerSpawn(pPlayer);
\t\taddDefault = false;
\t}
#endif
"""
source = path.read_text(encoding="utf-8")
if "GameDLL_ExtensionPlayerSpawn" in source and call.strip() in source:
    print("Multiplayer spawn hook already applied")
else:
    matches = [candidate for candidate in call_markers if candidate in source]
    if ("GameDLL_ExtensionPlayerSpawn" in source or source.count(marker) != 1 or
            len(matches) != 1 or source.count(matches[0]) != 1):
        raise SystemExit("Could not uniquely apply multiplayer spawn hook")
    source = source.replace(marker, marker + declaration, 1)
    source = source.replace(matches[0], call + matches[0], 1)
    path.write_text(source, encoding="utf-8")
    print("Applied multiplayer spawn hook")
