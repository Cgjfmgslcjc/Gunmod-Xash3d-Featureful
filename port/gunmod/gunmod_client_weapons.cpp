#include "extdll.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_weapon_ids.h"

// Client-side mirrors for server-authoritative Gunmod weapons.
//
// The gameplay implementations are deliberately compiled into the server
// library only. The client keeps lightweight registry entries so Featureful's
// weapon ID, HUD and model metadata lookups remain valid without running
// Gunmod's custom attack/prediction code in client.dll.

class CGravGunClient final : public CConfigurableWeapon
{
public:
    int WeaponId() const override { return WEAPON_GRAVGUN; }
    bool IsEnabledInMod() override { return true; }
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

class CAR2Client final : public CConfigurableWeapon
{
public:
    int WeaponId() const override { return WEAPON_AR2; }
    bool IsEnabledInMod() override { return true; }
    bool UseDecrement() override { return false; }

    bool GetItemInfo(ItemInfo* info) override
    {
        if (!info)
            return false;
        info->iSlot = 2;
        info->iPosition = 3;
        return true;
    }

    WeaponParameters GetDefaultParameters() const override
    {
        WeaponParameters params;
        params.initialAmmoAmount = 30;
        params.maxClip = 30;
        params.ammoName = "AR2";
        params.secondaryAmmoName = "AR2grenades";
        params.worldModel = "models/w_ar2.mdl";
        params.viewModel = "models/v_ar2.mdl";
        params.playerModel = "models/p_ar2.mdl";
        params.playerAnimExt = "mp5";
        params.priority = 25;
        return params;
    }
};

class CBigCockClient final : public CConfigurableWeapon
{
public:
    int WeaponId() const override { return WEAPON_BIG_COCK; }
    bool IsEnabledInMod() override { return true; }
    bool UseDecrement() override { return false; }

    bool GetItemInfo(ItemInfo* info) override
    {
        if (!info)
            return false;
        info->iSlot = 1;
        info->iPosition = 3;
        return true;
    }

    WeaponParameters GetDefaultParameters() const override
    {
        WeaponParameters params;
        params.initialAmmoAmount = 17;
        params.maxClip = 14;
        params.ammoName = "9mm";
        params.worldModel = "models/w_9mmcockgunn.mdl";
        params.viewModel = "models/v_9mmcockgunn.mdl";
        params.playerModel = "models/p_9mmcockgunn.mdl";
        params.playerAnimExt = "onehanded";
        params.priority = 21;
        return params;
    }
};

LINK_WEAPON_TO_CLASS(weapon_gravgun, CGravGunClient)
LINK_WEAPON_TO_CLASS(weapon_ar2, CAR2Client)
LINK_WEAPON_TO_CLASS(weapon_big_cock, CBigCockClient)
