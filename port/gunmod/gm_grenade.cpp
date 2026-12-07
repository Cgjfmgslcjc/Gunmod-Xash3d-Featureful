#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "ggrenade.h"
#include "soundent.h"
#include "gm_grenade.h"

LINK_ENTITY_TO_CLASS(gm_grenade, CGMGrenade)

RadiusDamageInfo CGMGrenade::GetDefaultProjectileRadiusDamageInfo()
{
    return RadiusDamageInfo(DamageInfo{100.0f, DMG_BLAST});
}

void CGMGrenade::Spawn()
{
    // Reuse Featureful's visual registration and base grenade setup.
    m_isTimed = true;
    CGrenade::Spawn();

    pev->classname = MAKE_STRING("grenade");
    pev->dmg = 100.0f;
    pev->health = 15.0f;
    pev->takedamage = DAMAGE_YES;
    pev->friction = 0.8f;
    pev->gravity = 1.0f;
    pev->sequence = RANDOM_LONG(3, 6);
    pev->framerate = 1.0f;

    // fuser1 stores the one-second collision-damage debounce; iuser1 stores
    // whether the slow-grenade danger sound has already been emitted.
    pev->fuser1 = 0.0f;
    pev->iuser1 = 0;
    SetTouch(&CGMGrenade::BounceTouch);
    SetThink(&CGMGrenade::TumbleThink);
    pev->nextthink = gpGlobals->time + 0.1f;
}

void CGMGrenade::SetProjectileParamsBeforeSpawn(const ProjectileParameters& params)
{
    m_isTimed = true;
    CGrenade::SetProjectileParamsBeforeSpawn(params);
}

void CGMGrenade::LaunchAsProjectile(const ProjectileParameters& params)
{
    CGGrenade::LaunchAsProjectile(params);
    pev->classname = MAKE_STRING("grenade");
    pev->dmg = 100.0f;
    pev->health = 15.0f;
    pev->takedamage = DAMAGE_YES;
    pev->friction = 0.8f;
    pev->gravity = 1.0f;
    pev->sequence = RANDOM_LONG(3, 6);
    pev->framerate = 1.0f;
    pev->fuser1 = 0.0f;
    pev->iuser1 = 0;
    SetTouch(&CGMGrenade::BounceTouch);
    SetThink(&CGMGrenade::TumbleThink);
    pev->nextthink = gpGlobals->time + 0.1f;
}

void CGMGrenade::BounceTouch(CBaseEntity* other)
{
    if (!other || other->edict() == pev->owner)
        return;

    if (pev->fuser1 < gpGlobals->time && pev->velocity.IsLengthGreaterThan(100.0f))
    {
        entvars_t* owner = pev->owner ? VARS(pev->owner) : nullptr;
        if (owner && other->pev->takedamage)
        {
            TraceResult trace = UTIL_GetGlobalTrace();
            other->ApplyTraceAttack(pev, owner, DamageInfo{1.0f, DMG_CLUB},
                                    gpGlobals->v_forward, &trace);
        }
        pev->fuser1 = gpGlobals->time + 1.0f;
    }

    Vector testVelocity = pev->velocity;
    testVelocity.z *= 0.45f;

    if (!pev->iuser1 && testVelocity.IsLengthLessThanOrEqual(60.0f))
    {
        InsertAISound(bits_SOUND_DANGER, pev->origin,
                      static_cast<int>(GetProjectileRadiusDamageInfo().GetRadius()), 0.3f);
        pev->iuser1 = 1;
    }

    if (pev->flags & FL_ONGROUND)
    {
        pev->velocity = pev->velocity * 0.8f;
        pev->sequence = 1;
        ResetSequenceInfo();
    }
    else
    {
        BounceSound();
    }

    pev->framerate = pev->velocity.Length() / 200.0f;
    if (pev->framerate > 1.0f)
        pev->framerate = 1.0f;
    else if (pev->framerate < 0.5f)
    {
        pev->framerate = 0.0f;
        pev->frame = 0.0f;
    }
}

void CGMGrenade::TumbleThink()
{
    if (!IsInWorld())
    {
        UTIL_Remove(this);
        return;
    }

    StudioFrameAdvance();
    pev->nextthink = gpGlobals->time + 0.1f;

    if (pev->dmgtime - 1.0f < gpGlobals->time)
    {
        InsertAISound(bits_SOUND_DANGER,
                      pev->origin + pev->velocity * (pev->dmgtime - gpGlobals->time),
                      400, 0.1f);
    }

    if (pev->dmgtime <= gpGlobals->time)
    {
        SetTouch(nullptr);
        SetThink(&CGGrenade::Detonate);
        pev->nextthink = gpGlobals->time;
        return;
    }

    if (pev->waterlevel != WL_NotInWater)
    {
        pev->velocity = pev->velocity * 0.5f;
        pev->framerate = 0.2f;
    }
}

TakeDamageResult CGMGrenade::TakeDamage(entvars_t* inflictor, entvars_t* attacker,
                                        const DamageInfo& damageInfo)
{
    if (inflictor)
    {
        const Vector direction = inflictor->origin - pev->origin;
        pev->velocity = direction * damageInfo.damage / -7.0f;
        pev->avelocity.x = pev->avelocity.x * 0.5f + RANDOM_FLOAT(-100.0f, 100.0f);
    }
    return CGrenade::TakeDamage(inflictor, attacker, damageInfo);
}
