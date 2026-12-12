#include "extdll.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_weapon_ids.h"

// The original Gravity Gun translation unit is not CLIENT_DLL-safe. Keep a
// metadata-only client registrator so Featureful can resolve its weapon slot,
// HUD position and model paths. AR2 and Big Cock use their real shared weapon
// classes from ar2.cpp and big_cock.cpp, just like Featureful native weapons.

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
        // Match the server weapon: preserve IN_ATTACK2 for SecondaryAttack.
        params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;
        return params;
    }
};

LINK_WEAPON_TO_CLASS(weapon_gravgun, CGravGunClient)
