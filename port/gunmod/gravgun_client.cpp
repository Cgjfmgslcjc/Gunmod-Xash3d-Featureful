#include "extdll.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_weapon_ids.h"

// Client-side registry mirror for the server-owned Gravity Gun.
// The authoritative weapon implementation and all world interaction remain
// in gravgun.cpp, which is compiled only into the server DLL.
class CGravGunClient final : public CBasePlayerWeapon
{
public:
    int WeaponId() const override { return WEAPON_GRAVGUN; }
    // The server decides whether the custom weapon is available; keep its
    // client registry mirror present so WeaponList/HUD metadata can resolve.
    bool IsEnabledInMod() override { return true; }
    // The authoritative Gravity Gun is server-driven; match the server
    // implementation and keep the client prediction path disabled.
    bool UseDecrement() override { return false; }

    bool GetItemInfo(ItemInfo* info) override
    {
        if (!info)
            return false;
        info->iSlot = 0;
        info->iPosition = 3;
        return true;
    }

    WeaponParameters GetDefaultParameters() const override
    {
        WeaponParameters params;
        params.maxClip = WEAPON_NOCLIP;
        params.viewModel = "models/v_gravcannon.mdl";
        params.playerModel = "models/p_gravcannon.mdl";
        params.worldModel = "models/w_gravcannon.mdl";
        params.playerAnimExt = "gauss";
        params.priority = 20;
        return params;
    }
};

LINK_WEAPON_TO_CLASS(weapon_gravgun, CGravGunClient)
