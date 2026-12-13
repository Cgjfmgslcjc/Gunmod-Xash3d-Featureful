// Server-authoritative AR2 services. Never compile into client.dll.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "effects.h"
#include "player.h"
#include "ammoregistry.h"
#include "ar2ball.h"
#include "ar2_server.h"

#ifndef CLIENT_DLL

namespace
{
constexpr const char* AR2_BEAM_SPRITE = "sprites/xbeam1.spr";
constexpr int AR2_BEAM_FLAG_SINE = 0x10;
}

void GunmodAR2_RegisterServerAmmo()
{
    // AmmoRegistry::Register is idempotent for an existing name. The ammo
    // registry lives for the DLL lifetime, but model/sound indices are
    // map-local: W_Precache must precache these entities again on every map.
    g_AmmoRegistry.Register("AR2", 120);
    g_AmmoRegistry.Register("AR2grenades", 3);
    UTIL_PrecacheOther("ammo_ar2");
    UTIL_PrecacheOther("ammo_ar2_altfire");
    // CAR2Ball::Spawn relies on this per-map precache for its model, shockwave
    // sprite and impact/gravgun sounds. Never guard it with a process flag.
    UTIL_PrecacheOther("ar2grenade");
}

void GunmodAR2_CreateFireBeam(entvars_t* weaponVars, CBasePlayer* player)
{
    if (!weaponVars || !player)
        return;
    CBeam* beam = CBeam::BeamCreate(AR2_BEAM_SPRITE, 40);
    if (!beam)
        return;
    beam->PointEntInit(weaponVars->origin, player->entindex());
    beam->SetFlags(AR2_BEAM_FLAG_SINE);
    beam->pev->spawnflags |= SF_BEAM_TEMPORARY;
    beam->pev->owner = player->edict();
    beam->SetEndAttachment(1);
    beam->SetStartPos(gpGlobals->trace_endpos);
    beam->SetWidth(15);
    beam->SetBrightness(255);
    beam->LiveForTime(0.05f);
}

bool GunmodAR2_LaunchEnergyBall(CBasePlayer* player, const Vector& origin,
    const Vector& velocity, float fuseTime)
{
    return player && CAR2Ball::Shoot(player, origin, velocity, fuseTime) != nullptr;
}

#else
#error "ar2_server.cpp must only be compiled into the server DLL"
#endif // CLIENT_DLL
