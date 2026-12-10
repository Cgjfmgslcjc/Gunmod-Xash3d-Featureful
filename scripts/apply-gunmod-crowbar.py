#!/usr/bin/env python3
"""Restore Gunmod/BubbleMod's thrown-crowbar secondary attack in Featureful."""
from pathlib import Path
import argparse
import os
import sys

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = Path(os.environ.get("GUNMOD_FEATUREFUL_DIR", ROOT / "upstream" / "halflife-featureful"))
CROWBAR = FEATUREFUL / "dlls" / "crowbar.cpp"

def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    if text.count(old) != 1:
        raise SystemExit(f"{label}: expected one source anchor, found {text.count(old)}")
    return text.replace(old, new, 1)

def transform(text: str) -> str:
    text = replace_once(text,
'''\tbool GetItemInfo(ItemInfo *p) override;
\tWeaponParameters GetDefaultParameters() const override;
};''',
'''\tbool GetItemInfo(ItemInfo *p) override;
\tWeaponParameters GetDefaultParameters() const override;
\tvoid Precache() override;
\tvoid SecondaryAttack() override;
\tbool UseDecrement() override { return false; }
#ifndef CLIENT_DLL
\tvoid EXPORT CreateThink();
#endif
};''', "CCrowbar declarations")
    text = replace_once(text,
'''LINK_WEAPON_TO_CLASS( weapon_crowbar, CCrowbar )

bool CCrowbar::GetItemInfo( ItemInfo *p )''',
'''LINK_WEAPON_TO_CLASS( weapon_crowbar, CCrowbar )

void CCrowbar::Precache()
{
\tCConfigurableWeapon::Precache();
#ifndef CLIENT_DLL
\tUTIL_PrecacheOther("flying_crowbar");
#endif
}

void CCrowbar::SecondaryAttack()
{
#ifndef CLIENT_DLL
\t// Gunmod's thrown crowbar cannot be detached while fully submerged.
\tif (!m_pPlayer || m_pPlayer->pev->waterlevel == 3)
\t\treturn;

\tSetThink(&CCrowbar::CreateThink);
\tpev->nextthink = gpGlobals->time + 0.2f;
\tm_pPlayer->SetAnimation(PLAYER_ATTACK1);
\tEMIT_SOUND_DYN(ENT(m_pPlayer->pev), CHAN_WEAPON,
\t\t"weapons/cbar_miss1.wav", 1.0f, ATTN_NORM, 0, 94 + RANDOM_LONG(0, 15));
\tSendWeaponAnim(CROWBAR_ATTACK1MISS);
\tm_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.25f;
#endif
}

#ifndef CLIENT_DLL
void CCrowbar::CreateThink()
{
\tCBasePlayer* player = m_pPlayer;
\tif (!player)
\t{
\t\tSetThink(nullptr);
\t\treturn;
\t}

\tVector throwAngles = player->pev->v_angle + player->pev->punchangle;
\tthrowAngles.z = -90.0f;
\tUTIL_MakeVectors(player->pev->v_angle);
\tVector source = player->GetGunPosition() + gpGlobals->v_right * 8.0f
\t\t+ gpGlobals->v_forward * 16.0f;

\tint angularImpulse = RANDOM_LONG(-1000, -500);
\tCBaseEntity* flying = Create("flying_crowbar", source, g_vecZero, player->edict());
\tif (!flying)
\t{
\t\tSetThink(nullptr);
\t\treturn;
\t}

\tflying->pev->velocity = gpGlobals->v_forward * static_cast<float>(-(angularImpulse / 2))
\t\t+ player->pev->velocity;
\tflying->pev->angles = throwAngles;
\tflying->pev->avelocity = Vector(angularImpulse, RANDOM_LONG(-50, 50), RANDOM_LONG(-25, 25));
\tflying->pev->gravity = 0.5f;
\tflying->pev->dmg = static_cast<float>(-(angularImpulse / 10));

\tplayer->RemovePlayerItem(this, false);
\tplayer->pev->weapons &= ~(1 << WeaponId());
\tplayer->m_pActiveItem = nullptr;
\tDestroyItem();
\tSetThink(nullptr);
}
#endif

bool CCrowbar::GetItemInfo(ItemInfo *p)''', "CCrowbar thrown-crowbar implementation")
    text = replace_once(text,
'''\tparams.secondaryFireType = SecondaryFireType::DISABLED;''',
'''\t// Gunmod/BubbleMod: secondary attack throws the crowbar as a physics entity.
\tparams.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;''',
"crowbar secondary-fire mode")
    return text

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if not CROWBAR.is_file():
        raise SystemExit(f"Featureful crowbar source missing: {CROWBAR}")
    original = CROWBAR.read_text(encoding="utf-8")
    updated = transform(original)
    if args.check:
        required = (
            "SecondaryFireType::ALTERNATIVE_FIRE",
            "void CCrowbar::CreateThink()",
            'Create("flying_crowbar"',
            'UTIL_PrecacheOther("flying_crowbar")',
            "bool UseDecrement() override { return false; }",
        )
        if not all(token in updated for token in required):
            raise SystemExit("Gunmod thrown-crowbar transformation is incomplete")
    elif original != updated:
        CROWBAR.write_text(updated, encoding="utf-8")
    print("OK: " + ("validated" if args.check else "applied") + " Gunmod thrown crowbar")
    return 0

if __name__ == "__main__":
    sys.exit(main())
