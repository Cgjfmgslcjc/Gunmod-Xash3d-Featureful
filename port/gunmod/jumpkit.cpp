#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "items.h"
#include "jumpkit_shared.h"

class CItemJumpKit : public CItem
{
public:
    void Spawn() override
    {
        Precache();
        // Temporary stock model until a dedicated Titanfall-style Jump Kit model is added.
        SET_MODEL(ENT(pev), "models/w_longjump.mdl");
        CItem::Spawn();
    }

    void Precache() override
    {
        PRECACHE_MODEL("models/w_longjump.mdl");
        PRECACHE_SOUND("items/gunpickup2.wav");
    }

    bool MyTouch(CBasePlayer* player) override
    {
        if (!player || (player->pev->iuser4 & GUNMOD_JUMPKIT_OWNED))
            return false;

        player->pev->iuser4 |= GUNMOD_JUMPKIT_OWNED;
        player->pev->iuser4 &= ~(GUNMOD_JUMPKIT_DOUBLE_USED |
                                 GUNMOD_JUMPKIT_SLIDING |
                                 GUNMOD_JUMPKIT_WALLRUN |
                                 GUNMOD_JUMPKIT_JUMP_RELEASED |
                                 GUNMOD_JUMPKIT_RECHARGE_PENDING);
        player->pev->fuser4 = 0.0f;

        NotifyPickup(player, pev->classname);
        EMIT_SOUND(ENT(player->pev), CHAN_ITEM, "items/gunpickup2.wav", 1.0f, ATTN_NORM);
        return true;
    }
};

LINK_ENTITY_TO_CLASS(item_jumpkit, CItemJumpKit)
