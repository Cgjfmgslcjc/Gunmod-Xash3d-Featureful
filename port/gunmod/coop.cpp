#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "pm_shared.h"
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

struct GunmodCoopTransitionPosition
{
    bool active;
    char playerName[32];
    Vector landmarkOffset;
    Vector angles;
    Vector viewAngles;
    Vector velocity;
};

GunmodCoopTransitionPosition g_GunmodCoopTransitionPositions[33] = {};
char g_szGunmodCoopTransitionLandmark[32] = {};
bool g_bGunmodCoopTransitionPositionsPending = false;

constexpr int MAX_GUNMOD_COOP_SHARED_WEAPONS = 64;
char g_szGunmodCoopSharedWeapons[MAX_GUNMOD_COOP_SHARED_WEAPONS][32] = {};
int g_iGunmodCoopSharedWeaponCount = 0;

struct GunmodCoopSpawnCollisionState
{
    edict_t* playerEdict;
    int serialNumber;
    float protectedUntil;
};

GunmodCoopSpawnCollisionState g_GunmodCoopSpawnCollision[33] = {};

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
struct GunmodCoopTransitionObserverState
{
    bool active;
    edict_t* playerEdict;
    int serialNumber;
    Vector origin;
    Vector viewOffset;
    int solid;
    int takeDamage;
    int moveType;
    int effects;
    int hideHud;
    unsigned int physicsFlags;
    int iuser1;
    int iuser2;
    int iuser3;
    int fixAngle;
    int observerLastMode;
    int observerWeapon;
    float nextObserverInput;
};

GunmodCoopTransitionObserverState g_GunmodCoopTransitionObservers[33] = {};

int GunmodCoopPlayerIndex(CBasePlayer* player)
{
    if (!player || !player->pev)
        return 0;
    const int index = ENTINDEX(player->edict());
    return index > 0 && index < (int)ARRAYSIZE(g_GunmodCoopTransitionObservers) ? index : 0;
}

bool GunmodCoopTransitionStateMatches(CBasePlayer* player, const GunmodCoopTransitionObserverState& state)
{
    return player && state.active && state.playerEdict == player->edict() &&
        state.serialNumber == player->edict()->serialnumber;
}

void GunmodCoopEnsureCheckpointMap();
bool GunmodCoopApplyCheckpoint(CBasePlayer* player, int index);
extern int g_iGunmodCoopPendingCheckpoint[33];
} 

// Use Featureful's native spectator controls without StartObserver(), which
// removes the player's inventory. Attack/secondary attack cycle teammates.
void GunmodCoop_BeginTransitionObserver(CBasePlayer* player)
{
    const int index = GunmodCoopPlayerIndex(player);
    if (!index || !GunmodCoopCanShare())
        return;

    GunmodCoopTransitionObserverState& state = g_GunmodCoopTransitionObservers[index];
    if (GunmodCoopTransitionStateMatches(player, state))
        return;

    state = {};
    state.active = true;
    state.playerEdict = player->edict();
    state.serialNumber = player->edict()->serialnumber;
    state.origin = player->pev->origin;
    state.viewOffset = player->pev->view_ofs;
    state.solid = player->pev->solid;
    state.takeDamage = player->pev->takedamage;
    state.moveType = player->pev->movetype;
    state.effects = player->pev->effects;
    state.hideHud = player->m_iHideHUD;
    state.physicsFlags = player->m_afPhysicsFlags;
    state.iuser1 = player->pev->iuser1;
    state.iuser2 = player->pev->iuser2;
    state.iuser3 = player->pev->iuser3;
    state.fixAngle = player->pev->fixangle;
    state.observerLastMode = player->m_iObserverLastMode;
    state.observerWeapon = player->m_iObserverWeapon;
    state.nextObserverInput = player->m_flNextObserverInput;

    player->m_hObserverTarget = 0;
    player->m_afPhysicsFlags |= PFLAG_OBSERVER;
    player->m_iHideHUD = HIDEHUD_HEALTH | HIDEHUD_FLASHLIGHT | HIDEHUD_WEAPONS;
    player->pev->view_ofs = g_vecZero;
    player->pev->fixangle = 1;
    player->pev->solid = SOLID_NOT;
    player->pev->takedamage = DAMAGE_NO;
    player->pev->movetype = MOVETYPE_NONE;
    player->pev->effects |= EF_NODRAW;
    player->m_flNextObserverInput = 0.0f;
    player->Observer_SetMode(OBS_IN_EYE);
    UTIL_SetOrigin(player->pev, state.origin);

    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* watcher = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!watcher || watcher == player || !watcher->IsObserver())
            continue;
        if (watcher->pev->iuser1 == OBS_ROAMING)
            watcher->Observer_SetMode(OBS_IN_EYE);
        else if (watcher->m_hObserverTarget == player)
            watcher->Observer_FindNextPlayer(false);
    }
}

bool GunmodCoop_IsTransitionObserver(CBasePlayer* player)
{
    const int index = GunmodCoopPlayerIndex(player);
    if (!index)
        return false;
    const GunmodCoopTransitionObserverState& state = g_GunmodCoopTransitionObservers[index];
    return GunmodCoopTransitionStateMatches(player, state) && player->IsObserver();
}

void GunmodCoop_KeepTransitionObserverOrigins()
{
    for (int i = 1; i <= gpGlobals->maxClients && i < (int)ARRAYSIZE(g_GunmodCoopTransitionObservers); ++i)
    {
        GunmodCoopTransitionObserverState& state = g_GunmodCoopTransitionObservers[i];
        if (!state.active)
            continue;
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!GunmodCoopTransitionStateMatches(player, state))
        {
            state.active = false;
            continue;
        }
        UTIL_SetOrigin(player->pev, state.origin);
    }
}

void GunmodCoop_EndTransitionObserver(CBasePlayer* player)
{
    const int index = GunmodCoopPlayerIndex(player);
    if (!index)
        return;
    GunmodCoopTransitionObserverState& state = g_GunmodCoopTransitionObservers[index];
    if (!GunmodCoopTransitionStateMatches(player, state))
    {
        state.active = false;
        return;
    }

    // Featureful has already placed the player at the new map's landmark.
    // Restore observer flags, but never restore the previous map's origin.
    player->pev->view_ofs = state.viewOffset;
    player->pev->solid = state.solid;
    player->pev->takedamage = state.takeDamage;
    player->pev->movetype = state.moveType;
    if (state.effects & EF_NODRAW)
        player->pev->effects |= EF_NODRAW;
    else
        player->pev->effects &= ~EF_NODRAW;
    player->m_iHideHUD = state.hideHud;
    player->m_afPhysicsFlags = state.physicsFlags;
    player->pev->iuser1 = state.iuser1;
    player->pev->iuser2 = state.iuser2;
    player->pev->iuser3 = state.iuser3;
    player->pev->fixangle = state.fixAngle;
    player->m_iObserverLastMode = state.observerLastMode;
    player->m_iObserverWeapon = state.observerWeapon;
    player->m_flNextObserverInput = state.nextObserverInput;
    player->m_hObserverTarget = 0;
    state.active = false;
}

// Multiplayer Co-op changes maps with "changelevel <map>", which does not
// apply the single-player Landmark offset to every player. Preserve each
// participant's position relative to the paired info_landmark.
void GunmodCoop_CaptureTransitionPositions(const char* landmarkName)
{
    if (!GunmodCoopCanShare() || !landmarkName || !landmarkName[0])
        return;
    edict_t* landmark = FIND_ENTITY_BY_TARGETNAME(NULL, landmarkName);
    while (!FNullEnt(landmark) && !FClassnameIs(landmark, "info_landmark"))
        landmark = FIND_ENTITY_BY_TARGETNAME(landmark, landmarkName);
    if (FNullEnt(landmark))
    {
        ALERT(at_error, "Gunmod Co-op: source landmark %s not found; using map spawn points.\n", landmarkName);
        return;
    }

    memset(g_GunmodCoopTransitionPositions, 0, sizeof(g_GunmodCoopTransitionPositions));
    strncpy(g_szGunmodCoopTransitionLandmark, landmarkName, sizeof(g_szGunmodCoopTransitionLandmark) - 1);
    const Vector landmarkOrigin = landmark->v.origin;
    for (int i = 1; i <= gpGlobals->maxClients && i < (int)ARRAYSIZE(g_GunmodCoopTransitionPositions); ++i)
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!player || !player->pev || player->pev->deadflag != DEAD_NO || !player->IsAlive())
            continue;
        GunmodCoopTransitionPosition& state = g_GunmodCoopTransitionPositions[i];
        state.active = true;
        const char* playerName = STRING(player->pev->netname);
        if (playerName)
            strncpy(state.playerName, playerName, sizeof(state.playerName) - 1);
        state.landmarkOffset = player->pev->origin - landmarkOrigin;
        state.angles = player->pev->angles;
        state.viewAngles = player->pev->v_angle;
        state.velocity = player->pev->velocity;
    }
    g_bGunmodCoopTransitionPositionsPending = true;
}

void GunmodCoop_ApplyTransitionPosition(CBasePlayer* player)
{
    if (!player || !player->pev || !g_bGunmodCoopTransitionPositionsPending)
        return;
    edict_t* landmark = FIND_ENTITY_BY_TARGETNAME(NULL, g_szGunmodCoopTransitionLandmark);
    while (!FNullEnt(landmark) && !FClassnameIs(landmark, "info_landmark"))
        landmark = FIND_ENTITY_BY_TARGETNAME(landmark, g_szGunmodCoopTransitionLandmark);
    if (FNullEnt(landmark))
        return;

    const char* playerName = STRING(player->pev->netname);
    int savedIndex = 0;
    const int playerIndex = ENTINDEX(player->edict());
    if (playerIndex > 0 && playerIndex < (int)ARRAYSIZE(g_GunmodCoopTransitionPositions))
    {
        const GunmodCoopTransitionPosition& bySlot = g_GunmodCoopTransitionPositions[playerIndex];
        if (bySlot.active && playerName && strcmp(bySlot.playerName, playerName) == 0)
            savedIndex = playerIndex;
    }
    if (!savedIndex && playerName && playerName[0])
    {
        for (int i = 1; i < (int)ARRAYSIZE(g_GunmodCoopTransitionPositions); ++i)
        {
            const GunmodCoopTransitionPosition& candidate = g_GunmodCoopTransitionPositions[i];
            if (candidate.active && strcmp(candidate.playerName, playerName) == 0)
            {
                savedIndex = i;
                break;
            }
        }
    }
    if (!savedIndex)
        return;

    GunmodCoopTransitionPosition& state = g_GunmodCoopTransitionPositions[savedIndex];
    UTIL_SetOrigin(player->pev, landmark->v.origin + state.landmarkOffset);
    player->pev->angles = state.angles;
    player->pev->v_angle = state.viewAngles;
    player->pev->velocity = state.velocity;
    player->pev->fixangle = 1;
    state.active = false;
    bool pending = false;
    for (int i = 1; i < (int)ARRAYSIZE(g_GunmodCoopTransitionPositions); ++i)
        pending = pending || g_GunmodCoopTransitionPositions[i].active;
    if (!pending)
    {
        g_bGunmodCoopTransitionPositionsPending = false;
        g_szGunmodCoopTransitionLandmark[0] = '\0';
    }
}

// Regrant the shared weapon set after a teammate respawns or joins.
void GunmodCoop_OnPlayerSpawn(CBasePlayer* player)
{
    if (!player)
        return;

    GunmodCoop_EndTransitionObserver(player);
    GunmodCoop_ApplyTransitionPosition(player);
    if (!GunmodCoopCanShare())
        return;

    const int spawnIndex = GunmodCoopPlayerIndex(player);
    if (spawnIndex > 0 && spawnIndex < (int)ARRAYSIZE(g_GunmodCoopSpawnCollision))
    {
        GunmodCoopSpawnCollisionState& collision = g_GunmodCoopSpawnCollision[spawnIndex];
        collision.playerEdict = player->edict();
        collision.serialNumber = player->edict()->serialnumber;
        collision.protectedUntil = GunmodRules_CoopSpawnNoCollisionEnabled()
            ? gpGlobals->time + 30.0f : gpGlobals->time;
    }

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
        player->SetJustSuit();
    else
        player->m_iItemsBits &= ~PLAYER_ITEM_SUIT;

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

// True while this Co-op player is inside the post-spawn collision grace period.
bool GunmodCoop_IsSpawnCollisionProtected(CBaseEntity* entity)
{
    if (!entity || !entity->IsPlayer() || !GunmodCoopCanShare() ||
        !GunmodRules_CoopSpawnNoCollisionEnabled() || !gpGlobals)
        return false;

    const int index = ENTINDEX(entity->edict());
    if (index <= 0 || index >= (int)ARRAYSIZE(g_GunmodCoopSpawnCollision))
        return false;

    const GunmodCoopSpawnCollisionState& state = g_GunmodCoopSpawnCollision[index];
    return state.playerEdict == entity->edict() &&
        state.serialNumber == entity->edict()->serialnumber &&
        gpGlobals->time < state.protectedUntil;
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
        teammate->SetJustSuit();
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
    if (player)
    {
        const int index = GunmodCoopPlayerIndex(player);
        if (index > 0)
            g_GunmodCoopSpawnCollision[index].protectedUntil = 0.0f;
    }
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
