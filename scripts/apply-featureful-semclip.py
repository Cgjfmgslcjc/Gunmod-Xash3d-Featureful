#!/usr/bin/env python3
"""Apply Gunmod Co-op player collision filtering to Featureful SDK sources."""
from __future__ import annotations
import argparse
from pathlib import Path

OLD = """virtual bool ShouldCollide(CBaseEntity* pOther) {
\t\tif (IsTinyCreature())
\t\t\treturn pOther->ShouldCollideWithTinyCreatures();
\t\treturn true;
\t}"""
NEW = """virtual bool ShouldCollide(CBaseEntity* pOther) {
#ifndef CLIENT_DLL
\t\t// CTF teammate noclip uses the server pairwise collision callback.\n\t\tif (pOther && GunmodCTF_ShouldIgnoreTeammateCollision(edict(), pOther->edict()))\n\t\t\treturn false;\n\t\tif (pOther && IsPlayer() && pOther->IsPlayer() && GunmodZombie_IsActive())\n\t\t\treturn false;\n\t\tif (pOther && gpGlobals->coop) {
\t\t\t// Use Featureful's existing pairwise collision callback. Ignore only
\t\t\t// Co-op FakeClient Bot/human-player pairs; world and prop collisions
\t\t\t// continue through the normal engine collision path.
\t\t\tif (((pev->flags & FL_FAKECLIENT) && pOther->IsPlayer()) ||
\t\t\t\t((pOther->pev->flags & FL_FAKECLIENT) && IsPlayer()))
\t\t\t\treturn false;
\t\t\tif (IsPlayer() && pOther->IsPlayer() && GunmodRules_CoopPlayerNoCollisionEnabled())
\t\t\t\treturn false;
\t\t\tif (GunmodCoop_IsSpawnCollisionProtected(this) ||
\t\t\t\tGunmodCoop_IsSpawnCollisionProtected(pOther)) {
\t\t\t\t// Keep collision with world geometry, doors and other BSP brushes.
\t\t\t\tif (!IsBSPModel() && !pOther->IsBSPModel() &&
\t\t\t\t\tpev->solid != SOLID_TRIGGER && pOther->pev->solid != SOLID_TRIGGER)
\t\t\t\t\treturn false;
\t\t\t}
\t\t\tif (IsPlayer() && pOther->IsPlayer() && GunmodRules_SemClipEnabled())
\t\t\t\treturn false;
\t\t}
#endif
\t\tif (IsTinyCreature())
\t\t\treturn pOther->ShouldCollideWithTinyCreatures();
\t\treturn true;
\t}"""
DECL = "bool GunmodRules_SemClipEnabled();\nextern bool GunmodZombie_IsActive();"
COOP_PLAYER_DECL = "bool GunmodRules_CoopPlayerNoCollisionEnabled();"
CTF_COLLISION_DECL = "bool GunmodCTF_ShouldIgnoreTeammateCollision(edict_t* touched, edict_t* other);"
COOP_DECL = "class CBaseEntity;\nbool GunmodCoop_IsSpawnCollisionProtected(CBaseEntity* entity);"
PLAYER_FLAG = "0x40000000"

def patch_cbase(source: str) -> str:
    if NEW not in source:
        if source.count(OLD) != 1:
            raise SystemExit("Could not uniquely locate Featureful ShouldCollide implementation")
        source = source.replace(OLD, NEW, 1)
    anchor = '#include "extdll.h"'
    if DECL not in source or COOP_DECL not in source or COOP_PLAYER_DECL not in source or CTF_COLLISION_DECL not in source:
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate CBaseEntity header declaration anchor")
        if DECL not in source:
            declarations = "\n\n#ifndef CLIENT_DLL\n" + DECL + "\n" + COOP_DECL + "\n" + COOP_PLAYER_DECL + "\n" + CTF_COLLISION_DECL + "\n#endif"
            source = source.replace(anchor, anchor + declarations, 1)
        else:
            for declaration in (COOP_DECL, COOP_PLAYER_DECL, CTF_COLLISION_DECL):
                if declaration not in source:
                    source = source.replace(DECL, DECL + "\n" + declaration, 1)
    return source

def patch_player_cpp(source: str) -> str:
    declaration = "extern bool GunmodRules_CoopPlayerNoCollisionEnabled();\nextern bool GunmodZombie_IsActive();"
    if "extern bool GunmodZombie_IsActive();" not in source:
        anchor = '#include "extdll.h"'
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate player.cpp include anchor")
        source = source.replace(anchor, anchor + "\n\n" + declaration, 1)
    old = """void CBasePlayer::PreThink()
{"""
    new = """void CBasePlayer::PreThink()
{
    // Mark Co-op FakeClient Bots so PM_Ignore filters them from every
    // human player's physent list. The optional player-wide setting remains
    // separate; this default applies only to Bot/player collision pairs.
    if (gpGlobals->coop && ((pev->flags & FL_FAKECLIENT) ||
        GunmodRules_CoopPlayerNoCollisionEnabled()))
        pev->iuser4 |= 0x40000000;
    else
        pev->iuser4 &= ~0x40000000;

    // Replicate a dedicated movement flag so both server and client PM_Ignore
    // filter player physents in Zombie Infection, without disabling world
    // collision or touching the Co-op semiclip bit.
    if (GunmodZombie_IsActive())
        pev->iuser4 |= 0x20000000;
    else
        pev->iuser4 &= ~0x20000000;"""
    if new not in source:
        if source.count(old) != 1:
            raise SystemExit("Could not uniquely locate CBasePlayer::PreThink")
        source = source.replace(old, new, 1)
    return source

def patch_pm_shared(source: str) -> str:
    old = """int PM_Ignore(physent_t *pe)
{
\tif (pe->iuser3 == -1)
\t\treturn 1;
\treturn 0;
}"""
    new = """#ifndef CLIENT_DLL
bool GunmodCTF_ShouldIgnorePMPlayer(int movingPlayerIndex, int otherEntityIndex);
#endif

int PM_Ignore(physent_t *pe)
{
#ifndef CLIENT_DLL
	// Player movement uses PM_Ignore rather than the server's entity-pair
	// ShouldCollide callback. Resolve both indices and apply CTF team rules.
	if (pe && pe->player &&
		GunmodCTF_ShouldIgnorePMPlayer(pmove->player_index, pe->info))
		return 1;
#endif
	// Zombie Infection player/player semiclip is active in both client and
	// server movement prediction; it does not affect world/NPC collision.
	if (pe && pe->player && (pe->iuser4 & 0x20000000))
		return 1;
	// Co-op FakeClient/player semiclip remains independent of CTF.
	if (pe && pe->player && (pe->iuser4 & 0x40000000))
		return 1;
	if (pe && pe->iuser3 == -1)
		return 1;
	return 0;
}"""
    if new not in source:
        if source.count(old) != 1:
            raise SystemExit("Could not uniquely locate Featureful PM_Ignore")
        source = source.replace(old, new, 1)
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cbase_h", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    cbase = args.cbase_h
    sdk_root = cbase.parent.parent
    player_cpp = sdk_root / "dlls" / "player.cpp"
    pm_shared_cpp = sdk_root / "pm_shared" / "pm_shared.cpp"
    required = (player_cpp, pm_shared_cpp)
    missing = [str(path) for path in required if not path.is_file()]
    if missing:
        raise SystemExit("Missing required Featureful source files: " + ", ".join(missing))

    updated_cbase = patch_cbase(cbase.read_text(encoding="utf-8-sig"))
    updated_player = patch_player_cpp(player_cpp.read_text(encoding="utf-8-sig"))
    updated_pm = patch_pm_shared(pm_shared_cpp.read_text(encoding="utf-8-sig"))
    if args.check:
        print("OK: Co-op collision hooks can be applied to Featureful server and shared PM")
    else:
        cbase.write_text(updated_cbase, encoding="utf-8")
        player_cpp.write_text(updated_player, encoding="utf-8")
        pm_shared_cpp.write_text(updated_pm, encoding="utf-8")
        print("Applied Co-op player collision filtering to server and shared PM")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
