#!/usr/bin/env python3
"""Temporarily connect Featureful trigger_autosave to Gunmod Co-op checkpoints."""
from __future__ import annotations
import argparse
from pathlib import Path

DECLARATION = """#ifdef GUNMOD_EXTENSION_BUILD
void GunmodCoop_OnAutosave(CBasePlayer* player);
#endif
"""

def transform(source: str) -> str:
    lines = source.splitlines(keepends=True)
    if "void GunmodCoop_OnAutosave(CBasePlayer* player);" not in source:
        include_index = next((i for i, line in enumerate(lines)
                              if '#include "graphic_debug.h"' in line), -1)
        if include_index < 0:
            raise SystemExit("Could not locate Featureful triggers include block")
        lines[include_index + 1:include_index + 1] = [DECLARATION]

    if "GunmodCoop_OnAutosave(static_cast<CBasePlayer*>(pOther));" not in source:
        save_index = next((i for i, line in enumerate(lines)
                           if "SERVER_COMMAND" in line and '"autosave' in line), -1)
        if save_index < 0:
            raise SystemExit("Could not locate Featureful trigger_autosave save command")
        original_line = lines[save_index]
        indent = original_line[:len(original_line) - len(original_line.lstrip())]
        hook = (
            indent + "#ifdef GUNMOD_EXTENSION_BUILD\n"
            + indent + "if (g_pGameRules && g_pGameRules->IsCoOp())\n"
            + indent + "\tGunmodCoop_OnAutosave(static_cast<CBasePlayer*>(pOther));\n"
            + indent + "#endif\n"
        )
        lines.insert(save_index, hook)

    return "".join(lines)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("triggers_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.triggers_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        if updated != original:
            raise SystemExit("Featureful trigger_autosave is missing the Co-op checkpoint callback")
        print("OK: trigger_autosave Co-op checkpoint callback can be applied")
    else:
        args.triggers_cpp.write_text(updated, encoding="utf-8")
        print("Applied trigger_autosave Co-op checkpoint callback")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
