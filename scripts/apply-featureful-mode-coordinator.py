#!/usr/bin/env python3
"""Enforce mutually exclusive Gunmod multiplayer modes at rules selection and every server frame."""
from pathlib import Path
import argparse

def once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    if source.count(old) != 1:
        raise SystemExit(f"Could not uniquely locate {label} (found {source.count(old)})")
    return source.replace(old, new, 1)

def patch_gamerules(source: str, check_only: bool = False) -> str:
    # Featureful executes game.cfg inside InstallGameRules. Capture the user's
    # coop request before game.cfg can overwrite the native CVar.
    pre_config = """#ifdef GUNMOD_EXTENSION_BUILD
    extern void GunmodModes_Register();
    extern void GunmodModes_CaptureRequestedCoop();
    GunmodModes_Register();
    GunmodModes_CaptureRequestedCoop();
#endif
"""
    source = once(source, "\tSERVER_COMMAND( \"exec game.cfg\\n\" );",
                  pre_config + "\tSERVER_COMMAND( \"exec game.cfg\\n\" );",
                  "pre-game.cfg Co-op request capture")
    old = "\tGunmod_RestoreTransitionRules();"
    if old not in source:
        if check_only:
            return source
        raise SystemExit("Gameplay-rules adapter must run before the Gunmod mode coordinator")
    new = old + """\n#ifdef GUNMOD_EXTENSION_BUILD\n    // Register the coordinator before reading mode CVars, including first map load.\n    extern void GunmodModes_Register();\n    extern void GunmodModes_EnforceExclusive();\n    GunmodModes_Register();\n    extern void GunmodModes_ApplyPendingBeforeGameRules();\n    GunmodModes_ApplyPendingBeforeGameRules();\n    GunmodModes_EnforceExclusive();\n    if (CVAR_GET_FLOAT("mp_zombie") != 0.0f)\n    {\n        extern CGameRules* GunmodZombie_InstallGameRules();\n        ALERT(at_console, "[GunmodMode] selecting Zombie Infection GameRules\\n");\n        return GunmodZombie_InstallGameRules();\n    }\n    if (CVAR_GET_FLOAT("mp_gunmod_coop") != 0.0f)\n    {\n        // Explicitly select Gunmod Co-op rules even when maxClients is one.\n        extern CGameRules* GunmodCoop_InstallGameRules();\n        ALERT(at_console, "[GunmodMode] selecting Gunmod Co-op GameRules\\n");\n        return GunmodCoop_InstallGameRules();\n    }\n#endif"""
    source = once(source, old, new, "transition mode restore call")

    # An explicit coop 1 request must select multiplayer Co-op rules even when
    # the engine currently reports maxClients == 1 (e.g. a local server that
    # was started with the single-player slot count). maxClients controls how
    # many clients may connect; it must not silently override the requested
    # game mode's rules selection.
    old_condition = "if( !gpGlobals->deathmatch && !(gpGlobals->coop && gpGlobals->maxClients > 1) )"
    new_condition = "if( !gpGlobals->deathmatch && !gpGlobals->coop )"
    source = once(source, old_condition, new_condition, "native Co-op GameRules selection condition")

    trace = '''\tALERT(at_console, "[GunmodMode] GameRules select: coop=%d deathmatch=%d maxClients=%d ctf=%g zombie=%g\\\\n",
\t\t(int)gpGlobals->coop, (int)gpGlobals->deathmatch, (int)gpGlobals->maxClients,
\t\tCVAR_GET_FLOAT("mp_ctf"), CVAR_GET_FLOAT("mp_zombie"));
'''
    anchor = "\tif( !gpGlobals->deathmatch && !gpGlobals->coop )"
    if trace not in source:
        source = once(source, anchor, trace + anchor, "Co-op GameRules selection diagnostic")
    return source

def patch_client(source: str, check_only: bool = False) -> str:
    old = "    Gunmod_CompleteTransitionRulesRestore();"
    if old not in source:
        if check_only:
            return source
        raise SystemExit("Gameplay-rules adapter must run before the Gunmod client mode coordinator")
    new = old + "\n    // coop is a native Featureful CVar; observe direct console changes each server frame.\n    extern void GunmodModes_EnforceExclusive();\n    GunmodModes_EnforceExclusive();"
    return once(source, old, new, "first-frame transition restore hook")

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("gamerules_cpp", type=Path)
    parser.add_argument("client_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original_gamerules = args.gamerules_cpp.read_text(encoding="utf-8-sig")
    original_client = args.client_cpp.read_text(encoding="utf-8-sig")
    updated_gamerules = patch_gamerules(original_gamerules, args.check)
    updated_client = patch_client(original_client, args.check)
    if args.check:
        print("OK: mode exclusivity is enforced before GameRules selection and on server frames")
    else:
        args.gamerules_cpp.write_text(updated_gamerules, encoding="utf-8")
        args.client_cpp.write_text(updated_client, encoding="utf-8")
        print("Applied Gunmod multiplayer mode exclusivity hooks")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
