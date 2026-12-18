#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "items.h"
#include "gamerules.h"

#ifndef CLIENT_DLL

namespace
{
bool g_bGunmodCoopDistributingPickup = false;

bool GunmodCoopCanShare()
{
    return g_pGameRules && g_pGameRules->IsCoOp();
}

template <typename GivePickup>
void GunmodCoopDistributeToLivingTeammates(CBasePlayer* source, GivePickup givePickup)
{
    if (!source || !GunmodCoopCanShare() || g_bGunmodCoopDistributingPickup)
        return;

    g_bGunmodCoopDistributingPickup = true;
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* teammate = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!teammate || teammate == source || !teammate->pev ||
            teammate->pev->deadflag != DEAD_NO || !teammate->IsAlive())
            continue;

        givePickup(teammate);
    }
    g_bGunmodCoopDistributingPickup = false;
}
}

// A weapon pickup is shared immediately with every living teammate.
// The guard prevents the teammate's own PlayerGotWeapon callback from
// recursively distributing the same pickup.
void GunmodCoop_OnPlayerGotWeapon(CBasePlayer* player, CBasePlayerWeapon* weapon)
{
    if (!player || !weapon || !weapon->pev || !weapon->pev->classname)
        return;

    const char* classname = STRING(weapon->pev->classname);
    if (!classname || !classname[0])
        return;

    GunmodCoopDistributeToLivingTeammates(player, [classname](CBasePlayer* teammate)
    {
        teammate->GiveNamedItem(classname);
    });
}

// Consumable map items (battery, healthkit, suit upgrades, etc.) are
// distributed through the same engine pickup path as the original Gunmod.
void GunmodCoop_OnPlayerGotItem(CBasePlayer* player, CItem* item)
{
    if (!player || !item || !item->pev || !item->pev->classname)
        return;

    const char* classname = STRING(item->pev->classname);
    if (!classname || !classname[0])
        return;

    GunmodCoopDistributeToLivingTeammates(player, [classname](CBasePlayer* teammate)
    {
        teammate->GiveNamedItem(classname);
    });
}

// Ammo is shared as an amount rather than spawning a second ammo entity.
// Dead teammates are deliberately skipped; persistence for respawned players
// is handled by the Co-op inventory/checkpoint layer, not by this pickup hook.
void GunmodCoop_OnPlayerGotAmmo(CBasePlayer* player, const char* ammoName, int amount)
{
    if (!player || !ammoName || !ammoName[0] || amount <= 0)
        return;

    GunmodCoopDistributeToLivingTeammates(player, [ammoName, amount](CBasePlayer* teammate)
    {
        teammate->GiveAmmo(amount, ammoName);
    });
}

#endif // CLIENT_DLL
