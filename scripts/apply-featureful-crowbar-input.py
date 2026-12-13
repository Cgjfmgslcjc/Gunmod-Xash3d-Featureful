#!/usr/bin/env python3
"""Route Featureful's native crowbar secondary attack directly to Gunmod throwing."""
from __future__ import annotations

import argparse
from pathlib import Path

DISABLED = "params.secondaryFireType = SecondaryFireType::DISABLED;"
ENABLED = "params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;"
MARKER = "// Gunmod routes native crowbar secondary fire to its projectile handler."
INCLUDE_ANCHOR = '#include "player.h"'
INCLUDE_ADD = '#ifndef CLIENT_DLL\n#include "flying_crowbar.h"\n#endif'
CLASS_ANCHOR = "class CCrowbar : public CConfigurableWeapon\n{\npublic:"
CLASS_ADD = """class CCrowbar : public CConfigurableWeapon
{
public:
    void SecondaryAttack() override
    {
#ifndef CLIENT_DLL
        GunmodCrowbarSecondaryAttack(m_pPlayer, this);
#endif
    }"""

def transform(source: str) -> str:
    if MARKER not in source:
        if source.count(DISABLED) != 1:
            raise SystemExit(f"expected one disabled secondary-fire setting, found {source.count(DISABLED)}")
        source = source.replace(DISABLED, MARKER + "\n\t" + ENABLED, 1)

    if '#include "flying_crowbar.h"' not in source:
        if source.count(INCLUDE_ANCHOR) != 1:
            raise SystemExit("expected one player.h include in crowbar.cpp")
        source = source.replace(INCLUDE_ANCHOR, INCLUDE_ANCHOR + "\n" + INCLUDE_ADD, 1)

    if "GunmodCrowbarSecondaryAttack(m_pPlayer, this);" not in source:
        if source.count(CLASS_ANCHOR) != 1:
            raise SystemExit("expected one CCrowbar class declaration")
        source = source.replace(CLASS_ANCHOR, CLASS_ADD, 1)

    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("crowbar_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.crowbar_cpp.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        print("OK: native crowbar secondary attack is wired to Gunmod throwing")
    else:
        args.crowbar_cpp.write_text(updated, encoding="utf-8")
        print("Patched Featureful crowbar to call Gunmod's native secondary-attack handler")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
