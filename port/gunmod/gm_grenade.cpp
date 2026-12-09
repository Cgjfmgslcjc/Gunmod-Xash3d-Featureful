#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "ggrenade.h"
#include "soundent.h"
#include "gm_grenade.h"

LINK_ENTITY_TO_CLASS(gm_grenade, CGMGrenade)

RadiusDamageInfo CGMGrenade::GetDefaultProjectileRadiusDamageInfo()
{
    DamageInfo damageInfo{100.0f, DMG_BLAST};
    return RadiusDamageInfo(damageInfo, pev->dmg * DEFAULT_EXPLOSION_RADIUS_MULTIPLIER);
}

void CGMGrenade::Spawn()
{
    // Reuse Featureful's visual registration and base grenade setup.
    m_isTimed = true;
    CGrenade::Spawn();

    // Keep the adapter classname at runtime: Xash save/restore recreates the
    // entity through its saved classname, so changing it to "grenade" would
    // restore a stock CGrenade and lose this subclass's Think/Touch callbacks.
    pev->classname = MAKE_STRING("gm_grenade");
    pev->dmg = 100.0f;
    pev->health = 15.0f;
    pev->takedamage = DAMAGE_YES;

    // fuser1 stores the one-second collision-damage debounce; iuser1 stores
    // whether the slow-grenade danger sound has already been emitted.
    pev->fuser1 = 0.0f;
    pev->iuser1 = 0;
    SetTouch(&CGMGrenade::BounceTouch);
    SetThink(&CGMGrenade::TumbleThink);
    pev->nextthink = gpGlobals->time;
}

void CGMGrenade::SetProjectileParamsBeforeSpawn(const ProjectileParameters& params)
{
    CGrenade::SetProjectileParamsBeforeSpawn(params);
    m_isTimed = true;
}

void CGMGrenade::LaunchAsProjectile(const ProjectileParameters& params)
{
    CGrenade::LaunchAsProjectile(params);
    // Keep the adapter classname at runtime: Xash save/restore recreates the
    // entity through its saved classname, so changing it to "grenade" would
    // restore a stock CGrenade and lose this subclass's Think/Touch callbacks.
    pev->classname = MAKE_STRING("gm_grenade");
    pev->dmg = 100.0f;
    pev->health = 15.0f;
    pev->takedamage = DAMAGE_YES;
    pev->fuser1 = 0.0f;
    pev->iuser1 = 0;
    // Match Gunmod's ShootTimed(): classic bounce friction/gravity and its
    // randomized tumbling sequence. The first think remains immediate.
    pev->gravity = 1.0f;
    pev->friction = 0.8f;
    pev->sequence = RANDOM_LONG(3, 6);
    ResetSequenceInfo();
    pev->framerate = 1.0f;
    pev->angles = UTIL_VecToAngles(pev->velocity);
    SetTouch(&CGMGrenade::BounceTouch);
    SetThink(&CGMGrenade::TumbleThink);
    pev->nextthink = gpGlobals->time;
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
                      static_cast<int>(pev->dmg / 0.4f), 0.3f);
        pev->iuser1 = 1;
    }

    if (pev->flags & FL_ONGROUND)
    {
        pev->velocity = pev->velocity * 0.8f;
        pev->sequence = 1;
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
    }
}

void CGMGrenade::TumbleThink()
{
    // Gunmod checks the fuse before the world-bounds test: an expired
    // grenade must detonate even if its final movement took it out of world.
    if (pev->dmgtime - 1.0f < gpGlobals->time)
    {
        InsertAISound(bits_SOUND_DANGER,
                      pev->origin + pev->velocity * (pev->dmgtime - gpGlobals->time),
                      400, 0.1f);
    }

    if (pev->dmgtime <= gpGlobals->time)
    {
        Detonate();
        return;
    }

    if (!IsInWorld())
    {
        UTIL_Remove(this);
        return;
    }

    StudioFrameAdvance();
    pev->nextthink = gpGlobals->time + 0.1f;

    if (pev->waterlevel != WL_NotInWater)
    {
        pev->velocity = pev->velocity * 0.5f;
        pev->framerate = 0.2f;
    }
}

TakeDamageResult CGMGrenade::TakeDamage(entvars_t* inflictor, entvars_t* attacker,
                                        const DamageInfo& damageInfo)
{
    // The original Gunmod implementation subtracts the hit once here and
    // then delegates to CBaseMonster::TakeDamage, which applies it again.
    // Preserve that observed low-durability behavior.
    pev->health -= damageInfo.damage;

    if (inflictor)
    {
        const Vector direction = inflictor->origin - pev->origin;
        pev->velocity = direction * damageInfo.damage / -7.0f;
    }
    pev->avelocity.x = pev->avelocity.x * 0.5f + RANDOM_FLOAT(-100.0f, 100.0f);

    return CGrenade::TakeDamage(inflictor, attacker, damageInfo);
}
