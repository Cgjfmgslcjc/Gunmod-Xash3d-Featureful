#!/usr/bin/env python3
"""Apply missing Gunmod Gravity Gun hooks to Featureful projectile entities."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one anchor, found {count}")
    return text.replace(old, new, 1)


def main() -> None:
    snark = FEATUREFUL / "dlls" / "squeakgrenade.cpp"
    text = snark.read_text()
    anchor = "\tvoid ReportAIState(ALERT_TYPE level) override;\n"
    addition = anchor + """\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override
\t{
\t\tif (!attacker)
\t\t\treturn 0.0f;
\t\tif (stage == 2)
\t\t\tpev->sequence = WSQUEAK_IDLE1;
\t\tm_flDie = gpGlobals->time + 30.0f;
\t\tm_hOwner = attacker;
\t\treturn 700.0f;
\t}
"""
    text = replace_once(text, anchor, addition, "snark Gravity Gun interaction")
    snark.write_text(text)

    crossbow = FEATUREFUL / "dlls" / "crossbow.cpp"
    text = crossbow.read_text()
    anchor = "\tvoid EXPORT ExplodeThink();\n"
    addition = anchor + """\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override
\t{
\t\tif (!attacker)
\t\t\treturn 0.0f;
\t\tif (stage >= 2)
\t\t{
\t\t\tpev->movetype = MOVETYPE_FLY;
\t\t\tpev->solid = SOLID_BBOX;
\t\t\tpev->nextthink = gpGlobals->time + 60.0f;
\t\t\tSetTouch(&CCrossbowBolt::BoltTouch);
\t\t\tUTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
\t\t\tpev->angles = UTIL_VecToAngles(gpGlobals->v_forward);
\t\t\tSetThink(&CCrossbowBolt::BubbleThink);
\t\t}
\t\treturn 2000.0f;
\t}
"""
    text = replace_once(text, anchor, addition, "crossbow bolt Gravity Gun interaction")
    crossbow.write_text(text)


if __name__ == "__main__":
    main()
