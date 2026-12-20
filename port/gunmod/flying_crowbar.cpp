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
        // The thrown crowbar becomes a recoverable world pickup for both
        // human players and bots. Bot inventory consumption happens at launch;
        // pickup recovery is a separate, later action handled by the Bot AI.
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

    float TouchGravGun(CBaseEntity* attacker, int stage)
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


// Called from CCrowbar::PrimaryAttack when Featureful selects alternative fire.
void GunmodCrowbarSecondaryAttack(CBasePlayer* player, CBasePlayerWeapon* weapon)
{
#ifndef CLIENT_DLL
    if (!player || !player->pev || !weapon ||
        player->pev->deadflag != DEAD_NO ||
        player->pev->waterlevel == 3)
        return;

    UTIL_MakeVectors(player->pev->v_angle);
    const Vector origin = player->GetGunPosition() +
        gpGlobals->v_right * 8.0f + gpGlobals->v_forward * 16.0f;
    const int spin = RANDOM_LONG(-1000, -500);
    CBaseEntity* projectile = CBaseEntity::Create(
        "flying_crowbar", origin, g_vecZero, player->edict());
    if (!projectile)
        return;

    projectile->pev->velocity =
        gpGlobals->v_forward * static_cast<float>(-(spin / 2)) + player->pev->velocity;
    projectile->pev->angles = player->pev->v_angle + player->pev->punchangle;
    projectile->pev->angles.z = -90.0f;
    projectile->pev->avelocity = Vector(
        static_cast<float>(spin),
        static_cast<float>(RANDOM_LONG(-50, 50)),
        static_cast<float>(RANDOM_LONG(-25, 25)));
    projectile->pev->gravity = 0.5f;
    projectile->pev->dmg = static_cast<float>(-(spin / 10));

    player->SetAnimation(PLAYER_ATTACK1);
    MESSAGE_BEGIN(MSG_ONE, SVC_WEAPONANIM, NULL, player->pev);
    WRITE_BYTE(4);
    WRITE_BYTE(0);
    MESSAGE_END();
    EMIT_SOUND_DYN(ENT(player->pev), CHAN_WEAPON, "weapons/cbar_miss1.wav",
        1.0f, ATTN_NORM, 0, 94 + RANDOM_LONG(0, 15));

    if (player->RemovePlayerItem(weapon, false))
    {
        // Featureful's native inventory unlink updates m_rgpPlayerItems, but
        // Gunmod Bot weapon selection also reads this parallel weapon index.
        // Clear every cached slot that still points at the consumed item;
        // otherwise FindBotWeapon sees the stale pointer and the Bot can
        // launch another crowbar despite having removed it from its inventory.
        for (int i = 0; i < MAX_WEAPONS; ++i)
        {
            if (player->m_rgpPlayerWeapons[i] == weapon)
                player->m_rgpPlayerWeapons[i] = nullptr;
        }

        player->pev->weapons &= ~(1 << weapon->WeaponId());
        if (player->m_pActiveItem == weapon)
            player->m_pActiveItem = nullptr;
        weapon->DestroyItem();
        player->m_flNextAttack = gpGlobals->time + 0.25f;
    }
    else
    {
        UTIL_Remove(projectile);
    }
#endif
}
