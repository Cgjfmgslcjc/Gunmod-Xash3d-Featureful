#pragma once
#ifndef GUNMOD_GMGRENADE_H
#define GUNMOD_GMGRENADE_H

#include "basemonster.h"
#include "ggrenade.h"

// Gunmod's timed grenade variant. It intentionally reuses Featureful's
// explosion, save/restore and sound infrastructure while preserving the
// original bounce, fuse, impact damage and Gravity Gun behavior.
class CGMGrenade : public CGrenade
{
public:
    void Precache() override;
    void Spawn() override;

    RadiusDamageInfo GetDefaultProjectileRadiusDamageInfo() override;
    TakeDamageResult TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, const DamageInfo& damageInfo) override;

    float TouchGravGun(CBaseEntity* attacker, int stage) override;

    void BounceTouch(CBaseEntity* pOther);
    void TumbleThink();
    bool CheckTimer();

    static CGMGrenade* ShootTimed(entvars_t* pevOwner, Vector vecStart, Vector vecVelocity, Vector vecAngVel, float time);
};

#endif
