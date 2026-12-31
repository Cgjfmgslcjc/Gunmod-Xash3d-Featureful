#!/usr/bin/env python3
"""Select Gunmod's independent CTF GameRules before normal DM/Co-op rules."""
from pathlib import Path
import argparse

def transform(source: str) -> str:
    declaration = 'extern CGameRules* GunmodCTF_InstallGameRules();\n'
    restore_declaration = 'extern void GunmodCTF_RestoreTeamList();\n'
    anchor = 'DLL_GLOBAL CGameRules *g_pGameRules = NULL;\n'
    if declaration not in source or restore_declaration not in source:
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate the global GameRules definition in gamerules.cpp")
        insert = ""
        if declaration not in source:
            insert += declaration
        if restore_declaration not in source:
            insert += restore_declaration
        source = source.replace(anchor, insert + anchor, 1)

    hook = '''#ifdef GUNMOD_EXTENSION_BUILD
    // CTF is an explicit mode and takes precedence over the stock DM/Co-op selector.
    if (gpGlobals->deathmatch && !gpGlobals->coop && CVAR_GET_FLOAT("mp_ctf") != 0.0f)
        return GunmodCTF_InstallGameRules();
    GunmodCTF_RestoreTeamList();
#endif
'''
    if hook not in source:
        anchor = '''#ifdef GUNMOD_EXTENSION_BUILD
	// Restore the previous game mode only when a map transition snapshot exists.'''
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate the existing transition restore hook in InstallGameRules")
        source = source.replace(anchor, hook + '\n' + anchor, 1)

    if source.count(declaration) != 1 or source.count(restore_declaration) != 1 or source.count(hook) != 1:
        raise SystemExit("CTF GameRules selection hook is not unique")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("gamerules_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.gamerules_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: mp_ctf selects independent Gunmod CTF GameRules before stock mode selection")
    else:
        args.gamerules_cpp.write_text(updated, encoding="utf-8")
        print("Applied Gunmod CTF GameRules selection")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
