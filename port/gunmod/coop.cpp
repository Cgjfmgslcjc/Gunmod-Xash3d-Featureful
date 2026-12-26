#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "items.h"
#include "gamerules.h"
#include "coop_checkpoint_state.h"
#include "gunmod_rules.h"

#ifndef CLIENT_DLL

namespace
{
bool g_bGunmodCoopDistributingPickup = false;
bool g_bGunmodCoopSuitShared = false;
bool g_bGunmodCoopCrowbarShared = false;
constexpr int MAX_GUNMOD_COOP_SHARED_WEAPONS = 64;
char g_szGunmodCoopSharedWeapons[MAX_GUNMOD_COOP_SHARED_WEAPONS][32] = {};
int g_iGunmodCoopSharedWeaponCount = 0;

void GunmodCoopRememberWeapon(const char* classname)
{
    if (!classname || !classname[0])
        return;

    for (int i = 0; i < g_iGunmodCoopSharedWeaponCount; ++i)
    {
        if (strcmp(g_szGunmodCoopSharedWeapons[i], classname) == 0)
            return;
    }

    if (g_iGunmodCoopSharedWeaponCount >= MAX_GUNMOD_COOP_SHARED_WEAPONS)
    {
        ALERT(at_error, "Gunmod Co-op: shared weapon list is full; cannot remember %s\n", classname);
        return;
    }

    strncpy(g_szGunmodCoopSharedWeapons[g_iGunmodCoopSharedWeaponCount],
        classname, sizeof(g_szGunmodCoopSharedWeapons[0]) - 1);
    ++g_iGunmodCoopSharedWeaponCount;
}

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
void GunmodCoopEnsureCheckpointMap();
bool GunmodCoopApplyCheckpoint(CBasePlayer* player, int index);
extern int g_iGunmodCoopPendingCheckpoint[33];
} 

// Regrant the shared weapon set after a teammate respawns or joins.
void GunmodCoop_OnPlayerSpawn(CBasePlayer* player)
{
    if (!player || !GunmodCoopCanShare())
        return;

    if (g_bGunmodCoopDistributingPickup)
        return;

    // GiveNamedItem() re-enters PlayerGotWeapon. Suppress redistribution
    // during this restore so one player's respawn cannot duplicate weapons
    // for every other teammate.
    g_bGunmodCoopDistributingPickup = true;
    for (int i = 0; i < g_iGunmodCoopSharedWeaponCount; ++i)
    {
        const char* classname = g_szGunmodCoopSharedWeapons[i];
        if (classname[0] && !player->HasNamedPlayerItem(classname))
            player->GiveNamedItem(classname);
    }
    // The HEV suit is not a spawn default in story Co-op. Once the first
    // player collects it, remember that unlock and restore it for teammates.
    if (g_bGunmodCoopSuitShared)
        player->pev->weapons |= (1 << WEAPON_SUIT);
    else
        player->pev->weapons &= ~(1 << WEAPON_SUIT);

    // The first crowbar pickup is shared once. It also unlocks the Gravity Gun
    // for every current and future Co-op participant.
    if (g_bGunmodCoopCrowbarShared)
    {
        if (!player->HasNamedPlayerItem("weapon_crowbar"))
            player->GiveNamedItem("weapon_crowbar");
        if (!player->HasNamedPlayerItem("weapon_gravgun"))
            player->GiveNamedItem("weapon_gravgun");
    }

    g_bGunmodCoopDistributingPickup = false;

    if (!GunmodRules_CoopCheckpointsEnabled())
        return;

    GunmodCoopEnsureCheckpointMap();
    const int playerIndex = ENTINDEX(player->edict());
    if (playerIndex > 0 && playerIndex < (int)ARRAYSIZE(g_iGunmodCoopPendingCheckpoint) &&
        g_iGunmodCoopPendingCheckpoint[playerIndex] > 0)
    {
        const int checkpointIndex = g_iGunmodCoopPendingCheckpoint[playerIndex] - 1;
        g_iGunmodCoopPendingCheckpoint[playerIndex] = 0;
        GunmodCoopApplyCheckpoint(player, checkpointIndex);
    }
}

// Only the first crowbar acquisition is shared. The story unlocks the
// Gravity Gun alongside that first crowbar; later crowbar pickups do nothing.
void GunmodCoop_OnPlayerGotWeapon(CBasePlayer* player, CBasePlayerWeapon* weapon)
{
    if (!player || !weapon || !weapon->pev || !weapon->pev->classname ||
        !GunmodCoopCanShare() || g_bGunmodCoopDistributingPickup)
        return;

    const char* classname = STRING(weapon->pev->classname);
    if (!classname || strcmp(classname, "weapon_crowbar") != 0 ||
        g_bGunmodCoopCrowbarShared)
        return;

    g_bGunmodCoopCrowbarShared = true;
    GunmodCoopRememberWeapon(classname);
    GunmodCoopDistributeToLivingTeammates(player, [classname](CBasePlayer* teammate)
    {
        teammate->GiveNamedItem(classname);
        if (!teammate->HasNamedPlayerItem("weapon_gravgun"))
            teammate->GiveNamedItem("weapon_gravgun");
    });

    if (!player->HasNamedPlayerItem("weapon_gravgun"))
        player->GiveNamedItem("weapon_gravgun");
}

// The first successful HEV suit pickup is shared once. Suit ownership is a
// player weapon bit, not a weapon entity, so set the bit directly on teammates.
void GunmodCoop_OnPlayerGotItem(CBasePlayer* player, CItem* item)
{
    if (!player || !item || !item->pev || !item->pev->classname ||
        !GunmodCoopCanShare() || g_bGunmodCoopSuitShared)
        return;

    const char* classname = STRING(item->pev->classname);
    if (!classname || strcmp(classname, "item_suit") != 0)
        return;

    g_bGunmodCoopSuitShared = true;
    GunmodCoopDistributeToLivingTeammates(player, [](CBasePlayer* teammate)
    {
        teammate->pev->weapons |= (1 << WEAPON_SUIT);
    });
}

// Weapon ammunition is intentionally personal in story Co-op.
void GunmodCoop_OnPlayerGotAmmo(CBasePlayer* player, const char* ammoName, int amount)
{
    (void)player;
    (void)ammoName;
    (void)amount;
}


namespace
{
char g_szGunmodCoopCheckpointMap[32] = {};
int g_iGunmodCoopPendingCheckpoint[33] = {};

void GunmodCoopEnsureCheckpointMap()
{
    const char* mapName = STRING(gpGlobals->mapname);
    if (!mapName || !mapName[0] || strcmp(g_szGunmodCoopCheckpointMap, mapName) == 0)
        return;

    // Checkpoint records live in a saveable, across-transition server entity.
    // Only the per-client respawn queue is map/session-local.
    memset(g_iGunmodCoopPendingCheckpoint, 0, sizeof(g_iGunmodCoopPendingCheckpoint));
    strncpy(g_szGunmodCoopCheckpointMap, mapName, sizeof(g_szGunmodCoopCheckpointMap) - 1);
}

bool GunmodCoopApplyCheckpoint(CBasePlayer* player, int index)
{
    if (!player || !player->pev)
        return false;

    GunmodCoopCheckpointData checkpoint = {};
    const char* currentMap = STRING(gpGlobals->mapname);
    if (!currentMap || !GunmodCoopCheckpoint_Read(currentMap, index, checkpoint))
        return false;

    UTIL_SetOrigin(player->pev, checkpoint.origin);
    player->pev->angles = checkpoint.angles;
    player->pev->v_angle = checkpoint.viewAngles;
    player->pev->velocity = checkpoint.velocity;
    player->pev->fixangle = 1;
    return true;
}
}

void GunmodCoop_OnPlayerKilled(CBasePlayer* player)
{
    if (!player || !GunmodCoopCanShare() || !GunmodRules_CoopCheckpointsEnabled())
        return;

    GunmodCoopEnsureCheckpointMap();
    const char* mapName = STRING(gpGlobals->mapname);
    const int checkpointCount = GunmodCoopCheckpoint_Count(mapName);
    if (!checkpointCount)
    {
        ClientPrint(player->pev, HUD_PRINTTALK, "No Co-op checkpoints are available.\n");
        return;
    }

    ClientPrint(player->pev, HUD_PRINTTALK, "You died. Available Co-op checkpoints:\n");
    for (int i = 0; i < checkpointCount; ++i)
    {
        GunmodCoopCheckpointData checkpoint = {};
        if (GunmodCoopCheckpoint_Read(mapName, i, checkpoint))
            ClientPrint(player->pev, HUD_PRINTTALK,
                UTIL_VarArgs("%d: %s\n", i, checkpoint.displayName));
    }
    ClientPrint(player->pev, HUD_PRINTTALK, "Use coop_loadcheckpoint <index> to respawn at one.\n");
}


// Map-local checkpoints are deliberately separate from Featureful's
// keepinventory transition save/restore system.
bool GunmodCoop_ClientCommand(CBasePlayer* player, const char* command)
{
    if (!player || !command || !GunmodCoopCanShare())
        return false;

    if (!GunmodRules_CoopCheckpointsEnabled())
    {
        if (strncmp(command, "coop_checkpoint", 15) == 0 || strcmp(command, "coop_loadcheckpoint") == 0)
        {
            ClientPrint(player->pev, HUD_PRINTTALK, "Co-op checkpoints are disabled by mp_coop_checkpoints.\n");
            return true;
        }
        return false;
    }

    GunmodCoopEnsureCheckpointMap();

    if (strcmp(command, "coop_checkpoint") == 0)
    {
        if (!player->IsAlive())
        {
            ClientPrint(player->pev, HUD_PRINTTALK, "You must be alive to create a checkpoint.\n");
            return true;
        }

        GunmodCoopCheckpointData checkpoint = {};
        const char* playerName = STRING(player->pev->netname);
        snprintf(checkpoint.displayName, sizeof(checkpoint.displayName), "%.18s %d",
            playerName ? playerName : "Player", (int)(gpGlobals->time / 60));
        checkpoint.origin = player->pev->origin;
        checkpoint.angles = player->pev->angles;
        checkpoint.viewAngles = player->pev->v_angle;
        checkpoint.velocity = player->pev->velocity;
        if (!GunmodCoopCheckpoint_Push(g_szGunmodCoopCheckpointMap, checkpoint))
        {
            ClientPrint(player->pev, HUD_PRINTTALK, "Could not create Co-op checkpoint.\n");
            return true;
        }

        ClientPrint(player->pev, HUD_PRINTTALK,
            UTIL_VarArgs("Co-op checkpoint created: %s\n", checkpoint.displayName));
        return true;
    }

    if (strcmp(command, "coop_loadcheckpoint") == 0)
    {
        const int index = CMD_ARGC() > 1 ? atoi(CMD_ARGV(1)) : 0;
        const int checkpointCount = GunmodCoopCheckpoint_Count(g_szGunmodCoopCheckpointMap);
        if (index < 0 || index >= checkpointCount)
        {
            ClientPrint(player->pev, HUD_PRINTTALK, "Invalid checkpoint index. Use coop_checkpoint_list.\n");
            return true;
        }

        if (!player->IsAlive())
        {
            const int playerIndex = ENTINDEX(player->edict());
            if (playerIndex > 0 && playerIndex < (int)ARRAYSIZE(g_iGunmodCoopPendingCheckpoint))
            {
                g_iGunmodCoopPendingCheckpoint[playerIndex] = index + 1;
                ClientPrint(player->pev, HUD_PRINTTALK, "Checkpoint queued for your next spawn.\n");
            }
            return true;
        }

        if (!GunmodCoopApplyCheckpoint(player, index))
            ClientPrint(player->pev, HUD_PRINTTALK, "Checkpoint belongs to another map.\n");
        return true;
    }

    if (strcmp(command, "coop_checkpoint_list") == 0)
    {
        const int checkpointCount = GunmodCoopCheckpoint_Count(g_szGunmodCoopCheckpointMap);
        for (int i = 0; i < checkpointCount; ++i)
        {
            GunmodCoopCheckpointData checkpoint = {};
            if (GunmodCoopCheckpoint_Read(g_szGunmodCoopCheckpointMap, i, checkpoint))
                ClientPrint(player->pev, HUD_PRINTTALK,
                    UTIL_VarArgs("%d: %s\n", i, checkpoint.displayName));
        }
        if (!checkpointCount)
            ClientPrint(player->pev, HUD_PRINTTALK, "No checkpoints on this map.\n");
        return true;
    }

    return false;
}


void GunmodCoop_OnAutosave(CBasePlayer* player)
{
    if (!player || !player->pev || !player->IsAlive() ||
        !GunmodCoopCanShare() || !GunmodRules_CoopCheckpointsEnabled())
        return;

    GunmodCoopEnsureCheckpointMap();
    GunmodCoopCheckpointData checkpoint = {};
    snprintf(checkpoint.displayName, sizeof(checkpoint.displayName), "autosave %d",
        (int)(gpGlobals->time / 60));
    checkpoint.origin = player->pev->origin;
    checkpoint.angles = player->pev->angles;
    checkpoint.viewAngles = player->pev->v_angle;
    checkpoint.velocity = player->pev->velocity;
    GunmodCoopCheckpoint_Push(g_szGunmodCoopCheckpointMap, checkpoint);
}

void GunmodCoop_OnBeforeChangeLevel()
{
    if (!GunmodCoopCanShare())
        return;

    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (player && player->IsAlive() && player->pev)
        {
            GunmodCoopCheckpoint_PrepareTransition(player->pev->origin);
            return;
        }
    }
}

#endif // CLIENT_DLL
