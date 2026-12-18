#!/usr/bin/env python3
"""Inject five Featureful-style derived weapon placeholders into weapons_shared.cpp."""
from __future__ import annotations
import argparse
from pathlib import Path

INCLUDE = '#include "weapon_templates.h"\n'
INCLUDE_ADD = '#ifndef CLIENT_DLL\n#include "gunmod_weapon_ids.h"\n#endif // CLIENT_DLL\n'
CLASS_ANCHOR = 'LINK_WEAPON_TO_CLASS(weapon_melee, CMelee)\n'
POSITIONS = {
    "CPistol3": (1, 9),
    "CSMG3": (1, 0),
    "CRifle3": (5, 0),
    "CShotgun3": (4, 0),
    "CSniperRifle3": (6, 0),
}
CLASSES = """#ifndef CLIENT_DLL\n// Gunmod placeholders mirror Featureful's own *2 pattern: inherit the
// existing configurable weapon implementation and override only ID/position.
class CPistol3 : public CPistol
{
public:
    int WeaponId() const override { return WEAPON_PISTOL3; }
    bool GetItemInfo(ItemInfo *p) override
    {
        p->iSlot = 1;
        p->iPosition = 9;
        return true;
    }
};

class CSMG3 : public CSMG
{
public:
    int WeaponId() const override { return WEAPON_SMG3; }
    bool GetItemInfo(ItemInfo *p) override
    {
        p->iSlot = 1;
        p->iPosition = 0;
        return true;
    }
};

class CRifle3 : public CRifle
{
public:
    int WeaponId() const override { return WEAPON_RIFLE3; }
    bool GetItemInfo(ItemInfo *p) override
    {
        p->iSlot = 5;
        p->iPosition = 0;
        return true;
    }
};

class CShotgun3 : public CShotgun2
{
public:
    int WeaponId() const override { return WEAPON_SHOTGUN3; }
    bool GetItemInfo(ItemInfo *p) override
    {
        p->iSlot = 4;
        p->iPosition = 0;
        return true;
    }
};

class CSniperRifle3 : public CSniperRifle2
{
public:
    int WeaponId() const override { return WEAPON_SNIPERRIFLE3; }
    bool GetItemInfo(ItemInfo *p) override
    {
        p->iSlot = 6;
        p->iPosition = 0;
        return true;
    }
};
#endif // CLIENT_DLL

"""
REG_ANCHOR = 'LINK_WEAPON_TO_CLASS(weapon_sniperrifle2, CSniperRifle2)\n'
REG_ADD = """#ifndef CLIENT_DLL\nLINK_WEAPON_TO_CLASS(weapon_pistol3, CPistol3)
LINK_WEAPON_TO_CLASS(weapon_smg3, CSMG3)
LINK_WEAPON_TO_CLASS(weapon_rifle3, CRifle3)
LINK_WEAPON_TO_CLASS(weapon_shotgun3, CShotgun3)
LINK_WEAPON_TO_CLASS(weapon_sniperrifle3, CSniperRifle3)
#endif // CLIENT_DLL
"""

def transform(source: str) -> str:
    if 'class CPistol3 : public CPistol' not in source:
        if source.count(INCLUDE) != 1:
            raise SystemExit("Expected exactly one Featureful weapon_templates include")
        source = source.replace(INCLUDE, INCLUDE + INCLUDE_ADD, 1)
        if source.count(CLASS_ANCHOR) != 1:
            raise SystemExit("Could not locate Featureful weapon registration block")
        source = source.replace(CLASS_ANCHOR, CLASSES + CLASS_ANCHOR, 1)
    else:
        for cls, (slot, position) in POSITIONS.items():
            class_start = source.find(f"class {cls} ")
            if class_start < 0:
                raise SystemExit(f"Could not find placeholder class {cls}")
            class_end = source.find("\n};", class_start)
            if class_end < 0:
                raise SystemExit(f"Could not find end of placeholder class {cls}")
            block = source[class_start:class_end]
            lines = block.splitlines()
            slot_count = 0
            position_count = 0
            for index, line in enumerate(lines):
                stripped = line.strip()
                if stripped.startswith("p->iSlot ="):
                    lines[index] = line[:len(line) - len(line.lstrip())] + f"p->iSlot = {slot};"
                    slot_count += 1
                elif stripped.startswith("p->iPosition ="):
                    lines[index] = line[:len(line) - len(line.lstrip())] + f"p->iPosition = {position};"
                    position_count += 1
            if slot_count != 1 or position_count != 1:
                raise SystemExit(f"Could not update HUD position for {cls}")
            updated_block = "\n".join(lines)
            source = source[:class_start] + updated_block + source[class_end:]
    if 'LINK_WEAPON_TO_CLASS(weapon_pistol3, CPistol3)' not in source:
        if source.count(REG_ANCHOR) != 1:
            raise SystemExit("Could not locate Featureful sniper rifle registration")
        source = source.replace(REG_ANCHOR, REG_ANCHOR + REG_ADD, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("weapons_shared_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.weapons_shared_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: five inherited Featureful-style placeholders have configured HUD positions")
    else:
        args.weapons_shared_cpp.write_text(updated, encoding="utf-8")
        print("Applied five inherited Featureful-style Gunmod weapon placeholders")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
