#!/usr/bin/env python3
"""Preserve gameplay rules across map transitions and configure NPC corpse fading."""
from __future__ import annotations
import argparse
from pathlib import Path

def once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    if source.count(old) != 1:
        raise SystemExit(f"Could not uniquely locate {label} (found {source.count(old)})")
    return source.replace(old, new, 1)

def patch_game_cpp(source: str) -> str:
    source = once(source,
        'cvar_t allowmonsters\t= { "mp_allowmonsters","0", FCVAR_SERVER };',
        'cvar_t allowmonsters\t= { "mp_allowmonsters","0", FCVAR_SERVER };\ncvar_t npc_corpse_fade = { "npc_corpse_fade", "1", FCVAR_SERVER };',
        "mp_allowmonsters declaration")
    source = once(source,
        '\tCVAR_REGISTER( &allowmonsters );',
        '\tCVAR_REGISTER( &allowmonsters );\n\tCVAR_REGISTER( &npc_corpse_fade );',
        "mp_allowmonsters registration")
    return source

def patch_game_h(source: str) -> str:
    return once(source,
        "extern cvar_t allowmonsters;",
        "extern cvar_t allowmonsters;\nextern cvar_t npc_corpse_fade;",
        "allowmonsters declaration in game.h")

def patch_monsters(source: str) -> str:
    old = """bool CBaseMonster::ShouldFadeOnDeath()
{
\t// if flagged to fade out or I have an owner (I came from a monster spawner)
\tif( ( pev->spawnflags & SF_MONSTER_FADECORPSE ) || !FNullEnt( pev->owner ) )
\t\treturn true;

\treturn false;
}"""
    new = """bool CBaseMonster::ShouldFadeOnDeath()
{
\t// 0: never fade NPC corpses; 1: fade only in multiplayer; 2+: fade in all modes.
\tif (npc_corpse_fade.value <= 0.0f)
\t\treturn false;

\tif (npc_corpse_fade.value < 2.0f &&
\t\t!(gpGlobals->deathmatch || (gpGlobals->coop && gpGlobals->maxClients > 1)))
\t\treturn false;

\treturn true;
}"""
    return once(source, old, new, "CBaseMonster::ShouldFadeOnDeath")

def patch_multiplay(source: str) -> str:
    state = """static bool g_bGunmodTransitionRulesPending = false;
static bool g_bGunmodTransitionCoop = false;
static bool g_bGunmodTransitionAllowMonsters = false;
static char g_szGunmodTransitionMap[cchMapNameMost] = {0};
"""
    source = once(source,
        "static char g_changelevelName[cchMapNameMost];",
        "static char g_changelevelName[cchMapNameMost];\n#ifdef GUNMOD_EXTENSION_BUILD\n" + state.rstrip() + "\n#endif",
        "map transition globals")
    old_iscoop = """bool CHalfLifeMultiplay::IsCoOp()
{
\treturn gpGlobals->coop ? true : false;
}"""
    new_iscoop = """bool CHalfLifeMultiplay::IsCoOp()
{
#ifdef GUNMOD_EXTENSION_BUILD
\t// Featureful/engine map initialization can reset these server rules.
\t// Restore them once the requested destination map is active.
\tif (g_bGunmodTransitionRulesPending &&
\t\tFStrEq(STRING(gpGlobals->mapname), g_szGunmodTransitionMap))
\t{
\t\tgpGlobals->coop = g_bGunmodTransitionCoop ? 1 : 0;
\t\tCVAR_SET("coop", g_bGunmodTransitionCoop ? "1" : "0");
\t\tCVAR_SET("mp_allowmonsters", g_bGunmodTransitionAllowMonsters ? "1" : "0");
\t\tg_bGunmodTransitionRulesPending = false;
\t\tg_szGunmodTransitionMap[0] = 0;
\t}
#endif
\treturn gpGlobals->coop ? true : false;
}"""
    source = once(source, old_iscoop, new_iscoop, "CHalfLifeMultiplay::IsCoOp")
    old_before = """void CHalfLifeMultiplay::BeforeChangeLevel(const char *nextMap)
{
\tif (IsCoOp() && keepinventory.value)"""
    new_before = """void CHalfLifeMultiplay::BeforeChangeLevel(const char *nextMap)
{
#ifdef GUNMOD_EXTENSION_BUILD
\tg_bGunmodTransitionCoop = gpGlobals->coop != 0;
\tg_bGunmodTransitionAllowMonsters = allowmonsters.value != 0.0f;
\tstrncpy(g_szGunmodTransitionMap, nextMap, sizeof(g_szGunmodTransitionMap) - 1);
\tg_szGunmodTransitionMap[sizeof(g_szGunmodTransitionMap) - 1] = 0;
\tg_bGunmodTransitionRulesPending = g_szGunmodTransitionMap[0] != 0;
#endif
\tif (IsCoOp() && keepinventory.value)"""
    source = once(source, old_before, new_before, "CHalfLifeMultiplay::BeforeChangeLevel")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("game_cpp", type=Path)
    parser.add_argument("game_h", type=Path)
    parser.add_argument("monsters_cpp", type=Path)
    parser.add_argument("multiplay_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    paths = [args.game_cpp, args.game_h, args.monsters_cpp, args.multiplay_cpp]
    transforms = [patch_game_cpp, patch_game_h, patch_monsters, patch_multiplay]
    originals = [p.read_text(encoding="utf-8-sig") for p in paths]
    updated = [fn(text) for fn, text in zip(transforms, originals)]
    if args.check:
        print("OK: map-transition rules and npc_corpse_fade hooks can be applied")
    else:
        for path, text in zip(paths, updated):
            path.write_text(text, encoding="utf-8")
        print("Applied persistent coop/mp_allowmonsters and npc_corpse_fade rules")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
