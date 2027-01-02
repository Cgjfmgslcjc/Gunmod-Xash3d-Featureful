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
    // CTF selection must run after the previous map's transition snapshot is
    // restored; Gunmod_RestoreTransitionRules gives explicit CTF activation
    // priority and clears that snapshot before returning.
    ALERT(at_console, "[CTFTRACE] CTF selector reached dm=%d coop=%d mp_ctf=%g\\n",
        (int)gpGlobals->deathmatch, (int)gpGlobals->coop, CVAR_GET_FLOAT("mp_ctf"));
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

    // Co-op must use the same pre-emptive GameRules selection strategy as
    // CTF and Zombie. Featureful's stock selector gates Co-op on maxClients,
    // which can incorrectly fall back to Deathmatch even after coop 1 and
    // gpGlobals have been restored. Select the existing Featureful Co-op
    // rules class directly; this bypasses only the selector gate, not rules.
    if (CVAR_GET_FLOAT("coop") != 0.0f || gpGlobals->coop)
    {
        ALERT(at_console, "[GunmodMode] selecting Featureful Co-op rules directly\\n");
        CVAR_SET_STRING("coop", "1");
        CVAR_SET_STRING("deathmatch", "0");
        CVAR_SET_STRING("mp_ctf", "0");
        CVAR_SET_STRING("mp_zombie", "0");
        gpGlobals->coop = 1;
        gpGlobals->deathmatch = 0;
        g_teamplay = 0;
        return GunmodCoop_InstallGameRules();
    }

    ALERT(at_console, "[CTFTRACE] CTF not selected; restoring CTF globals\\n");
    GunmodCTF_RestoreTeamList();
#endif
'''
    # Place CTF selection after the transition restore call. Match the call
    # itself rather than a whole formatted block so diagnostics/comments in
    # the gameplay patch cannot break this patch's insertion point.
    selector_marker = "// CTF selection must run after the previous map's transition snapshot is"
    if selector_marker in source:
        selector_start = source.rfind("#ifdef GUNMOD_EXTENSION_BUILD", 0, source.index(selector_marker))
        selector_end = source.index("#endif", source.index(selector_marker)) + len("#endif")
        source = source[:selector_start] + source[selector_end:]
    restore_call = "\tGunmod_RestoreTransitionRules();"
    if source.count(restore_call) != 1:
        raise SystemExit("Could not locate the unique transition restore call in InstallGameRules")
    restore_end = source.index("#endif", source.index(restore_call)) + len("#endif")
    source = source[:restore_end] + "\n\n" + hook.rstrip() + source[restore_end:]

    if source.count(declaration) != 1 or source.count(coop_declaration) != 1 or source.count(restore_declaration) != 1 or source.count(zombie_declaration) != 1 or source.count(hook) != 1:
        raise SystemExit("Gunmod multiplayer GameRules selection hook is not unique")
    coop_selector = "return new CHalfLifeMultiplay();"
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
