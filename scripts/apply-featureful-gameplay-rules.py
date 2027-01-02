#!/usr/bin/env python3
"""Preserve mp_allowmonsters across map transitions without restoring native Featureful Co-op state."""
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
    g_bGunmodTransitionAllowMonsters = allowmonsters.value != 0.0f;
    g_bGunmodTransitionRulesPending = true;
#endif
"""
    if before_state not in source:
        source = once(source, before_signature, before_signature + "\n" + before_state,
                      "CHalfLifeMultiplay::BeforeChangeLevel")
    return source


def patch_gamerules(source: str) -> str:
    # The CTF/Co-op selector may already have inserted this barrier directly
    # after SERVER_EXECUTE. Treat that as success so adapter ordering remains
    # safe in both build pipelines.
    if "Gunmod_RestoreTransitionRules();" in source:
        return source
    execute_call = "\tSERVER_EXECUTE();"
    if source.count(execute_call) != 1:
        raise SystemExit("Could not uniquely locate SERVER_EXECUTE in InstallGameRules")
    restore_block = """\n#ifdef GUNMOD_EXTENSION_BUILD
\t// Restore only the independent mp_allowmonsters setting. Gunmod Co-op
\t// activation is selected through mp_gunmod_coop, never native coop state.
\textern void Gunmod_RestoreTransitionRules();
\tGunmod_RestoreTransitionRules();
#endif"""
    execute_end = source.index(execute_call) + len(execute_call)
    return source[:execute_end] + restore_block + source[execute_end:]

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
        if "g_bGunmodTransitionCoop" in updated[2] or "gpGlobals->coop =" in updated[2]:
            raise SystemExit("Native Featureful Co-op transition state must not be restored")
        print("OK: transition adapter preserves mp_allowmonsters only; Gunmod Co-op state is independent")
    else:
        for path, source in zip(paths, updated):
            path.write_text(source, encoding="utf-8")
        print("Applied mp_allowmonsters-only transition adapter")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
