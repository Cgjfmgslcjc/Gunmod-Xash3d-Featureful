#!/usr/bin/env python3
"""Inject the runtime GameDLL identity defaults into Featureful GameDLLInit."""
from pathlib import Path
import argparse

def transform(source: str) -> str:
    include = '#include "gunmod_mod_identity.h"\n'
    rules_include = '#include "gunmod_rules.h"\n'
    anchor = '#include "game.h"\n'
    if include not in source:
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate Featureful game.h include")
        source = source.replace(anchor, anchor + include, 1)
    if rules_include not in source:
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate Featureful game.h include for Gunmod rules")
        source = source.replace(anchor, anchor + rules_include, 1)

    call = "Gunmod_ApplyModDefaults();\n"
    function = "void GameDLLInit()\n{\n"
    register_call = "GunmodRules_RegisterCVars();\n"
    if register_call not in source:
        if source.count(function) != 1:
            raise SystemExit("Could not locate Featureful GameDLLInit for Gunmod CVar registration")
        source = source.replace(function, function + "\t" + register_call, 1)
    if call not in source:
        if source.count(function) != 1:
            raise SystemExit("Could not locate Featureful GameDLLInit")
        source = source.replace(function, function + "\t" + call, 1)

    if source.count(include) != 1 or source.count(rules_include) != 1 or source.count(call) != 1 or source.count(register_call) != 1:
        raise SystemExit("Runtime GameDLL identity injection is not unique")
    if source.index(register_call) > source.index("ReadServerFeatures();") or source.index(call) > source.index("ReadServerFeatures();"):
        raise SystemExit("GameDLL identity defaults must run before server feature config")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("game_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.game_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: runtime mod identity is applied before Featureful server config")
    else:
        args.game_cpp.write_text(updated, encoding="utf-8")
        print("Applied runtime mod identity initialization to Featureful GameDLLInit")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
