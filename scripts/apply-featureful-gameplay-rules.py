#!/usr/bin/env python3
"""Preserve Co-op and mp_allowmonsters rules across map transitions."""
from __future__ import annotations
import argparse
from pathlib import Path


def once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    if source.count(old) != 1:
        raise SystemExit(f"Could not uniquely locate {label} (found {source.count(old)})")
    return source.replace(old, new, 1)


def patch_multiplay(source: str) -> str:
    state = """static bool g_bGunmodTransitionRulesPending = false;
static bool g_bGunmodTransitionCoop = false;
static bool g_bGunmodTransitionAllowMonsters = false;
"""
    source = once(source,
        "static char g_changelevelName[cchMapNameMost];",
        "static char g_changelevelName[cchMapNameMost];\n#ifdef GUNMOD_EXTENSION_BUILD\n" + state.rstrip() + "\n#endif",
        "map transition globals")
    override_old = """\t\t\t\tconst char* name  = overrideCvar.name.c_str();
\t\t\t\tconst char* value = overrideCvar.value.c_str();
\t\t\t\tALERT(at_aiconsole, "Setting %s to %s\\n", name, value);
\t\t\t\tCVAR_SET_STRING(name, value);"""
    override_new = """\t\t\t\tconst char* name  = overrideCvar.name.c_str();
\t\t\t\tconst char* value = overrideCvar.value.c_str();
#ifdef GUNMOD_EXTENSION_BUILD
\t\t\t\t// Map configs may tune gameplay CVars, but must not replace the
\t\t\t\t// server-selected multiplayer mode while constructing Co-op rules.
\t\t\t\tif (FStrEq(name, "coop") || FStrEq(name, "deathmatch") ||
\t\t\t\t\tFStrEq(name, "mp_ctf") || FStrEq(name, "mp_zombie"))
\t\t\t\t{
\t\t\t\t\tALERT(at_aiconsole, "Ignoring map config override for server-selected mode CVar %s\\n", name);
\t\t\t\t\tcontinue;
\t\t\t\t}
#endif
\t\t\t\tALERT(at_aiconsole, "Setting %s to %s\\n", name, value);
\t\t\t\tCVAR_SET_STRING(name, value);"""
    source = once(source, override_old, override_new, "map-config mode CVar override guard")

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
    new = """#ifdef GUNMOD_EXTENSION_BUILD
\textern void GunmodModes_CapturePreGameConfigCoop();
\tGunmodModes_CapturePreGameConfigCoop();
#endif
\tALERT(at_console, "[COOPTRACE] before game.cfg dm=%d coop=%d cvar_dm=%g cvar_coop=%g\\\\n",
\t\t(int)gpGlobals->deathmatch, (int)gpGlobals->coop,
\t\tCVAR_GET_FLOAT("deathmatch"), CVAR_GET_FLOAT("coop"));
\tSERVER_COMMAND( "exec game.cfg\\n" );
\tSERVER_EXECUTE();
#ifdef GUNMOD_EXTENSION_BUILD
\textern void GunmodModes_RestorePreGameConfigCoop();
\tGunmodModes_RestorePreGameConfigCoop();
#endif
\tALERT(at_console, "[COOPTRACE] after game.cfg dm=%d coop=%d cvar_dm=%g cvar_coop=%g\\\\n",
\t\t(int)gpGlobals->deathmatch, (int)gpGlobals->coop,
\t\tCVAR_GET_FLOAT("deathmatch"), CVAR_GET_FLOAT("coop"));

#ifdef GUNMOD_EXTENSION_BUILD
\t// Restore the previous game mode only when a map transition snapshot exists.
\tALERT(at_console, "[CTFTRACE] before transition mode restore\\\\n");
\textern void Gunmod_RestoreTransitionRules();
\tGunmod_RestoreTransitionRules();
\tALERT(at_console, "[CTFTRACE] after transition mode restore dm=%d coop=%d ctf=%g\\\\n",
\t\t(int)gpGlobals->deathmatch, (int)gpGlobals->coop, CVAR_GET_FLOAT("mp_ctf"));
#endif

#ifdef GUNMOD_EXTENSION_BUILD
\tALERT(at_console, "[COOPTRACE] InstallGameRules inputs dm=%d coop=%d maxClients=%d cvar_dm=%g cvar_coop=%g\\\\n",
\t\t(int)gpGlobals->deathmatch, (int)gpGlobals->coop, (int)gpGlobals->maxClients,
\t\tCVAR_GET_FLOAT("deathmatch"), CVAR_GET_FLOAT("coop"));
\tif (gpGlobals->coop && gpGlobals->maxClients <= 1)
\t\tALERT(at_console, "[COOPTRACE] Co-op rules require maxplayers >= 2 before map spawn; current maxClients=%d\\\\n",
\t\t\t(int)gpGlobals->maxClients);
\t// Co-op must use Featureful's native multiplayer rules, not the Teamplay
\t// or Busters subclasses selected by their independent CVars.
\tif (!gpGlobals->deathmatch && gpGlobals->coop && gpGlobals->maxClients > 1)
\t{
\t\tg_teamplay = 0;
\t\tALERT(at_console, "[COOPTRACE] selecting native CHalfLifeMultiplay rules\\\\n");
\t\treturn new CHalfLifeMultiplay;
\t}
#endif

\tif( !gpGlobals->deathmatch"""
    return once(source, old, new, "InstallGameRules transition restore hook")


def patch_client(source: str) -> str:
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
    # Retain the old positional interface for the build script, but never
    # read or modify monsters.cpp/combat.cpp: corpse behavior is upstream.
    parser.add_argument("monsters_cpp", type=Path)
    parser.add_argument("multiplay_cpp", type=Path)
    parser.add_argument("gamerules_cpp", type=Path)
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("combat_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    paths = [args.game_cpp, args.game_h, args.multiplay_cpp, args.gamerules_cpp, args.client_cpp]
    transforms = [lambda source: source, lambda source: source,
                  patch_multiplay, patch_gamerules, patch_client]
    originals = [path.read_text(encoding="utf-8-sig") for path in paths]
    updated = [transform(source) for transform, source in zip(transforms, originals)]
    if args.check:
        if "npc_corpse_fade" in updated[0] or "npc_corpse_fade" in updated[1]:
            raise SystemExit("Obsolete npc_corpse_fade CVar must not be registered")
        print("OK: map-transition rules adapter only; Featureful corpse behavior remains untouched")
    else:
        for path, source in zip(paths, updated):
            path.write_text(source, encoding="utf-8")
        print("Applied map-transition rules adapter; Featureful corpse behavior remains upstream")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
