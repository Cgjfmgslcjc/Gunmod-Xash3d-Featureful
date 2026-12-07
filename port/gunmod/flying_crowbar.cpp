// Gunmod/BubbleMod flying crowbar entity, adapted for Featureful.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "gamerules.h"

class CFlyingCrowbar : public CBaseEntity
{
public:
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;
    static TYPEDESCRIPTION m_SaveData[];

    void Spawn() override
    {
        m_hOwner = nullptr;
        Precache();
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_BBOX;
        pev->dmg = 100;
        SET_MODEL(ENT(pev), "models/w_crowbar.mdl");
        UTIL_SetOrigin(pev, pev->origin);
        UTIL_SetSize(pev, Vector(-4, -4, -4), Vector(4, 4, 4));
        if (pev->owner)
            m_hOwner = Instance(pev->owner);
        SetThink(&CFlyingCrowbar::BubbleThink);
        pev->nextthink = gpGlobals->time + 0.25f;
        SetTouch(&CFlyingCrowbar::SpinTouch);
    }

    void Precache() override
    {
        PRECACHE_MODEL("models/w_crowbar.mdl");
        PRECACHE_SOUND("weapons/cbar_hitbod1.wav");
        PRECACHE_SOUND("weapons/cbar_hit1.wav");
        PRECACHE_SOUND("weapons/cbar_miss1.wav");
    }

    void SpinTouch(CBaseEntity* other)
    {
        if (!other || ENT(other->pev) == pev->owner)
            return;

        if (other->pev->takedamage)
        {
            TraceResult tr = UTIL_GetGlobalTrace();
            ClearMultiDamage();
            CBaseEntity* owner = m_hOwner;
            entvars_t* attacker = owner ? owner->pev : pev;
            other->TraceAttack(pev, attacker, DamageInfo(pev->dmg, DMG_GIB_CORPSE),
                               pev->velocity.Normalize(), &tr);
            ApplyMultiDamage(pev, attacker);
        }

        if (other->IsPlayer())
        {
            EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "weapons/cbar_hitbod1.wav", 1.0f, ATTN_NORM, 0, 100);
        }
        else
        {
            EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "weapons/cbar_hit1.wav", 1.0f, ATTN_NORM, 0, 100);
            UTIL_Sparks(pev->origin);
            UTIL_Sparks(pev->origin);
            UTIL_Sparks(pev->origin);
        }

        pev->effects |= EF_NODRAW;
        pev->solid = SOLID_NOT;
        CBasePlayerWeapon* item = (CBasePlayerWeapon*)Create(
            "weapon_crowbar", pev->origin, pev->angles, edict());
        if (item)
        {
            item->pev->nextthink = gpGlobals->time + 240.0f;
            item->SetThink(&CBasePlayerWeapon::Kill);
            item->pev->angles.x = 0;
            item->pev->angles.z = 0;
            item->pev->solid = SOLID_TRIGGER;
            item->pev->spawnflags |= SF_NORESPAWN;
            UTIL_SetSize(item->pev, g_vecZero, g_vecZero);
            Vector direction = pev->velocity.Normalize();
            TraceResult trace;
            UTIL_TraceLine(pev->origin, pev->origin + direction * 100.0f,
                           dont_ignore_monsters, ENT(pev), &trace);
            item->pev->velocity = trace.vecPlaneNormal * 300.0f;
        }
        UTIL_Remove(this);
    }

    void BubbleThink()
    {
        pev->owner = nullptr;
        SetThink(nullptr);
        EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "weapons/cbar_miss1.wav", 1.0f, ATTN_NORM, 0, 120);
        UTIL_BubbleTrail(pev->origin - pev->velocity * 0.1f, pev->origin, 1);
    }

    float TouchGravGun(CBaseEntity* attacker, int stage) override
    {
        if (!attacker)
            return 0.0f;
        int angularImpulse = 0;
        m_hOwner = attacker;
        if (stage == 2)
        {
            UTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
            Vector target = UTIL_VecToAngles(gpGlobals->v_forward);
            pev->angles.x = UTIL_AngleMod(pev->angles.x);
            pev->angles.y = UTIL_AngleMod(pev->angles.y);
            pev->angles.z = -90;
            target.x = UTIL_AngleMod(target.x);
            target.y = UTIL_AngleMod(target.y);
            target.z = UTIL_AngleMod(target.z);
            pev->avelocity.x = UTIL_AngleDiff(target.x, pev->angles.x) * 10;
            pev->avelocity.y = UTIL_AngleDiff(target.y, pev->angles.y) * 10;
            pev->avelocity.z = UTIL_AngleDiff(target.z, pev->angles.z) * 10;
            SetThink(nullptr);
            pev->dmg = 0;
        }
        if (stage == 3)
        {
            angularImpulse = RANDOM_LONG(-1000, -500);
            pev->avelocity.x = angularImpulse;
            pev->dmg -= int(angularImpulse / 10);
            SetThink(&CFlyingCrowbar::BubbleThink);
            pev->nextthink = gpGlobals->time + 0.25f;
        }
        return -(angularImpulse / 2.0f);
    }

private:
    EHANDLE m_hOwner;
};

TYPEDESCRIPTION CFlyingCrowbar::m_SaveData[] =
{
    DEFINE_FIELD(CFlyingCrowbar, m_hOwner, FIELD_EHANDLE),
};

int CFlyingCrowbar::Save(CSave& save)
{
    if (!CBaseEntity::Save(save))
        return 0;
    return save.WriteFields("CFlyingCrowbar", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CFlyingCrowbar::Restore(CRestore& restore)
{
    if (!CBaseEntity::Restore(restore))
        return 0;
    return restore.ReadFields("CFlyingCrowbar", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

LINK_ENTITY_TO_CLASS(flying_crowbar, CFlyingCrowbar)
