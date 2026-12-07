#pragma once
#ifndef GUNMOD_GM_GRENADE_H
#define GUNMOD_GM_GRENADE_H

#include "ggrenade.h"

// Gunmod's timed grenade keeps the Featureful explosion, radius-damage,
// ownership and save/restore implementation, but restores Gunmod's distinct
// bounce/tumble behavior. State is kept in entvars so it survives savegames.
class CGMGrenade : public CGrenade
{
public:
    void Spawn() override;
    void SetProjectileParamsBeforeSpawn(const ProjectileParameters& params) override;
    void LaunchAsProjectile(const ProjectileParameters& params) override;

    void EXPORT BounceTouch(CBaseEntity* other);
    void EXPORT TumbleThink();

    TakeDamageResult TakeDamage(entvars_t* inflictor, entvars_t* attacker,
                                const DamageInfo& damageInfo) override;

    RadiusDamageInfo GetDefaultProjectileRadiusDamageInfo() override;
};

#endif
