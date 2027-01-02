#!/usr/bin/env python3
"""Select Gunmod's independent CTF GameRules before normal DM/Co-op rules."""
from pathlib import Path
import argparse

def transform(source: str) -> str:
    declaration = 'extern CGameRules* GunmodCTF_InstallGameRules();\n'
    coop_declaration = 'extern CGameRules* GunmodCoop_InstallGameRules();\n'
    zombie_declaration = 'extern CGameRules* GunmodZombie_InstallGameRules();\n'
    restore_declaration = 'extern void GunmodCTF_RestoreTeamList();\n'
    anchor = 'DLL_GLOBAL CGameRules *g_pGameRules = NULL;\n'
    if declaration not in source or coop_declaration not in source or restore_declaration not in source or zombie_declaration not in source:
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate the global GameRules definition in gamerules.cpp")
        insert = ""
        if declaration not in source:
            insert += declaration
        if coop_declaration not in source:
            insert += coop_declaration
        if restore_declaration not in source:
            insert += restore_declaration
        if zombie_declaration not in source:
            insert += zombie_declaration
        source = source.replace(anchor, insert + anchor, 1)

    hook = '''#ifdef GUNMOD_EXTENSION_BUILD
    // Apply the pre-game.cfg Co-op request before testing the active mode.
    // This is the single authoritative selector for Zombie, CTF and Co-op.
    extern void GunmodModes_Register();
    extern void GunmodModes_ApplyPendingBeforeGameRules();
    extern void GunmodModes_EnforceExclusive();
    GunmodModes_Register();
    GunmodModes_ApplyPendingBeforeGameRules();
    GunmodModes_EnforceExclusive();
    ALERT(at_console, "[GunmodMode] selector coop=%g mp_coop=%g dm=%d zombie=%g ctf=%g\\n",
        CVAR_GET_FLOAT("coop"), CVAR_GET_FLOAT("mp_gunmod_coop"),
        (int)gpGlobals->deathmatch, CVAR_GET_FLOAT("mp_zombie"), CVAR_GET_FLOAT("mp_ctf"));
    // Zombie Infection has priority over ordinary deathmatch and CTF.
    if (CVAR_GET_FLOAT("mp_zombie") != 0.0f)
    {
        ALERT(at_console, "Gunmod Zombie: selecting independent infection GameRules.\\n");
        return GunmodZombie_InstallGameRules();
    }
    if (gpGlobals->deathmatch && !gpGlobals->coop && CVAR_GET_FLOAT("mp_ctf") != 0.0f)
    {
        ALERT(at_console, "[CTFTRACE] entering CTF rules factory\\n");
        CGameRules* ctfRules = GunmodCTF_InstallGameRules();
        ALERT(at_console, "[CTFTRACE] CTF rules factory returned\\n");
        return ctfRules;
    }

    // Co-op owns a separate Gunmod GameRules class and bypasses Featureful's
    // stock mode selector entirely, following the CTF/Zombie factory pattern.
    if (CVAR_GET_FLOAT("coop") != 0.0f || CVAR_GET_FLOAT("mp_gunmod_coop") != 0.0f)
    {
        ALERT(at_console, "[GunmodMode] selecting Featureful Co-op rules directly\\n");
        CVAR_SET_STRING("coop", "1");
        CVAR_SET_STRING("deathmatch", "0");
        CVAR_SET_STRING("mp_ctf", "0");
        CVAR_SET_STRING("mp_zombie", "0");
        gpGlobals->coop = 1;
        gpGlobals->deathmatch = 0;
        GunmodCTF_RestoreTeamList();
        g_teamplay = 0;
        return GunmodCoop_InstallGameRules();
    }

    ALERT(at_console, "[CTFTRACE] CTF not selected; restoring CTF globals\\n");
    GunmodCTF_RestoreTeamList();
#endif
'''
    # Featureful's stock selector historically required maxClients > 1
    # before honoring coop. Remove that client-count gate so coop 1 is valid
    # for local/single-client servers as well.
    stock_coop_gate = "if( !gpGlobals->deathmatch && !(gpGlobals->coop && gpGlobals->maxClients > 1) )"
    unrestricted_coop_gate = "if( !gpGlobals->deathmatch && !gpGlobals->coop )"
    if stock_coop_gate in source:
        source = source.replace(stock_coop_gate, unrestricted_coop_gate, 1)
    elif unrestricted_coop_gate not in source:
        raise SystemExit("Could not locate Featureful's stock maxClients Co-op gate")

    # Also update a previously generated selector when the adapter is rerun.
    old_selector = 'if (CVAR_GET_FLOAT("mp_gunmod_coop") != 0.0f)'
    new_selector = 'if (CVAR_GET_FLOAT("coop") != 0.0f || CVAR_GET_FLOAT("mp_gunmod_coop") != 0.0f)'
    source = source.replace(old_selector, new_selector, 1)

    # The audit may run after the build pipeline has already patched
    # this same upstream checkout. Make the adapter safely idempotent.
    if ("GunmodModes_ApplyPendingBeforeGameRules();" in source and
        "return GunmodCoop_InstallGameRules();" in source and
        "GunmodZombie_InstallGameRules();" in source):
        return source

    # Place CTF selection after the transition restore call. Match the call
    # itself rather than a whole formatted block so diagnostics/comments in
    # the gameplay patch cannot break this patch's insertion point.
    selector_marker = "// CTF selection must run after the previous map's transition snapshot is"
    if selector_marker in source:
        selector_start = source.rfind("#ifdef GUNMOD_EXTENSION_BUILD", 0, source.index(selector_marker))
        selector_end = source.index("#endif", source.index(selector_marker)) + len("#endif")
        source = source[:selector_start] + source[selector_end:]
    restore_call = "\tGunmod_RestoreTransitionRules();"
    if source.count(restore_call) == 1:
        restore_end = source.index("#endif", source.index(restore_call)) + len("#endif")
    elif source.count(restore_call) == 0:
        # Keep the transition restore barrier directly after game.cfg execution,
        # even if this build path has not run the gameplay-rules adapter yet.
        execute_call = "\tSERVER_EXECUTE();"
        if source.count(execute_call) != 1:
            raise SystemExit("Could not locate SERVER_EXECUTE in InstallGameRules for the transition restore barrier")
        restore_block = """\n#ifdef GUNMOD_EXTENSION_BUILD
    extern void Gunmod_RestoreTransitionRules();
    Gunmod_RestoreTransitionRules();
#endif"""
        execute_end = source.index(execute_call) + len(execute_call)
        source = source[:execute_end] + restore_block + source[execute_end:]
        restore_end = source.index("#endif", source.index(restore_call)) + len("#endif")
    else:
        raise SystemExit("Found duplicate transition restore calls in InstallGameRules")
    source = source[:restore_end] + "\n\n" + hook.rstrip() + source[restore_end:]

    if source.count(declaration) != 1 or source.count(coop_declaration) != 1 or source.count(restore_declaration) != 1 or source.count(zombie_declaration) != 1 or source.count(hook) != 1:
        raise SystemExit("Gunmod multiplayer GameRules selection hook is not unique")
    coop_selector = "return GunmodCoop_InstallGameRules()"
    if coop_selector not in hook:
        raise SystemExit("Independent Gunmod Co-op GameRules selector is missing")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("gamerules_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.gamerules_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: mp_zombie and mp_ctf select independent Gunmod GameRules before stock mode selection")
    else:
        args.gamerules_cpp.write_text(updated, encoding="utf-8")
        print("Applied Gunmod CTF GameRules selection")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
