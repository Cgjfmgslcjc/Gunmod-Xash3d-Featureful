// Gunmod bottle prop: a fixed bottle can be sat on while ducking.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "gamerules.h"
#include "prop.h"

extern int gmsgSayText;

class CBottle : public CProp
{
public:
    void Spawn() override
    {
        Precache();
        if (minsH == g_vecZero)
        {
            minsV = Vector(-10, -10, -17);
            maxsV = Vector(10, 10, 18);
            minsH = Vector(-10, -10, -10);
            maxsH = Vector(10, 10, 13);
        }
        m_flCollideFriction = 0.7f;
        m_flFloorFriction = 0.5f;
        spawnOrigin = pev->origin;
        spawnAngles = pev->angles;
        m_flSpawnHealth = pev->health;
        if (m_flSpawnHealth <= 0)
            m_flSpawnHealth = 30;
        if (!m_flRespawnTime)
            m_flRespawnTime = 80;
        pev->dmg = 100;
        PropRespawn();
    }

    void PropRespawn() override
    {
        UTIL_SetSize(pev, g_vecZero, g_vecZero);
        pev->effects &= ~EF_NODRAW;
        pev->movetype = (pev->spawnflags & SF_PROP_FIXED) ? MOVETYPE_NONE : MOVETYPE_BOUNCE;
        pev->solid = SOLID_SLIDEBOX;
        pev->takedamage = DAMAGE_YES;
        pev->health = m_flSpawnHealth;
        pev->velocity = pev->avelocity = g_vecZero;
        pev->angles = spawnAngles;
        pev->deadflag = DEAD_NO;
        SET_MODEL(ENT(pev), STRING(pev->model));
        m_oldshape = (PropShape)-1;
        CheckRotate();
        if (!(pev->spawnflags & SF_PROP_FIXED))
        {
            SetTouch(&CProp::BounceTouch);
            SetUse(&CProp::PropUse);
        }
        else
        {
            SetUse(nullptr);
            SetTouch(&CBottle::BottleTouch);
        }
        pev->framerate = 1.0f;
        UTIL_SetOrigin(pev, spawnOrigin);
        m_owner2 = nullptr;
        m_attacker = nullptr;
    }

    void BottleTouch(CBaseEntity* other)
    {
        if (!other || !other->IsPlayer())
            return;
        CBasePlayer* player = static_cast<CBasePlayer*>(other);
        if (!player->pev->iuser3 && (player->pev->button & IN_DUCK) &&
            other->pev->absmin.z >= (pev->origin.z + pev->maxs.z - 1.0f))
        {
            player->pev->iuser3 = true;
            UTIL_ShowMessage("Congratulations!\nYou sat down on the bottle", player);
            char message[256] = {};
            if (player->pev->netname)
                snprintf(message, sizeof(message), "   %s sat down on the bottle\n",
                         STRING(player->pev->netname));
            MESSAGE_BEGIN(MSG_ALL, gmsgSayText, nullptr);
                WRITE_BYTE(ENTINDEX(player->edict()));
                WRITE_STRING(message);
            MESSAGE_END();
        }
    }

    void Precache() override
    {
        CProp::Precache();
    }
};

LINK_ENTITY_TO_CLASS(bottle, CBottle)
