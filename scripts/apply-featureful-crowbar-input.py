#!/usr/bin/env python3
"""Enable native crowbar secondary input so the Gunmod throw hook can receive it."""
from __future__ import annotations

import argparse
from pathlib import Path

DISABLED = "params.secondaryFireType = SecondaryFireType::DISABLED;"
ENABLED = "params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;"
MARKER = "// Gunmod enables secondary input for its server-side flying-crowbar hook."

def transform(source: str) -> str:
    if MARKER in source:
        if source.count(ENABLED) == 1 and source.count(MARKER) == 1:
            return source
        raise SystemExit("Gunmod crowbar input patch is partially applied or malformed")
    if source.count(DISABLED) != 1:
        raise SystemExit(f"expected exactly one disabled crowbar secondary-fire setting, found {source.count(DISABLED)}")
    return source.replace(DISABLED, MARKER + "\n\t" + ENABLED, 1)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("crowbar_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.crowbar_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        # Validate that the pinned upstream source can be patched without
        # mutating the submodule worktree used by source-integrity checks.
        print("OK: Featureful crowbar source accepts the Gunmod secondary-input patch")
    else:
        args.crowbar_cpp.write_text(updated, encoding="utf-8")
        print("Enabled Featureful crowbar secondary input for Gunmod throwing")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
