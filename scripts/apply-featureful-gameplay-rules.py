#!/usr/bin/env python3
"""Preserve gameplay rules across map transitions and permanently retain NPC corpses."""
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
    # NPC corpse fading is deliberately not exposed as a CVar: it is disabled
    # unconditionally so no map config or server setting can re-enable it.
    return source

def patch_game_h(source: str) -> str:
    return source

def patch_monsters(source: str) -> str:
    old = """bool CBaseMonster::ShouldFadeOnDeath()
{
	// if flagged to fade out or I have an owner (I came from a monster spawner)
	if( ( pev->spawnflags & SF_MONSTER_FADECORPSE ) || !FNullEnt( pev->owner ) )
		return true;

	return false;
}"""
    new = """bool CBaseMonster::ShouldFadeOnDeath()
{
	// Preserve Featureful's corpse cleanup in multiplayer, but never fade
	// single-player NPC corpses (including monsters created by map spawners).
	if (!gpGlobals->deathmatch && !gpGlobals->coop)
		return false;

	// if flagged to fade out or I have an owner (I came from a monster spawner)
	if( ( pev->spawnflags & SF_MONSTER_FADECORPSE ) || !FNullEnt( pev->owner ) )
		return true;

	return false;
}"""
    source = once(source, old, new, "CBaseMonster::ShouldFadeOnDeath")
    return once(source,
        "if (g_modFeatures.DoorsFadeCorpsesWhenBlocked())",
        "if (g_modFeatures.DoorsFadeCorpsesWhenBlocked() && ShouldFadeOnDeath())",
        "single-player corpse protection in HandleDoorBlockage")

def patch_combat(source: str) -> str:
    old = """void CBaseMonster::FadeMonster()
{
	StopAnimation();
	pev->velocity = g_vecZero;
	pev->movetype = MOVETYPE_NONE;
	pev->avelocity = g_vecZero;
	pev->animtime = gpGlobals->time;
	pev->effects |= EF_NOINTERP;
	SUB_StartFadeOut();
}"""
    new = """void CBaseMonster::FadeMonster()
{
	// Freeze every corpse. Multiplayer still uses Featureful's normal
	// fade/removal policy; single-player ShouldFadeOnDeath() always returns false.
	StopAnimation();
	pev->velocity = g_vecZero;
	pev->movetype = MOVETYPE_NONE;
	pev->avelocity = g_vecZero;
	pev->animtime = gpGlobals->time;
	pev->effects |= EF_NOINTERP;

	if (ShouldFadeOnDeath())
		SUB_StartFadeOut();
}"""
    return once(source, old, new, "CBaseMonster::FadeMonster")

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

    // Explicit CTF activation overrides the previous map's Co-op snapshot.
    // Otherwise the first StartFrame restore can turn coop back on after
    // CTF GameRules have already been selected.
    if (CVAR_GET_FLOAT("mp_ctf") != 0.0f)
    {
        gpGlobals->deathmatch = 1;
        gpGlobals->coop = 0;
        CVAR_SET_STRING("deathmatch", "1");
        CVAR_SET_STRING("coop", "0");
    }
    else
    {
        gpGlobals->coop = g_bGunmodTransitionCoop ? 1 : 0;
        CVAR_SET_STRING("coop", g_bGunmodTransitionCoop ? "1" : "0");
    }
    CVAR_SET_STRING("mp_allowmonsters", g_bGunmodTransitionAllowMonsters ? "1" : "0");
    g_bGunmodTransitionRulesPending = false;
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
    g_bGunmodTransitionCoop = !gpGlobals->deathmatch && gpGlobals->coop != 0;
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
    new = """\tALERT(at_console, "[CTFTRACE] InstallGameRules entered; executing game.cfg\\\\n");
\tSERVER_COMMAND( "exec game.cfg\\n" );
\tSERVER_EXECUTE();
\tALERT(at_console, "[CTFTRACE] game.cfg execution returned\\\\n");

#ifdef GUNMOD_EXTENSION_BUILD
\t// Restore the previous game mode only when a map transition snapshot exists.
\tALERT(at_console, "[CTFTRACE] before transition mode restore\\\\n");
\textern void Gunmod_RestoreTransitionRules();
\tGunmod_RestoreTransitionRules();
\tALERT(at_console, "[CTFTRACE] after transition mode restore dm=%d coop=%d ctf=%g\\\\n",
\t\t(int)gpGlobals->deathmatch, (int)gpGlobals->coop, CVAR_GET_FLOAT("mp_ctf"));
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
    parser.add_argument("combat_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    paths = [args.game_cpp, args.game_h, args.monsters_cpp, args.multiplay_cpp, args.gamerules_cpp, args.client_cpp, args.combat_cpp]
    transforms = [patch_game_cpp, patch_game_h, patch_monsters, patch_multiplay, patch_gamerules, patch_client, patch_combat]
    originals = [p.read_text(encoding="utf-8-sig") for p in paths]
    updated = [fn(text) for fn, text in zip(transforms, originals)]
    if args.check:
        monster_source = updated[2]
        combat_source = updated[6]
        fade_start = combat_source.find("void CBaseMonster::FadeMonster()")
        fade_end = combat_source.find("//=========================================================", fade_start)
        fade_body = combat_source[fade_start:fade_end] if fade_start >= 0 and fade_end >= 0 else ""
        if "bool CBaseMonster::ShouldFadeOnDeath()" not in monster_source or "!gpGlobals->deathmatch && !gpGlobals->coop" not in monster_source:
            raise SystemExit("Single-player NPC corpse fade policy is not disabled")
        if "SF_MONSTER_FADECORPSE" not in monster_source or "!FNullEnt( pev->owner )" not in monster_source:
            raise SystemExit("Featureful multiplayer corpse fade conditions were not preserved")
        if not fade_body or "if (ShouldFadeOnDeath())" not in fade_body or "SUB_StartFadeOut();" not in fade_body:
            raise SystemExit("CBaseMonster::FadeMonster does not respect the mode-specific corpse policy")
        if "npc_corpse_fade" in updated[0] or "npc_corpse_fade" in updated[1]:
            raise SystemExit("Obsolete npc_corpse_fade CVar must not be registered")
        print("OK: single-player NPC corpses remain permanently; multiplayer corpse fading is preserved")
    else:
        for path, text in zip(paths, updated):
            path.write_text(text, encoding="utf-8")
        print("Applied transition-only coop/mp_allowmonsters restore; single-player NPC corpses are permanent and multiplayer corpse fading is preserved")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
