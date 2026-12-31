#!/usr/bin/env python3
"""Inject Gunmod identity defaults and register extension CVars at GameDLLInit."""
from pathlib import Path
import argparse

def transform(source: str) -> str:
    identity_include = '#include "gunmod_mod_identity.h"\n'
    rules_include = '#include "gunmod_rules.h"\n'
    include_anchor = '#include "game.h"\n'
    for include in (identity_include, rules_include):
        if include not in source:
            if source.count(include_anchor) != 1:
                raise SystemExit("Could not locate Featureful game.h include")
            source = source.replace(include_anchor, include_anchor + include, 1)

    function = "void GameDLLInit()\n{\n"
    if source.count(function) != 1:
        raise SystemExit("Could not uniquely locate Featureful GameDLLInit")
    identity_call = "Gunmod_ApplyModDefaults();"
    register_call = "GunmodRules_RegisterCVars();"
    init_pos = source.index(function)
    feature_pos = source.find("ReadServerFeatures();", init_pos)
    if feature_pos < 0:
        raise SystemExit("Could not locate ReadServerFeatures inside GameDLLInit")
    init_prefix = source[init_pos:feature_pos]
    calls = ""
    if identity_call not in init_prefix:
        calls += "\t" + identity_call + "\n"
    if register_call not in init_prefix:
        calls += "\t" + register_call + "\n"
    if calls:
        source = source.replace(function, function + calls, 1)

    init_pos = source.index(function)
    feature_pos = source.find("ReadServerFeatures();", init_pos)
    init_prefix = source[init_pos:feature_pos]
    if identity_call not in init_prefix or register_call not in init_prefix:
        raise SystemExit("Gunmod initialization must run before server feature config")
    if source.count(identity_include) != 1 or source.count(rules_include) != 1:
        raise SystemExit("Gunmod GameDLL includes are not unique")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("game_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.game_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Gunmod identity and CVars initialize before Featureful server config")
    else:
        args.game_cpp.write_text(updated, encoding="utf-8")
        print("Applied Gunmod identity and early CVar registration")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
