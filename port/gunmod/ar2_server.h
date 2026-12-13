#pragma once
#ifndef GUNMOD_AR2_SERVER_H
#define GUNMOD_AR2_SERVER_H

#include "extdll.h"

class CBasePlayer;

void GunmodAR2_RegisterServerAmmo();
void GunmodAR2_OnPlayerRestore(CBasePlayer* player);
void GunmodAR2_CreateFireBeam(entvars_t* weaponVars, CBasePlayer* player);
bool GunmodAR2_LaunchEnergyBall(CBasePlayer* player, const Vector& origin,
    const Vector& velocity, float fuseTime);

#endif // GUNMOD_AR2_SERVER_H
