#!/usr/bin/env python3
"""Apply Gunmod Co-op player collision filtering to Featureful SDK sources."""
from __future__ import annotations
import argparse
from pathlib import Path

OLD = """virtual bool ShouldCollide(CBaseEntity* pOther) {
#ifndef CLIENT_DLL
        // Filter only physical body blocking for CTF teammates. Keep both
        // entities solid so server-side aim traces and status-bar targeting
        // continue to hit the player normally.
        if (pOther && IsPlayer() && pOther->IsPlayer() &&
            GunmodCTF_ShouldIgnoreTeammateCollision(edict(), pOther->edict()))
            return false;
#endif
\t\tif (IsTinyCreature())
\t\t\treturn pOther->ShouldCollideWithTinyCreatures();
\t\treturn true;
\t}"""
NEW = """virtual bool ShouldCollide(CBaseEntity* pOther) {
#ifndef CLIENT_DLL
        // Keep ordinary player collision enabled in CTF and Infection.\n\t\tif (pOther && gpGlobals->coop) {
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
#ifndef CLIENT_DLL
        // Filter physical blocking only. Keep the player entity solid so
        // server-side aim traces and teammate HUD targeting still work.
        if (pOther && IsPlayer() && pOther->IsPlayer() &&
            GunmodCTF_ShouldIgnoreTeammateCollision(edict(), pOther->edict()))
            return false;
#endif
\t\tif (IsTinyCreature())
\t\t\treturn pOther->ShouldCollideWithTinyCreatures();
\t\treturn true;
\t}"""
DECL = "bool GunmodRules_SemClipEnabled();\nextern bool GunmodZombie_IsActive();"
COOP_PLAYER_DECL = "bool GunmodRules_CoopPlayerNoCollisionEnabled();"
CTF_COLLISION_DECL = "bool GunmodCTF_ShouldIgnoreTeammateCollision(edict_t* touched, edict_t* other);"
CTF_ACTIVE_DECL = "bool GunmodCTF_IsActive();"
CTF_PLAYER_DECL = "class CBasePlayer;"
CTF_TEAM_DECL = "int GunmodCTF_GetPlayerTeamIndex(CBasePlayer* player);"
COOP_DECL = "class CBaseEntity;\nbool GunmodCoop_IsSpawnCollisionProtected(CBaseEntity* entity);"
PLAYER_FLAG = "0x40000000"

def patch_cbase(source: str) -> str:
    if NEW not in source:
        if source.count(OLD) != 1:
            raise SystemExit("Could not uniquely locate Featureful ShouldCollide implementation")
        source = source.replace(OLD, NEW, 1)
    anchor = '#include "extdll.h"'
    if DECL not in source or COOP_DECL not in source or COOP_PLAYER_DECL not in source or CTF_COLLISION_DECL not in source or CTF_ACTIVE_DECL not in source or CTF_PLAYER_DECL not in source or CTF_TEAM_DECL not in source:
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate CBaseEntity header declaration anchor")
        if DECL not in source:
            declarations = "\n\n#ifndef CLIENT_DLL\n" + DECL + "\n" + COOP_DECL + "\n" + COOP_PLAYER_DECL + "\n" + CTF_COLLISION_DECL + "\n" + CTF_ACTIVE_DECL + "\n" + CTF_PLAYER_DECL + "\n" + CTF_TEAM_DECL + "\n#endif"
            source = source.replace(anchor, anchor + declarations, 1)
        else:
            for declaration in (COOP_DECL, COOP_PLAYER_DECL, CTF_COLLISION_DECL, CTF_ACTIVE_DECL, CTF_PLAYER_DECL, CTF_TEAM_DECL):
                if declaration not in source:
                    source = source.replace(DECL, DECL + "\n" + declaration, 1)
    return source

def patch_player_cpp(source: str) -> str:
    declarations = (
        "class CBasePlayer;",
        "extern bool GunmodRules_CoopPlayerNoCollisionEnabled();",
        "extern bool GunmodZombie_IsActive();",
        "extern bool GunmodZombie_IsPlayerZombie(CBasePlayer* player);",
        "extern bool GunmodCTF_IsActive();",
        "extern int GunmodCTF_GetPlayerTeamIndex(CBasePlayer* player);",
    )
    missing = [line for line in declarations if line not in source]
    if missing:
        anchor = '#include "extdll.h"'
        if source.count(anchor) != 1:
            raise SystemExit("Could not locate player.cpp include anchor")
        source = source.replace(anchor, anchor + "\n\n" + "\n".join(missing), 1)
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

    // Replicate the CTF faction for shared client movement prediction.
    // These bits affect only body movement filtering; server entities remain
    // SOLID_SLIDEBOX and can still be hit by aim/status-bar traces.
    const int ctfTeamMask = 0x0C000000;
    if (GunmodCTF_IsActive())
    {
        const int ctfTeam = GunmodCTF_GetPlayerTeamIndex(this);
        pev->iuser4 &= ~ctfTeamMask;
        if (ctfTeam == 0)
            pev->iuser4 |= 0x04000000;
        else if (ctfTeam == 1)
            pev->iuser4 |= 0x08000000;
    }
    else
        pev->iuser4 &= ~ctfTeamMask;

    // Tag each Infection player's movement state with a replicated team bit.
    // PM_Ignore compares the local player's bit with each remote physent and
    // skips only same-team body collision. Weapon traces, use and damage still
    // see the normal player entity and hitboxes.
    if (GunmodZombie_IsActive())
    {
        pev->iuser4 &= ~(0x10000000 | 0x20000000);
        pev->iuser4 |= GunmodZombie_IsPlayerZombie(this) ? 0x20000000 : 0x10000000;
    }
    else
        pev->iuser4 &= ~(0x10000000 | 0x20000000);"""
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
    new = """int PM_Ignore(physent_t *pe)
{
	// CTF teammate semiclip: filter same-faction physents only from movement
	// prediction. Server entities remain solid and traceable for player HUD.
	const int ctfTeamMask = 0x0C000000;
	if (pe && pe->player && (pmove->iuser4 & ctfTeamMask) != 0 &&
		(pe->iuser4 & ctfTeamMask) == (pmove->iuser4 & ctfTeamMask))
		return 1;
	// Infection teammate semiclip: ignore only player physents whose replicated
	// role bit matches our local player. The entity itself remains present for
	// weapon traces, use interactions and the server damage rules.
	const int infectionTeamMask = 0x30000000;
	if (pe && pe->player && (pmove->iuser4 & infectionTeamMask) != 0 &&
		(pe->iuser4 & infectionTeamMask) == (pmove->iuser4 & infectionTeamMask))
		return 1;
	// Co-op FakeClient/player semiclip remains an independent option.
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
