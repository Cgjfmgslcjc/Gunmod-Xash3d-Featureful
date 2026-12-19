#include "extdll.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_weapon_ids.h"

// Configurable placeholder weapons. Featureful's CConfigurableWeapon supplies
// deploy, ammo, firing, reload, animation and sound behavior from weapon templates.
// These registrations intentionally add no weapon-specific attack implementation.

#ifdef CLIENT_DLL
// The client needs Featureful's weapon metadata registrator, but not the
// server-side entity factory emitted by LINK_WEAPON_TO_CLASS.
#define GUNMOD_LINK_PLACEHOLDER(entityName, className) \
namespace detail_##entityName { \
    static className instance; \
    static WeaponRegistrator registry(#entityName, &instance); \
}
#else
#define GUNMOD_LINK_PLACEHOLDER(entityName, className) \
LINK_WEAPON_TO_CLASS(entityName, className)
#endif

#define DEFINE_GUNMOD_PLACEHOLDER(className, entityName, weaponId, slot, position, view, player, world, anim, priority) \
class className final : public CConfigurableWeapon \
{ \
public: \
    int WeaponId() const override { return weaponId; } \
    bool IsEnabledInMod() override { return true; } \
    bool UseDecrement() override { return false; } \
    bool GetItemInfo(ItemInfo* info) override \
    { \
        if (!info) return false; \
        info->iSlot = slot; \
        info->iPosition = position; \
        return true; \
    } \
    WeaponParameters GetDefaultParameters() const override \
    { \
        WeaponParameters params; \
        params.maxClip = WEAPON_NOCLIP; \
        params.viewModel = view; \
        params.playerModel = player; \
        params.worldModel = world; \
        params.playerAnimExt = anim; \
        params.priority = priority; \
        return params; \
    } \
}; \
GUNMOD_LINK_PLACEHOLDER(entityName, className)

DEFINE_GUNMOD_PLACEHOLDER(CGunmodPistol3, weapon_pistol3, WEAPON_PISTOL3, 1, 9, "models/v_9mmhandgun.mdl", "models/p_9mmhandgun.mdl", "models/w_9mmhandgun.mdl", "onehanded", 40)
DEFINE_GUNMOD_PLACEHOLDER(CGunmodSMG3, weapon_smg3, WEAPON_SMG3, 1, 0, "models/v_9mmAR.mdl", "models/p_9mmAR.mdl", "models/w_9mmAR.mdl", "mp5", 41)
DEFINE_GUNMOD_PLACEHOLDER(CGunmodRifle3, weapon_rifle3, WEAPON_RIFLE3, 5, 0, "models/v_gauss.mdl", "models/p_gauss.mdl", "models/w_gauss.mdl", "gauss", 42)
DEFINE_GUNMOD_PLACEHOLDER(CGunmodShotgun3, weapon_shotgun3, WEAPON_SHOTGUN3, 4, 0, "models/v_shotgun.mdl", "models/p_shotgun.mdl", "models/w_shotgun.mdl", "shotgun", 43)
DEFINE_GUNMOD_PLACEHOLDER(CGunmodSniperRifle3, weapon_sniperrifle3, WEAPON_SNIPERRIFLE3, 6, 0, "models/v_crossbow.mdl", "models/p_crossbow.mdl", "models/w_crossbow.mdl", "bow", 44)
