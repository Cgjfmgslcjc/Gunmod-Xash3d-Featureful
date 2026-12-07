#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "basemonster.h"
#include "ggrenade.h"
#include "gmgrenade.h"
#include "soundent.h"
#include "game.h"

LINK_ENTITY_TO_CLASS(gm_grenade, CGMGrenade)

void CGMGrenade::Precache()
{
    CGGrenade::Precache();
    PRECACHE_MODEL("models/grenade.mdl");
    PRECACHE_MODEL("models/w_grenade.mdl");
    PRECACHE_MODEL("sprites/glow02.spr");
    PRECACHE_MODEL("sprites/smoke.spr");
}

void CGMGrenade::Spawn()
{
    Precache();

    pev->movetype = MOVETYPE_BOUNCE;
    pev->classname = MAKE_STRING("grenade");
    pev->solid = SOLID_BBOX;

    SET_MODEL(ENT(pev), "models/grenade.mdl");
    UTIL_SetSize(pev, Vector(0, 0, 0), Vector(0, 0, 0));

    pev->dmg = 100.0f;
    pev->health = 15.0f;
    pev->takedamage = DAMAGE_YES;

    m_fRegisteredSound = false;
    m_isTimed = true;
    SetThink(&CGMGrenade::TumbleThink);
    pev->nextthink = gpGlobals->time;
}

RadiusDamageInfo CGMGrenade::GetDefaultProjectileRadiusDamageInfo()
{
    DamageInfo damageInfo{pev->dmg, DMG_BLAST};
    return RadiusDamageInfo(damageInfo, pev->dmg * DEFAULT_EXPLOSION_RADIUS_MULTIPLIER);
}

TakeDamageResult CGMGrenade::TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, const DamageInfo& damageInfo)
{
    // Gunmod applies the incoming damage to health here and then delegates
    // to CBaseMonster::TakeDamage, which applies it again. Preserve that
    // observed low-durability behavior while retaining Featureful's result
    // and death handling.
    pev->health -= damageInfo.damage;
    if (pevInflictor)
    {
        const Vector impulse = pevInflictor->origin - pev->origin;
        pev->velocity = impulse * (damageInfo.damage / -7.0f);
    }
    pev->avelocity.x = pev->avelocity.x * 0.5f + RANDOM_FLOAT(100.0f, -100.0f);
    return CBaseMonster::TakeDamage(pevInflictor, pevAttacker, damageInfo);
}

float CGMGrenade::TouchGravGun(CBaseEntity* attacker, int stage)
{
    if (!attacker)
        return 0.0f;
    pev->owner = attacker->edict();
    return 1000.0f;
}

void CGMGrenade::BounceTouch(CBaseEntity* pOther)
{
    if (!pOther || pOther->edict() == pev->owner)
        return;

    // Only deal impact damage when the grenade is moving fast enough.
    if (m_flNextAttack < gpGlobals->time && pev->velocity.Length() > 100.0f)
    {
        entvars_t* pevOwner = FNullEnt(pev->owner) ? nullptr : VARS(pev->owner);
        if (pevOwner)
        {
            TraceResult trace = UTIL_GetGlobalTrace();
            pOther->ApplyTraceAttack(this, pevOwner, DamageInfo(1.0f, DMG_CLUB), gpGlobals->v_forward, &trace);
        }
        m_flNextAttack = gpGlobals->time + 1.0f;
    }

    Vector testVelocity = pev->velocity;
    testVelocity.z *= 0.45f;

    if (!m_fRegisteredSound && testVelocity.Length() <= 60.0f)
    {
        // Register a louder danger sound shortly before the grenade settles.
        InsertAISound(bits_SOUND_DANGER, pev->origin, static_cast<int>(pev->dmg / 0.4f), 0.3f);
        m_fRegisteredSound = true;
    }

    if (pev->flags & FL_ONGROUND)
    {
        pev->velocity = pev->velocity * 0.8f;
        pev->sequence = RANDOM_LONG(1, 1);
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

bool CGMGrenade::CheckTimer()
{
    if (pev->dmgtime - 1.0f < gpGlobals->time)
    {
        const Vector dangerOrigin = pev->origin + pev->velocity * (pev->dmgtime - gpGlobals->time);
        InsertAISound(bits_SOUND_DANGER, dangerOrigin, 400, 0.1f);
    }

    if (pev->dmgtime <= gpGlobals->time)
    {
        Detonate();
        return true;
    }
    return false;
}

void CGMGrenade::TumbleThink()
{
    if (CheckTimer())
        return;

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

CGMGrenade* CGMGrenade::ShootTimed(entvars_t* pevOwner, Vector vecStart, Vector vecVelocity, Vector vecAngVel, float time)
{
    CGMGrenade* grenade = GetClassPtr((CGMGrenade*)nullptr);
    grenade->Spawn();

    UTIL_SetOrigin(grenade->pev, vecStart);
    grenade->pev->velocity = vecVelocity;
    grenade->pev->angles = UTIL_VecToAngles(grenade->pev->velocity);
    grenade->pev->owner = pevOwner ? ENT(pevOwner) : nullptr;
    grenade->SetTouch(&CGMGrenade::BounceTouch);

    grenade->pev->dmgtime = gpGlobals->time + time;
    if (time < 0.1f)
    {
        grenade->pev->nextthink = gpGlobals->time;
        grenade->pev->velocity = g_vecZero;
    }

    grenade->pev->sequence = RANDOM_LONG(3, 6);
    grenade->pev->framerate = 1.0f;
    grenade->pev->friction = 0.8f;
    grenade->pev->gravity = 1.0f;
    SET_MODEL(ENT(grenade->pev), "models/w_grenade.mdl");
    grenade->pev->dmg = 100.0f;

    (void)vecAngVel; // The original function accepts but does not use this parameter.
    return grenade;
}
