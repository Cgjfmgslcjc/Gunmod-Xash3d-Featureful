#!/usr/bin/env python3
"""Inject server-only CTF powerup hooks into Featureful's damage and impulse paths."""
from __future__ import annotations

import argparse
import re
from pathlib import Path

DECL_CBASE = """#ifdef GUNMOD_EXTENSION_BUILD
float GunmodCTFPowerups_ScaleDamage(entvars_t* attacker, float damage);
#endif
"""
DECL_PLAYER = """#ifdef GUNMOD_EXTENSION_BUILD
float GunmodCTFPowerups_ScaleDamage(entvars_t* attacker, float damage);
bool GunmodCTFPowerups_DropPlayer(CBasePlayer* player, bool thrown);
#endif
"""

def add_after_include(source: str, include: str, declaration: str, label: str) -> str:
    if declaration.strip() in source:
        return source
    matches = list(re.finditer(r'^\s*#include\s+"' + re.escape(include) + r'"\s*$', source, re.MULTILINE))
    if len(matches) != 1:
        raise SystemExit(f"{label}: unique {include} include anchor not found")
    match = matches[0]
    return source[:match.end()] + "\n\n" + declaration.rstrip() + source[match.end():]

def transform_cbase(source: str) -> str:
    if "GunmodCTFPowerups_ScaleDamage(pevAttacker, damageInfo.damage)" in source:
        return source
    source = add_after_include(source, "cbase.h", DECL_CBASE, "cbase.cpp")
    signature = "TakeDamageResult CBaseEntity::TakeDamage("
    start = source.find(signature)
    if start < 0:
        raise SystemExit("cbase.cpp: CBaseEntity::TakeDamage signature not found")
    body = source.find("{", start)
    anchor = "DamageInfo damageInfo = TransformDamageInfo(pevInflictor, pevAttacker, inputDamageInfo);"
    pos = source.find(anchor, body)
    if body < 0 or pos < 0:
        raise SystemExit("cbase.cpp: transformed DamageInfo anchor not found")
    hook = """
#ifdef GUNMOD_EXTENSION_BUILD
    // Player victims scale before armor in CBasePlayer::TakeDamage; scale
    // every other damageable entity here to avoid applying the multiplier twice.
    if (!IsPlayer())
        damageInfo.damage = GunmodCTFPowerups_ScaleDamage(pevAttacker, damageInfo.damage);
#endif
"""
    return source[:pos + len(anchor)] + hook + source[pos + len(anchor):]

def transform_player(source: str) -> str:
    if "GunmodCTFPowerups_DropPlayer(this, true)" in source and \
       "GunmodCTFPowerups_ScaleDamage(pevAttacker, flDamage)" in source:
        return source
    source = add_after_include(source, "player.h", DECL_PLAYER, "player.cpp")

    take_signature = "TakeDamageResult CBasePlayer::TakeDamage("
    take_start = source.find(take_signature)
    if take_start < 0:
        raise SystemExit("player.cpp: CBasePlayer::TakeDamage signature not found")
    take_body = source.find("{", take_start)
    if "GunmodCTFPowerups_ScaleDamage(pevAttacker, flDamage)" not in source:
        damage_anchor = "float flDamage = damageInfo.damage;"
        damage_pos = source.find(damage_anchor, take_body)
        if take_body < 0 or damage_pos < 0:
            raise SystemExit("player.cpp: local flDamage anchor not found")
        damage_hook = """
#ifdef GUNMOD_EXTENSION_BUILD
    flDamage = GunmodCTFPowerups_ScaleDamage(pevAttacker, flDamage);
#endif
"""
        source = source[:damage_pos + len(damage_anchor)] + damage_hook + source[damage_pos + len(damage_anchor):]

    if "GunmodCTFPowerups_DropPlayer(this, true)" not in source:
        impulse_signature = "void CBasePlayer::ImpulseCommands()"
        impulse_start = source.find(impulse_signature)
        if impulse_start < 0:
            raise SystemExit("player.cpp: CBasePlayer::ImpulseCommands signature not found")
        switch = source.find("switch( iImpulse )", impulse_start)
        opening = source.find("{", switch)
        if switch < 0 or opening < 0:
            raise SystemExit("player.cpp: ImpulseCommands switch anchor not found")
        impulse_hook = """
#ifdef GUNMOD_EXTENSION_BUILD
    case 205:
        if (GunmodCTFPowerups_DropPlayer(this, true)) {
            pev->impulse = 0;
            return;
        }
        break;
#endif
"""
        source = source[:opening + 1] + impulse_hook + source[opening + 1:]
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cbase_cpp", type=Path)
    parser.add_argument("player_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    cbase_original = args.cbase_cpp.read_text(encoding="utf-8")
    player_original = args.player_cpp.read_text(encoding="utf-8")
    cbase_updated = transform_cbase(cbase_original)
    player_updated = transform_player(player_original)

    if args.check:
        print("OK: Featureful damage and impulse paths accept CTF powerup hooks.")
        return 0

    args.cbase_cpp.write_text(cbase_updated, encoding="utf-8")
    args.player_cpp.write_text(player_updated, encoding="utf-8")
    print("Applied CTF accelerator damage scaling and impulse-205 powerup drop.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
