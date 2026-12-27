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
        'cvar_t allowmonsters\t= { "mp_allowmonsters","0", FCVAR_SERVER };\ncvar_t npc_corpse_fade = { "npc_corpse_fade", "1", FCVAR_SERVER };\ncvar_t gunmod_protect_coop_rules = { "gunmod_protect_coop_rules", "1", FCVAR_SERVER };',
        "mp_allowmonsters declaration")
    source = once(source,
        '\tCVAR_REGISTER( &allowmonsters );',
        '\tCVAR_REGISTER( &allowmonsters );\n\tCVAR_REGISTER( &npc_corpse_fade );\n\tCVAR_REGISTER( &gunmod_protect_coop_rules );',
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
"""
    source = once(source,
        "static char g_changelevelName[cchMapNameMost];",
        "static char g_changelevelName[cchMapNameMost];\n#ifdef GUNMOD_EXTENSION_BUILD\n" + state.rstrip() + "\n#endif",
        "map transition globals")
    restore = """#ifdef GUNMOD_EXTENSION_BUILD
void Gunmod_RestoreTransitionRules()
{
    if (!g_bGunmodTransitionRulesPending)
        return;

    gpGlobals->coop = g_bGunmodTransitionCoop ? 1 : 0;
    CVAR_SET_STRING("coop", g_bGunmodTransitionCoop ? "1" : "0");
    CVAR_SET_STRING("mp_allowmonsters", g_bGunmodTransitionAllowMonsters ? "1" : "0");
}

void Gunmod_CompleteTransitionRulesRestore()
{
    Gunmod_RestoreTransitionRules();
    g_bGunmodTransitionRulesPending = false;
}
#endif
"""
    state_block = "#ifdef GUNMOD_EXTENSION_BUILD\n" + state.rstrip() + "\n#endif"
    source = once(source, state_block, state_block + "\n\n" + restore.rstrip(),
                  "transition restore function insertion")
    before_signature = "void CHalfLifeMultiplay::BeforeChangeLevel(const char *nextMap)\n{"
    before_state = """#ifdef GUNMOD_EXTENSION_BUILD
    g_bGunmodTransitionCoop = gpGlobals->coop != 0;
    g_bGunmodTransitionAllowMonsters = allowmonsters.value != 0.0f;
    g_bGunmodTransitionRulesPending = true;
#endif
"""
    if before_state not in source:
        source = once(source, before_signature, before_signature + "\n" + before_state,
                      "CHalfLifeMultiplay::BeforeChangeLevel")
    return source

def patch_gamerules(source: str) -> str:
    old = """\tSERVER_COMMAND( "exec game.cfg\\n" );
\tSERVER_EXECUTE();

\tif( !gpGlobals->deathmatch"""
    new = """\tSERVER_COMMAND( "exec game.cfg\\n" );
\tSERVER_EXECUTE();

#ifdef GUNMOD_EXTENSION_BUILD
\t// Restore transition rules before InstallGameRules selects single/multiplayer rules.
\textern void Gunmod_RestoreTransitionRules();
	// Keep Coop enabled before selecting the game-rules implementation.
\tif (CVAR_GET_FLOAT("gunmod_protect_coop_rules") != 0.0f)
\t{
\t\tgpGlobals->coop = 1;
\t\tCVAR_SET_STRING("coop", "1");
\t\tCVAR_SET_STRING("mp_allowmonsters", "1");
\t}
\t
\tGunmod_RestoreTransitionRules();
#endif

\tif( !gpGlobals->deathmatch"""
    return once(source, old, new, "InstallGameRules transition restore hook")

def patch_client(source: str) -> str:
    # The engine may finish applying server cvars after ServerActivate.
    # Restore on the first game frame, then clear the one-shot transition snapshot.
    hook = """void StartFrame()
{
#ifdef GUNMOD_EXTENSION_BUILD
    extern void Gunmod_CompleteTransitionRulesRestore();
    Gunmod_CompleteTransitionRulesRestore();

    if (CVAR_GET_FLOAT("gunmod_protect_coop_rules") != 0.0f)
    {
        if (gpGlobals->coop != 1)
        {
            gpGlobals->coop = 1;
            CVAR_SET_STRING("coop", "1");
        }
        if (CVAR_GET_FLOAT("mp_allowmonsters") != 1.0f)
            CVAR_SET_STRING("mp_allowmonsters", "1");
    }
#endif
"""
    return once(source, "void StartFrame()\n{", hook,
                "first-frame transition-rule restore")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("game_cpp", type=Path)
    parser.add_argument("game_h", type=Path)
    parser.add_argument("monsters_cpp", type=Path)
    parser.add_argument("multiplay_cpp", type=Path)
    parser.add_argument("gamerules_cpp", type=Path)
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    paths = [args.game_cpp, args.game_h, args.monsters_cpp, args.multiplay_cpp, args.gamerules_cpp, args.client_cpp]
    transforms = [patch_game_cpp, patch_game_h, patch_monsters, patch_multiplay, patch_gamerules, patch_client]
    originals = [p.read_text(encoding="utf-8-sig") for p in paths]
    updated = [fn(text) for fn, text in zip(transforms, originals)]
    if args.check:
        print("OK: pre-InstallGameRules and first-StartFrame transition restore hooks can be applied")
    else:
        for path, text in zip(paths, updated):
            path.write_text(text, encoding="utf-8")
        print("Applied pre-InstallGameRules and first-StartFrame coop/mp_allowmonsters restore plus npc_corpse_fade rules")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
