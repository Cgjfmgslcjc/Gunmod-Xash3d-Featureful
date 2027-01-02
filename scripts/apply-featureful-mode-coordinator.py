#!/usr/bin/env python3
"""Capture Co-op before game.cfg and enforce mode exclusivity on server frames."""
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
    # GameRules selection is owned by apply-featureful-ctf-rules.py, which
    # selects Zombie, CTF and Gunmod Co-op in one ordered hook. This script
    # only captures coop before game.cfg and keeps runtime mode flags in sync.
    return source

def patch_client(source: str, check_only: bool = False) -> str:
    old = "    Gunmod_CompleteTransitionRulesRestore();"
    if old not in source:
        if check_only:
            return source
        raise SystemExit("Gameplay-rules adapter must run before the Gunmod client mode coordinator")
    new = old + "\n    // Restore the persistent Co-op CVar after map startup, without restarting.\n    extern void GunmodModes_CompleteMapLoad();\n    GunmodModes_CompleteMapLoad();\n    // Observe direct console changes each server frame.\n    extern void GunmodModes_EnforceExclusive();\n    GunmodModes_EnforceExclusive();"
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
        print("OK: Co-op is captured before game.cfg; runtime mode exclusivity is enforced on server frames")
    else:
        args.gamerules_cpp.write_text(updated_gamerules, encoding="utf-8")
        args.client_cpp.write_text(updated_client, encoding="utf-8")
        print("Applied Gunmod multiplayer mode exclusivity hooks")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
