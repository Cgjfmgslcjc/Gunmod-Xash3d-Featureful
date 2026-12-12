#include "extdll.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_weapon_ids.h"

// Client-side registry mirror for Gate of Babylon. Projectile/spawner logic
// and authoritative attack handling stay in the server-only implementation.
class CGateOfBabylonClient final : public CBasePlayerWeapon
{
public:
    int WeaponId() const override { return WEAPON_GATEOFBABYLON; }

    bool GetItemInfo(ItemInfo* info) override
    {
        if (!info)
            return false;
        info->iSlot = 4;
        info->iPosition = 5;
        return true;
    }

    WeaponParameters GetDefaultParameters() const override
    {
        WeaponParameters params;
        params.maxClip = WEAPON_NOCLIP;
        params.viewModel = "models/v_gateofbabylon.mdl";
        params.playerModel = "models/p_gateofbabylon.mdl";
        params.worldModel = "models/w_gateofbabylon.mdl";
        params.playerAnimExt = "crowbar";
        params.priority = 26;
        return params;
    }
};

LINK_WEAPON_TO_CLASS(weapon_gateofbabylon, CGateOfBabylonClient)
