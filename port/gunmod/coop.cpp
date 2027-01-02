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
#include "zombie_mode.h"

extern int gmsgShowMenu;
extern int g_teamplay;
extern bool GunmodCTF_ClientCommand(CBasePlayer* player, const char* command);

#ifndef CLIENT_DLL

namespace
{
bool g_bGunmodCoopDistributingPickup = false;
bool g_bGunmodCoopSuitShared = false;
bool g_bGunmodCoopCrowbarShared = false;

struct GunmodCoopTransitionPosition
{
    bool active;
    edict_t* playerEdict;
    int serialNumber;
    char playerName[32];
    Vector landmarkOffset;
    Vector angles;
    Vector viewAngles;
    Vector velocity;
};

GunmodCoopTransitionPosition g_GunmodCoopTransitionPositions[33] = {};

struct GunmodCoopPlayerLoadoutWeapon
{
    char classname[64];
    int clip;
};

struct GunmodCoopPlayerLoadout
{
    bool valid;
    char playerName[32];
    int weaponCount;
    GunmodCoopPlayerLoadoutWeapon weapons[MAX_WEAPONS];
    int ammo[MAX_AMMO_TYPES];
    char activeWeapon[64];
    bool longJump;
    int itemBits;
};

GunmodCoopPlayerLoadout g_GunmodCoopPlayerLoadouts[33] = {};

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
struct GunmodCoopDynamicSpawnPoint { edict_t* playerEdict; int serialNumber; bool valid; Vector origin; };
struct GunmodCoopJoinedPlayer { edict_t* playerEdict; int serialNumber; bool firstSpawnProcessed; };
struct GunmodCoopQueuedSpawn { bool active; Vector origin; };
struct GunmodCoopOverlapState { bool active; edict_t* playerEdict; int serialNumber; int originalSolid; };
struct GunmodCoopTransitionVoteState { bool active; float deadline; char mapName[32]; int votes[33]; edict_t* voterEdicts[33]; int voterSerials[33]; };
GunmodCoopDynamicSpawnPoint g_GunmodCoopSpawnPoints[33] = {};
GunmodCoopJoinedPlayer g_GunmodCoopJoinedPlayers[33] = {};
GunmodCoopQueuedSpawn g_GunmodCoopQueuedSpawns[33] = {};
GunmodCoopOverlapState g_GunmodCoopOverlap[33] = {};
GunmodCoopTransitionVoteState g_GunmodCoopTransitionVote = {};
// Co-op transitions are immediate once 3/5 of real players reach the exit.
// Voting remains an explicit server-admin opt-in via coop_vote_enable.
bool g_bGunmodCoopTransitionVoteEnabled = false;
char g_szGunmodCoopSessionMap[32] = {};
float g_flGunmodCoopMapStartTime = -1.0f;
float g_flGunmodCoopNextSpawnUpdate = 0.0f;
char g_szGunmodCoopForcedNextMap[32] = {};

struct GunmodCoopTransitionObserverState
{
    bool active;
    edict_t* playerEdict;
    int serialNumber;
    Vector origin;
    Vector angles;
    Vector viewAngles;
    Vector velocity;
    float enteredAt;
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
void GunmodCoopEnsureSessionClock();
bool GunmodCoopFindSafeSpawn(CBasePlayer* target, Vector& outOrigin);
void GunmodCoopUpdateSpawnPoints();
void GunmodCoopUpdateOverlapCollision();
bool GunmodCoopIsHuman(CBasePlayer* player);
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
    state.angles = player->pev->angles;
    state.viewAngles = player->pev->v_angle;
    state.velocity = player->pev->velocity;
    state.enteredAt = gpGlobals ? gpGlobals->time : 0.0f;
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
    player->pev->effects &= ~EF_NODRAW;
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
    const int oi=GunmodCoopPlayerIndex(player);
    if(oi>0&&oi<(int)ARRAYSIZE(g_GunmodCoopOverlap)){
        GunmodCoopOverlapState&ov=g_GunmodCoopOverlap[oi];ov.active=true;ov.playerEdict=player->edict();ov.serialNumber=player->edict()->serialnumber;ov.originalSolid=state.solid;
    }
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

    // All players must arrive at the first human finisher's absolute
    // transition position. Keep the offset relative to the paired landmark
    // so the shared point is translated correctly into the destination map.
    bool hasFirstFinisher = false;
    float firstFinisherTime = 0.0f;
    Vector sharedLandmarkOffset = g_vecZero;
    for (int i = 1; i <= gpGlobals->maxClients &&
         i < (int)ARRAYSIZE(g_GunmodCoopTransitionObservers); ++i)
    {
        const GunmodCoopTransitionObserverState& observer =
            g_GunmodCoopTransitionObservers[i];
        CBasePlayer* candidate = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!candidate || !GunmodCoopIsHuman(candidate) ||
            !GunmodCoopTransitionStateMatches(candidate, observer))
            continue;

        if (!hasFirstFinisher || observer.enteredAt < firstFinisherTime)
        {
            hasFirstFinisher = true;
            firstFinisherTime = observer.enteredAt;
            sharedLandmarkOffset = observer.origin - landmarkOrigin;
        }
    }

    if (!hasFirstFinisher)
        ALERT(at_error, "Gunmod Co-op: no first finisher observer found; falling back to individual transition positions.\n");

    // Save participant identity and their view transform independently, but
    // use the first finisher's shared location for every participant.
    // Transition observers have already had their live view state changed by
    // Observer_SetMode(), so use the transform captured before entering observer.
    for (int i = 1; i <= gpGlobals->maxClients && i < (int)ARRAYSIZE(g_GunmodCoopTransitionPositions); ++i)
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!player || !player->pev)
            continue;

        const GunmodCoopTransitionObserverState& observer = g_GunmodCoopTransitionObservers[i];
        const bool wasTransitionObserver = GunmodCoopTransitionStateMatches(player, observer);
        const Vector sourceOrigin = wasTransitionObserver ? observer.origin : player->pev->origin;
        const Vector sourceAngles = wasTransitionObserver ? observer.angles : player->pev->angles;
        const Vector sourceViewAngles = wasTransitionObserver ? observer.viewAngles : player->pev->v_angle;
        const Vector sourceVelocity = wasTransitionObserver ? observer.velocity : player->pev->velocity;

        GunmodCoopTransitionPosition& state = g_GunmodCoopTransitionPositions[i];
        state.active = true;
        state.playerEdict = player->edict();
        state.serialNumber = player->edict()->serialnumber;
        const char* playerName = STRING(player->pev->netname);
        if (playerName)
            strncpy(state.playerName, playerName, sizeof(state.playerName) - 1);
        state.landmarkOffset = hasFirstFinisher
            ? sharedLandmarkOffset
            : sourceOrigin - landmarkOrigin;
        state.angles = sourceAngles;
        state.viewAngles = sourceViewAngles;
        state.velocity = sourceVelocity;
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
        if (bySlot.active && bySlot.playerEdict == player->edict() &&
            bySlot.serialNumber == player->edict()->serialnumber)
            savedIndex = playerIndex;
    }
    if (!savedIndex && playerName && playerName[0])
    {
        for (int i = 1; i < (int)ARRAYSIZE(g_GunmodCoopTransitionPositions); ++i)
        {
            const GunmodCoopTransitionPosition& candidate = g_GunmodCoopTransitionPositions[i];
            if (candidate.active &&
                ((candidate.playerEdict == player->edict() &&
                  candidate.serialNumber == player->edict()->serialnumber) ||
                 (playerName && playerName[0] && strcmp(candidate.playerName, playerName) == 0)))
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

    // A previous map or movement effect may leave a roll/punch angle behind.
    // Keep the saved heading and pitch, but always start the next map level.
    player->pev->angles.z = 0.0f;
    player->pev->v_angle.z = 0.0f;
    player->pev->punchangle = g_vecZero;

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


void GunmodCoop_CapturePlayerLoadouts()
{
    if (!GunmodCoopCanShare())
        return;

    memset(g_GunmodCoopPlayerLoadouts, 0, sizeof(g_GunmodCoopPlayerLoadouts));
    for (int i = 1; i <= gpGlobals->maxClients &&
         i < (int)ARRAYSIZE(g_GunmodCoopPlayerLoadouts); ++i)
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!player || !player->pev || !GunmodCoopIsHuman(player))
            continue;

        GunmodCoopPlayerLoadout& snapshot = g_GunmodCoopPlayerLoadouts[i];
        const char* name = STRING(player->pev->netname);
        if (name)
            strncpy(snapshot.playerName, name, sizeof(snapshot.playerName) - 1);

        for (int slot = 0; slot < MAX_WEAPONS; ++slot)
        {
            CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[slot];
            if (!weapon || !weapon->pev || !weapon->pev->classname ||
                snapshot.weaponCount >= MAX_WEAPONS)
                continue;
            const char* classname = STRING(weapon->pev->classname);
            if (!classname || !classname[0])
                continue;
            GunmodCoopPlayerLoadoutWeapon& saved =
                snapshot.weapons[snapshot.weaponCount++];
            strncpy(saved.classname, classname, sizeof(saved.classname) - 1);
            saved.clip = weapon->m_iClip;
            if (weapon == player->m_pActiveItem)
                strncpy(snapshot.activeWeapon, classname,
                    sizeof(snapshot.activeWeapon) - 1);
        }

        memcpy(snapshot.ammo, player->m_rgAmmo, sizeof(snapshot.ammo));
        snapshot.longJump = player->m_fLongJump;
        snapshot.itemBits = player->m_iItemsBits;
        snapshot.valid = true;
    }
}

bool GunmodCoop_RestorePlayerLoadout(CBasePlayer* player)
{
    if (!player || !player->pev || !GunmodCoopCanShare())
        return false;

    const int index = GunmodCoopPlayerIndex(player);
    if (!index)
        return false;

    GunmodCoopPlayerLoadout* snapshot = &g_GunmodCoopPlayerLoadouts[index];
    const char* name = STRING(player->pev->netname);
    if (!snapshot->valid || !name || strcmp(snapshot->playerName, name) != 0)
    {
        snapshot = NULL;
        if (name && name[0])
        {
            for (int i = 1; i < (int)ARRAYSIZE(g_GunmodCoopPlayerLoadouts); ++i)
            {
                GunmodCoopPlayerLoadout& candidate = g_GunmodCoopPlayerLoadouts[i];
                if (candidate.valid && strcmp(candidate.playerName, name) == 0)
                {
                    snapshot = &candidate;
                    break;
                }
            }
        }
    }
    if (!snapshot || !snapshot->valid)
        return false;

    player->RemoveAllWeapons();
    player->RemoveAllAmmo();
    for (int i = 0; i < snapshot->weaponCount; ++i)
    {
        const GunmodCoopPlayerLoadoutWeapon& saved = snapshot->weapons[i];
        if (!saved.classname[0])
            continue;
        player->GiveNamedItem(saved.classname);
        CBasePlayerWeapon* restored = player->GetWeaponByName(saved.classname);
        if (restored)
        {
            restored->m_iClip = saved.clip;
            restored->m_iClientClip = -1;
        }
    }

    memcpy(player->m_rgAmmo, snapshot->ammo, sizeof(snapshot->ammo));
    player->m_fLongJump = snapshot->longJump;
    player->m_iItemsBits = snapshot->itemBits;
    if (snapshot->activeWeapon[0] &&
        player->HasNamedPlayerItem(snapshot->activeWeapon))
        player->SelectItem(snapshot->activeWeapon);
    else
        player->SwitchToBestWeapon();

    snapshot->valid = false;
    return true;
}

void GunmodCoop_Think()
{
    if(!gpGlobals||!GunmodCoopCanShare())return;
    GunmodCoopEnsureSessionClock();GunmodCoopUpdateSpawnPoints();GunmodCoopUpdateOverlapCollision();GunmodCoop_KeepTransitionObserverOrigins();
}

// Regrant the shared weapon set after a teammate respawns or joins.
void GunmodCoop_OnPlayerSpawn(CBasePlayer* player)
{
    if (!player)
        return;

    GunmodCoopEnsureSessionClock();
    GunmodCoop_EndTransitionObserver(player);
    GunmodCoop_ApplyTransitionPosition(player);
    const int spawnIndex=GunmodCoopPlayerIndex(player);
    if(spawnIndex>0&&spawnIndex<(int)ARRAYSIZE(g_GunmodCoopJoinedPlayers)){
        GunmodCoopJoinedPlayer&joined=g_GunmodCoopJoinedPlayers[spawnIndex];
        if(joined.playerEdict!=player->edict()||joined.serialNumber!=player->edict()->serialnumber){joined.playerEdict=player->edict();joined.serialNumber=player->edict()->serialnumber;joined.firstSpawnProcessed=false;}
        if(!joined.firstSpawnProcessed){joined.firstSpawnProcessed=true;if(GunmodCoopIsHuman(player)&&gpGlobals->time-g_flGunmodCoopMapStartTime>3.0f){
            player->StartObserver(player->pev->origin,player->pev->angles);
            ClientPrint(player->pev,HUD_PRINTCENTER,"Late join: use coop_players, then coop_spawn <player slot> to join the team.\n");return;}}
        GunmodCoopQueuedSpawn&queued=g_GunmodCoopQueuedSpawns[spawnIndex];
        if(queued.active){UTIL_SetOrigin(player->pev,queued.origin);player->pev->velocity=g_vecZero;player->pev->fixangle=1;queued.active=false;
            GunmodCoopOverlapState&ov=g_GunmodCoopOverlap[spawnIndex];ov.active=true;ov.playerEdict=player->edict();ov.serialNumber=player->edict()->serialnumber;ov.originalSolid=SOLID_SLIDEBOX;}
    }
    if (!GunmodCoopCanShare())
        return;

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

    // Restore the inventory snapshot after native spawn defaults and shared
    // Co-op unlocks have been applied. Normal respawns have no valid snapshot.
    GunmodCoop_RestorePlayerLoadout(player);

    // Co-op uses its own inventory persistence, so add the same five random
    // starter weapons once without stripping shared or restored equipment.
    GunmodZombie_GiveSpawnLoadout(player, true);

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

void GunmodCoopEnsureSessionClock()
{
    if (!gpGlobals) return;
    const char* mapName=STRING(gpGlobals->mapname); if(!mapName)mapName="";
    if(strcmp(g_szGunmodCoopSessionMap,mapName)!=0||g_flGunmodCoopMapStartTime<0.0f||gpGlobals->time<g_flGunmodCoopMapStartTime){
        strncpy(g_szGunmodCoopSessionMap,mapName,sizeof(g_szGunmodCoopSessionMap)-1);
        g_flGunmodCoopMapStartTime=gpGlobals->time;g_flGunmodCoopNextSpawnUpdate=0.0f;
        memset(g_GunmodCoopJoinedPlayers,0,sizeof(g_GunmodCoopJoinedPlayers));
        memset(g_GunmodCoopSpawnPoints,0,sizeof(g_GunmodCoopSpawnPoints));
        memset(g_GunmodCoopQueuedSpawns,0,sizeof(g_GunmodCoopQueuedSpawns));
        memset(g_GunmodCoopOverlap,0,sizeof(g_GunmodCoopOverlap));
    }
}
bool GunmodCoopIsHuman(CBasePlayer*p){return p&&p->pev&&!(p->pev->flags&FL_FAKECLIENT);}
bool GunmodCoopFindSafeSpawn(CBasePlayer*target,Vector&out)
{
    if(!target||!target->pev||!target->IsAlive()||target->IsObserver())return false;
    static const float d[8][2]={{1,0},{.7071f,.7071f},{0,1},{-.7071f,.7071f},{-1,0},{-.7071f,-.7071f},{0,-1},{.7071f,-.7071f}};
    TraceResult ground,hull;
    for(int ring=0;ring<2;++ring)for(int i=0;i<8;++i){
        float radius=ring?112.0f:64.0f;
        Vector candidate=target->pev->origin+Vector(d[i][0]*radius,d[i][1]*radius,0);
        UTIL_TraceLine(candidate+Vector(0,0,64),candidate-Vector(0,0,128),ignore_monsters,dont_ignore_glass,target->edict(),&ground);
        if(ground.flFraction>=1.0f||ground.vecPlaneNormal.z<0.70f||ground.fStartSolid||ground.fAllSolid)continue;
        Vector spot=ground.vecEndPos+Vector(0,0,1);
        UTIL_TraceHull(spot,spot,dont_ignore_monsters,human_hull,target->edict(),&hull);
        if(hull.fStartSolid||hull.fAllSolid)continue;
        out=spot;return true;
    }
    return false;
}

// Find distinct, grounded destinations around the administrator so a mass
// summon does not stack every teammate into one player hull.
bool GunmodCoopFindSummonSpot(CBasePlayer* target, Vector& outOrigin)
{
    if (!target || !target->pev || !target->IsAlive() || target->IsObserver())
        return false;

    static const float directions[16][2] = {
        {1,0}, {0.9239f,0.3827f}, {0.7071f,0.7071f}, {0.3827f,0.9239f},
        {0,1}, {-0.3827f,0.9239f}, {-0.7071f,0.7071f}, {-0.9239f,0.3827f},
        {-1,0}, {-0.9239f,-0.3827f}, {-0.7071f,-0.7071f}, {-0.3827f,-0.9239f},
        {0,-1}, {0.3827f,-0.9239f}, {0.7071f,-0.7071f}, {0.9239f,-0.3827f}
    };
    TraceResult ground, hull;
    for (int ring = 0; ring < 5; ++ring)
    {
        const float radius = 96.0f + ring * 48.0f;
        for (int i = 0; i < 16; ++i)
        {
            Vector candidate = target->pev->origin +
                Vector(directions[i][0] * radius, directions[i][1] * radius, 0);
            UTIL_TraceLine(candidate + Vector(0,0,64), candidate - Vector(0,0,160),
                ignore_monsters, dont_ignore_glass, target->edict(), &ground);
            if (ground.flFraction >= 1.0f || ground.vecPlaneNormal.z < 0.70f ||
                ground.fStartSolid || ground.fAllSolid)
                continue;

            Vector spot = ground.vecEndPos + Vector(0,0,1);
            UTIL_TraceHull(spot, spot, dont_ignore_monsters, human_hull,
                target->edict(), &hull);
            if (hull.fStartSolid || hull.fAllSolid)
                continue;

            bool occupied = false;
            const Vector mins = spot + Vector(-16,-16,0);
            const Vector maxs = spot + Vector(16,16,72);
            for (int j = 1; j <= gpGlobals->maxClients; ++j)
            {
                CBasePlayer* other = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(j));
                if (!other || other == target || !other->pev || !other->IsAlive() || other->IsObserver())
                    continue;
                const Vector otherMins = other->pev->origin + other->pev->mins;
                const Vector otherMaxs = other->pev->origin + other->pev->maxs;
                if (mins.x < otherMaxs.x && maxs.x > otherMins.x &&
                    mins.y < otherMaxs.y && maxs.y > otherMins.y &&
                    mins.z < otherMaxs.z && maxs.z > otherMins.z)
                {
                    occupied = true;
                    break;
                }
            }
            if (occupied)
                continue;

            outOrigin = spot;
            return true;
        }
    }
    return false;
}
void GunmodCoopUpdateSpawnPoints()
{
    if(!GunmodCoopCanShare()||!gpGlobals||gpGlobals->time<g_flGunmodCoopNextSpawnUpdate)return;
    g_flGunmodCoopNextSpawnUpdate=gpGlobals->time+.25f;
    for(int i=1;i<=gpGlobals->maxClients&&i<(int)ARRAYSIZE(g_GunmodCoopSpawnPoints);++i){
        CBasePlayer*t=static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));GunmodCoopDynamicSpawnPoint&p=g_GunmodCoopSpawnPoints[i];
        if(!t||!t->pev||!t->IsAlive()||t->IsObserver()||t->pev->deadflag!=DEAD_NO){p.valid=false;p.playerEdict=t?t->edict():NULL;p.serialNumber=t?t->edict()->serialnumber:0;continue;}
        p.playerEdict=t->edict();p.serialNumber=t->edict()->serialnumber;p.valid=GunmodCoopFindSafeSpawn(t,p.origin);
    }
}
void GunmodCoopUpdateOverlapCollision()
{
    if (!gpGlobals)
        return;

    // Earlier code made overlapping players SOLID_NOT and waited for them to
    // separate before restoring SOLID_SLIDEBOX. When several players spawned
    // at the same origin this could leave them permanently non-interactive.
    // Always restore normal player solidity; normal movement collision will
    // resolve spawn overlap without disabling touch, use or weapon traces.
    for (int i = 1; i <= gpGlobals->maxClients &&
         i < static_cast<int>(ARRAYSIZE(g_GunmodCoopOverlap)); ++i)
    {
        GunmodCoopOverlapState& state = g_GunmodCoopOverlap[i];
        if (!state.active)
            continue;

        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!player || player->edict() != state.playerEdict ||
            player->edict()->serialnumber != state.serialNumber)
        {
            state.active = false;
            continue;
        }

        player->pev->solid = state.originalSolid;
        state.active = false;
    }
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
    if (!player || !GunmodCoopCanShare()) return;
    ClientPrint(player->pev, HUD_PRINTCENTER, "你已死亡。输入 coop_players 查看存活队员，使用 coop_spawn <编号> 在其附近复活。\n");
    if (!GunmodRules_CoopCheckpointsEnabled()) return;

    GunmodCoopEnsureCheckpointMap();
    const char* mapName = STRING(gpGlobals->mapname);
    const int checkpointCount = GunmodCoopCheckpoint_Count(mapName);
    if (!checkpointCount)
    {
        ClientPrint(player->pev, HUD_PRINTCENTER, "No Co-op checkpoints are available.\n");
        return;
    }

    ClientPrint(player->pev, HUD_PRINTCENTER, "You died. Available Co-op checkpoints:\n");
    for (int i = 0; i < checkpointCount; ++i)
    {
        GunmodCoopCheckpointData checkpoint = {};
        if (GunmodCoopCheckpoint_Read(mapName, i, checkpoint))
            ClientPrint(player->pev, HUD_PRINTCENTER,
                UTIL_VarArgs("%d: %s\n", i, checkpoint.displayName));
    }
    ClientPrint(player->pev, HUD_PRINTCENTER, "Use coop_loadcheckpoint <index> to respawn at one.\n");
}


// Map-local checkpoints are deliberately separate from Featureful's
// keepinventory transition save/restore system.
bool GunmodCoop_IsHumanClient(CBasePlayer*p){return GunmodCoopIsHuman(p);}


void GunmodCoop_StartTransitionVote(const char*map)
{
    if(!GunmodCoopCanShare()||!map||!map[0]||g_GunmodCoopTransitionVote.active)return;
    g_GunmodCoopTransitionVote={};
    g_GunmodCoopTransitionVote.active=true;
    g_GunmodCoopTransitionVote.deadline=gpGlobals->time+20.0f;
    strncpy(g_GunmodCoopTransitionVote.mapName,map,sizeof(g_GunmodCoopTransitionVote.mapName)-1);
    for(int i=1;i<=gpGlobals->maxClients;++i)
    {
        CBasePlayer*p=static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if(GunmodCoopIsHuman(p))
        {
            ClientPrint(p->pev,HUD_PRINTCENTER,UTIL_VarArgs("下一关投票：%s（20秒）。请使用屏幕菜单选择。\\n",g_GunmodCoopTransitionVote.mapName));
            MESSAGE_BEGIN(MSG_ONE, gmsgShowMenu, NULL, p->edict());
            WRITE_SHORT((1 << 0) | (1 << 1));
            WRITE_CHAR(20);
            WRITE_BYTE(0);
            WRITE_STRING("下一关投票\\n\\n1. 赞成\\n2. 反对\\n");
            MESSAGE_END();
        }
    }
}
bool GunmodCoop_TransitionVoteActive(){return g_GunmodCoopTransitionVote.active;}
bool GunmodCoop_TransitionVotePassed()
{
    if(!g_GunmodCoopTransitionVote.active||!gpGlobals)return false;
    int humans = 0, yes = 0;
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* voter = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!GunmodCoopIsHuman(voter)) continue;
        ++humans;
        if (g_GunmodCoopTransitionVote.votes[i] > 0 &&
            g_GunmodCoopTransitionVote.voterEdicts[i] == voter->edict() &&
            g_GunmodCoopTransitionVote.voterSerials[i] == voter->edict()->serialnumber)
            ++yes;
    }
    return humans > 0 && yes >= (humans * 3 + 4) / 5;
}
bool GunmodCoop_TransitionVoteExpired(){return g_GunmodCoopTransitionVote.active&&gpGlobals&&gpGlobals->time>=g_GunmodCoopTransitionVote.deadline;}
void GunmodCoop_CancelTransitionVote()
{
    for(int i=1;i<=gpGlobals->maxClients;++i)
    {
        CBasePlayer*p=static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if(p&&GunmodCoop_IsTransitionObserver(p))
            GunmodCoop_EndTransitionObserver(p);
    }
    g_GunmodCoopTransitionVote.active=false;
    memset(g_GunmodCoopTransitionVote.votes,0,sizeof(g_GunmodCoopTransitionVote.votes));
}
void GunmodCoop_CompleteTransitionVote()
{
    g_GunmodCoopTransitionVote.active=false;
    memset(g_GunmodCoopTransitionVote.votes,0,sizeof(g_GunmodCoopTransitionVote.votes));
}
bool GunmodCoop_GetForcedNextMap(char*out,int size)
{
    if(!out||size<=1||!g_szGunmodCoopForcedNextMap[0])return false;
    strncpy(out,g_szGunmodCoopForcedNextMap,size-1);out[size-1]='\0';g_szGunmodCoopForcedNextMap[0]='\0';return true;
}
namespace {
void GunmodCoop_ForceNextMapCommand()
{
    if(CMD_ARGC()!=2){ALERT(at_console,"Usage: coop_nextmap <mapname> (server console/RCON administrator)\n");return;}
    const char*n=CMD_ARGV(1);size_t len=strlen(n);if(!len||len>=sizeof(g_szGunmodCoopForcedNextMap)){ALERT(at_console,"Invalid map name.\n");return;}
    for(size_t i=0;i<len;++i){char x=n[i];if(!((x>='a'&&x<='z')||(x>='A'&&x<='Z')||(x>='0'&&x<='9')||x=='_'||x=='-')){ALERT(at_console,"Invalid map name.\n");return;}}
    strncpy(g_szGunmodCoopForcedNextMap,n,sizeof(g_szGunmodCoopForcedNextMap)-1);
    ALERT(at_console,"Co-op next map forced to %s; used after all humans are ready.\n",g_szGunmodCoopForcedNextMap);
}
}
void GunmodCoop_EnableTransitionVoteCommand()
{
    g_bGunmodCoopTransitionVoteEnabled = true;
    ALERT(at_console, "Co-op transition voting enabled. It will be used at the next 3/5 readiness checkpoint.\n");
}
void GunmodCoop_DisableTransitionVoteCommand()
{
    g_bGunmodCoopTransitionVoteEnabled = false;
    ALERT(at_console, "Co-op transition voting disabled; 3/5 readiness will transition immediately.\n");
}

// Server console/RCON only: summon every connected non-spectating teammate
// to safe, non-overlapping positions around the specified admin player slot.
void GunmodCoop_SummonAllCommand()
{
    if (!GunmodCoopCanShare())
    {
        ALERT(at_console, "coop_summonall is available only in Co-op mode.\n");
        return;
    }
    if (CMD_ARGC() != 2)
    {
        ALERT(at_console, "Usage: coop_summonall <admin_player_slot> (server console/RCON administrator)\n");
        return;
    }

    const int targetIndex = atoi(CMD_ARGV(1));
    if (targetIndex <= 0 || targetIndex > gpGlobals->maxClients)
    {
        ALERT(at_console, "Invalid administrator player slot. Use coop_players to list slots.\n");
        return;
    }
    CBasePlayer* target = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(targetIndex));
    if (!target || !target->pev || !target->IsAlive() || target->IsObserver())
    {
        ALERT(at_console, "Administrator target must be a living Co-op player.\n");
        return;
    }

    int summoned = 0;
    int skipped = 0;
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* teammate = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!teammate || teammate == target || !teammate->pev ||
            !teammate->IsAlive() || teammate->IsObserver() ||
            teammate->pev->deadflag != DEAD_NO)
            continue;

        Vector destination;
        if (!GunmodCoopFindSummonSpot(target, destination))
        {
            ++skipped;
            continue;
        }

        UTIL_SetOrigin(teammate->pev, destination);
        teammate->pev->velocity = g_vecZero;
        teammate->pev->angles = target->pev->angles;
        teammate->pev->v_angle = target->pev->v_angle;
        teammate->pev->punchangle = g_vecZero;
        teammate->pev->fixangle = 1;
        ++summoned;
    }

    const char* targetName = STRING(target->pev->netname);
    ALERT(at_console, "Co-op summon: moved %d teammates to %s (slot %d); %d could not be placed safely.\n",
        summoned, targetName ? targetName : "player", targetIndex, skipped);
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* recipient = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (recipient && recipient->pev && recipient->IsAlive() && !recipient->IsObserver())
            ClientPrint(recipient->pev, HUD_PRINTCENTER,
                UTIL_VarArgs("管理员召集了全队！已召唤 %d 名队友。\n", summoned));
    }
}
void GunmodCoop_RegisterCommands()
{
    static bool done=false;
    if(done)return;
    done=true;
    g_engfuncs.pfnAddServerCommand("coop_nextmap",GunmodCoop_ForceNextMapCommand);
    g_engfuncs.pfnAddServerCommand("coop_vote_enable",GunmodCoop_EnableTransitionVoteCommand);
    g_engfuncs.pfnAddServerCommand("coop_vote_disable",GunmodCoop_DisableTransitionVoteCommand);
    g_engfuncs.pfnAddServerCommand("coop_summonall",GunmodCoop_SummonAllCommand);
}
bool GunmodCoop_TransitionVoteEnabled()
{
    return g_bGunmodCoopTransitionVoteEnabled;
}

bool GunmodCoop_OnChatMessage(CBasePlayer* player, const char* message)
{
    if (!player || !message || !GunmodCoopCanShare() ||
        !g_GunmodCoopTransitionVote.active || !GunmodCoopIsHuman(player))
        return false;

    char normalized[256] = {};
    size_t length = strlen(message);
    if (length >= sizeof(normalized)) length = sizeof(normalized) - 1;
    for (size_t i = 0; i < length; ++i)
    {
        const unsigned char ch = static_cast<unsigned char>(message[i]);
        normalized[i] = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : static_cast<char>(ch);
    }

    // Check negative phrases first: "不同意" also contains the positive word "同意".
    static const char* negative[] = {
        "不同意", "不赞成", "不支持", "不可以", "不行", "拒绝", "反对", "否决",
        "no"
    };
    static const char* positive[] = {
        "赞成", "同意", "支持", "可以", "通过", "yes"
    };

    int vote = 0;
    for (size_t i = 0; i < ARRAYSIZE(negative); ++i)
    {
        if (strstr(normalized, negative[i])) { vote = -1; break; }
    }
    if (!vote)
    {
        for (size_t i = 0; i < ARRAYSIZE(positive); ++i)
        {
            if (strstr(normalized, positive[i])) { vote = 1; break; }
        }
    }
    if (!vote)
        return false;

    const int playerIndex = GunmodCoopPlayerIndex(player);
    if (playerIndex <= 0 || playerIndex >= (int)ARRAYSIZE(g_GunmodCoopTransitionVote.votes))
        return false;

    g_GunmodCoopTransitionVote.votes[playerIndex] = vote;
    g_GunmodCoopTransitionVote.voterEdicts[playerIndex] = player->edict();
    g_GunmodCoopTransitionVote.voterSerials[playerIndex] = player->edict()->serialnumber;

    int humans = 0;
    int yes = 0;
    int no = 0;
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* voter = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!GunmodCoopIsHuman(voter)) continue;
        ++humans;
        if (g_GunmodCoopTransitionVote.voterEdicts[i] != voter->edict() ||
            g_GunmodCoopTransitionVote.voterSerials[i] != voter->edict()->serialnumber)
            continue;
        if (g_GunmodCoopTransitionVote.votes[i] > 0) ++yes;
        else if (g_GunmodCoopTransitionVote.votes[i] < 0) ++no;
    }

    const int required = (humans * 3 + 4) / 5;
    const char* voterName = STRING(player->pev->netname);
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* recipient = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!GunmodCoopIsHuman(recipient)) continue;
        ClientPrint(recipient->pev, HUD_PRINTCENTER,
            UTIL_VarArgs("%s 投了%s票。当前：赞成 %d，反对 %d；需要 %d/%d 人赞成。\\n",
                voterName ? voterName : "玩家", vote > 0 ? "赞成" : "反对",
                yes, no, required, humans));
    }
    return true;
}

bool GunmodCoop_ClientCommand(CBasePlayer* player, const char* command)
{
    if (!player || !command)
        return false;

    if (!GunmodCoopCanShare())
        return false;

    if(strcmp(command,"coop_players")==0){
        ClientPrint(player->pev,HUD_PRINTCENTER,"Co-op 玩家列表（编号为客户端槽位）：\n");int count=0;
        for(int i=1;i<=gpGlobals->maxClients;++i){CBasePlayer*t=static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));if(!t||!t->pev||!t->IsAlive()||t->IsObserver())continue;++count;
            const char*n=STRING(t->pev->netname);const GunmodCoopDynamicSpawnPoint&p=g_GunmodCoopSpawnPoints[i];
            ClientPrint(player->pev,HUD_PRINTCENTER,UTIL_VarArgs("%d: %s%s%s\n",i,n?n:"Player",player->m_hObserverTarget==t?" [当前观战]":"",p.valid&&p.playerEdict==t->edict()&&p.serialNumber==t->edict()->serialnumber?" [可复活]":" [暂无安全复活点]"));}
        if(!count)ClientPrint(player->pev,HUD_PRINTCENTER,"当前没有可观战或复活的队员。\n");
        ClientPrint(player->pev,HUD_PRINTCENTER,"观战：coop_watch <编号>；在其附近复活：coop_spawn <编号>。\n");return true;
    }
    if(strcmp(command,"coop_watch")==0){
        int id=CMD_ARGC()>1?atoi(CMD_ARGV(1)):0;CBasePlayer*t=id>0&&id<=gpGlobals->maxClients?static_cast<CBasePlayer*>(UTIL_PlayerByIndex(id)):NULL;
        if(!player->IsObserver()||!t||t==player||!t->IsAlive()||t->IsObserver()){ClientPrint(player->pev,HUD_PRINTCENTER,"无效观战目标，请先使用 coop_players。\n");return true;}
        player->Observer_SetMode(OBS_ROAMING);player->m_hObserverTarget=t;player->Observer_SetMode(OBS_IN_EYE);ClientPrint(player->pev,HUD_PRINTCENTER,UTIL_VarArgs("正在观战：%s\n",STRING(t->pev->netname)));return true;
    }
    if(strcmp(command,"coop_spawn")==0){
        int id=CMD_ARGC()>1?atoi(CMD_ARGV(1)):0;CBasePlayer*t=id>0&&id<=gpGlobals->maxClients?static_cast<CBasePlayer*>(UTIL_PlayerByIndex(id)):NULL;
        if(GunmodCoop_IsTransitionObserver(player)){ClientPrint(player->pev,HUD_PRINTCENTER,"正在等待下一关，不能在此时复活。\n");return true;}
        if(player->IsAlive()&&!player->IsObserver()){ClientPrint(player->pev,HUD_PRINTCENTER,"你仍然存活，不能选择复活。\n");return true;}
        if(!t||t==player||!t->IsAlive()||t->IsObserver()){ClientPrint(player->pev,HUD_PRINTCENTER,"无效复活目标，请使用 coop_players。\n");return true;}
        Vector spot;if(!GunmodCoopFindSafeSpawn(t,spot)){ClientPrint(player->pev,HUD_PRINTCENTER,"该队员附近没有安全复活点，请选择其他队员。\n");return true;}
        if(!g_pGameRules->FPlayerCanRespawn(player)||gpGlobals->time<g_pGameRules->FlPlayerSpawnTime(player)){ClientPrint(player->pev,HUD_PRINTCENTER,"当前还不能复活，请稍后重试。\n");return true;}
        int pi=GunmodCoopPlayerIndex(player);if(!pi)return true;g_GunmodCoopQueuedSpawns[pi].active=true;g_GunmodCoopQueuedSpawns[pi].origin=spot;
        ClientPrint(player->pev,HUD_PRINTCENTER,UTIL_VarArgs("正在队员 %s 附近复活。\n",STRING(t->pev->netname)));if(player->IsObserver())player->StopObserver();else player->Spawn();
        return true;
    }
    if(strcmp(command,"menuselect")==0 && g_GunmodCoopTransitionVote.active)
    {
        if(!GunmodCoopIsHuman(player))
            return true;
        const char* selection = CMD_ARGC() > 1 ? CMD_ARGV(1) : "";
        if(strcmp(selection,"1")==0)
            return GunmodCoop_OnChatMessage(player, "赞成");
        if(strcmp(selection,"2")==0)
            return GunmodCoop_OnChatMessage(player, "反对");
        return true;
    }
    if(strcmp(command,"coop_vote")==0){
        if(!g_GunmodCoopTransitionVote.active){ClientPrint(player->pev,HUD_PRINTCENTER,"当前没有进行中的下一关投票。\n");return true;}
        if(!GunmodCoopIsHuman(player)){ClientPrint(player->pev,HUD_PRINTCENTER,"Bot 不能参与投票。\n");return true;}
        const char*x=CMD_ARGC()>1?CMD_ARGV(1):"";int v=(!strcmp(x,"yes")||!strcmp(x,"1"))?1:((!strcmp(x,"no")||!strcmp(x,"0"))?-1:0);
        if(!v){ClientPrint(player->pev,HUD_PRINTCENTER,"用法：coop_vote yes 或 coop_vote no。\n");return true;}
        int pi=GunmodCoopPlayerIndex(player);if(pi){g_GunmodCoopTransitionVote.votes[pi]=v;g_GunmodCoopTransitionVote.voterEdicts[pi]=player->edict();g_GunmodCoopTransitionVote.voterSerials[pi]=player->edict()->serialnumber;}
        ClientPrint(player->pev,HUD_PRINTCENTER,v>0?"已投赞成票。\n":"已投反对票。\n");return true;
    }

    if (!GunmodRules_CoopCheckpointsEnabled())
    {
        if (strncmp(command, "coop_checkpoint", 15) == 0 || strcmp(command, "coop_loadcheckpoint") == 0)
        {
            ClientPrint(player->pev, HUD_PRINTCENTER, "Co-op checkpoints are disabled by mp_coop_checkpoints.\n");
            return true;
        }
        return false;
    }

    GunmodCoopEnsureCheckpointMap();

    if (strcmp(command, "coop_checkpoint") == 0)
    {
        if (!player->IsAlive())
        {
            ClientPrint(player->pev, HUD_PRINTCENTER, "You must be alive to create a checkpoint.\n");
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
            ClientPrint(player->pev, HUD_PRINTCENTER, "Could not create Co-op checkpoint.\n");
            return true;
        }

        ClientPrint(player->pev, HUD_PRINTCENTER,
            UTIL_VarArgs("Co-op checkpoint created: %s\n", checkpoint.displayName));
        return true;
    }

    if (strcmp(command, "coop_loadcheckpoint") == 0)
    {
        const int index = CMD_ARGC() > 1 ? atoi(CMD_ARGV(1)) : 0;
        const int checkpointCount = GunmodCoopCheckpoint_Count(g_szGunmodCoopCheckpointMap);
        if (index < 0 || index >= checkpointCount)
        {
            ClientPrint(player->pev, HUD_PRINTCENTER, "Invalid checkpoint index. Use coop_checkpoint_list.\n");
            return true;
        }

        if (!player->IsAlive())
        {
            const int playerIndex = ENTINDEX(player->edict());
            if (playerIndex > 0 && playerIndex < (int)ARRAYSIZE(g_iGunmodCoopPendingCheckpoint))
            {
                g_iGunmodCoopPendingCheckpoint[playerIndex] = index + 1;
                ClientPrint(player->pev, HUD_PRINTCENTER, "Checkpoint queued for your next spawn.\n");
            }
            return true;
        }

        if (!GunmodCoopApplyCheckpoint(player, index))
            ClientPrint(player->pev, HUD_PRINTCENTER, "Checkpoint belongs to another map.\n");
        return true;
    }

    if (strcmp(command, "coop_checkpoint_list") == 0)
    {
        const int checkpointCount = GunmodCoopCheckpoint_Count(g_szGunmodCoopCheckpointMap);
        for (int i = 0; i < checkpointCount; ++i)
        {
            GunmodCoopCheckpointData checkpoint = {};
            if (GunmodCoopCheckpoint_Read(g_szGunmodCoopCheckpointMap, i, checkpoint))
                ClientPrint(player->pev, HUD_PRINTCENTER,
                    UTIL_VarArgs("%d: %s\n", i, checkpoint.displayName));
        }
        if (!checkpointCount)
            ClientPrint(player->pev, HUD_PRINTCENTER, "No checkpoints on this map.\n");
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


class CGunmodCoopGameRules : public CHalfLifeMultiplay
{
public:
    CGunmodCoopGameRules()
    {
        // The custom factory selects this GameRules class independently,
        // but Featureful's inherited multiplayer code still reads coop global
        // for movement, spawn and map behavior. Keep the Co-op runtime flag on.
        gpGlobals->coop = 1;
        gpGlobals->deathmatch = 0;
        CVAR_SET_STRING("deathmatch", "0");
        ALERT(at_console, "Gunmod Co-op: standalone GameRules initialized.\\n");
    }

    bool IsMultiplayer() override { return true; }
    bool IsDeathmatch() override { return false; }
    bool IsCoOp() override { return true; }
    bool IsTeamplay() override { return false; }
    const char* GetGameDescription() override { return "Gunmod Co-op"; }

    void Think() override
    {
        CHalfLifeMultiplay::Think();
        GunmodCoop_Think();
    }

    void PlayerSpawn(CBasePlayer* player) override
    {
        if (!player)
            return;

        const int oldAutoSwitch = player->m_iAutoWepSwitch;
        player->m_iAutoWepSwitch = 1;
        player->m_playerSpawnTriggered = false;

        // Gunmod Co-op owns its spawn inventory. Keep map-authored equipment
        // and map config, but never run Featureful's native DM/Co-op defaults.
        if (mapConfig.valid)
        {
            EquipPlayerFromMapConfig(player, mapConfig);
        }
        else
        {
            player->SetSuitAndDefaultLight();
            CBaseEntity* weaponEntity = nullptr;
            while ((weaponEntity = UTIL_FindEntityByClassname(weaponEntity, "game_player_equip")))
                weaponEntity->Touch(player);
        }

        player->m_iAutoWepSwitch = oldAutoSwitch;
        GunmodCoop_OnPlayerSpawn(player);
    }

    bool FPlayerCanTakeDamage(CBasePlayer* player, CBaseEntity* attacker) override
    {
        if (player && attacker && attacker != player && attacker->IsPlayer())
            return GunmodRules_CoopFriendlyFireEnabled();
        return CHalfLifeMultiplay::FPlayerCanTakeDamage(player, attacker);
    }

    int PlayerRelationship(CBaseEntity* player, CBaseEntity* target) override
    {
        if (player && target && target->IsPlayer())
            return GR_TEAMMATE;
        return GR_NOTTEAMMATE;
    }

    bool FAllowMonsters() override { return true; }

    void PlayerGotWeapon(CBasePlayer* player, CBasePlayerWeapon* weapon) override
    {
        GunmodCoop_OnPlayerGotWeapon(player, weapon);
    }

    void PlayerGotItem(CBasePlayer* player, CItem* item) override
    {
        GunmodCoop_OnPlayerGotItem(player, item);
    }

    void PlayerGotAmmo(CBasePlayer* player, char* name, int count) override
    {
        GunmodCoop_OnPlayerGotAmmo(player, name, count);
    }

    void PlayerKilled(CBasePlayer* victim, entvars_t* killer, entvars_t* inflictor) override
    {
        GunmodCoop_OnPlayerKilled(victim);
        CHalfLifeMultiplay::PlayerKilled(victim, killer, inflictor);
    }

    bool ClientCommand(CBasePlayer* player, const char* command) override
    {
        if (GunmodCoop_ClientCommand(player, command) ||
            GunmodCTF_ClientCommand(player, command))
            return true;
        return CHalfLifeMultiplay::ClientCommand(player, command);
    }

    void BeforeChangeLevel(const char* nextMap) override
    {
        (void)nextMap;
        GunmodCoop_OnBeforeChangeLevel();
        // Player loadouts and transition observers are captured by the
        // Gunmod transition barrier, not Featureful keepinventory snapshots.
    }
};

CGameRules* GunmodCoop_InstallGameRules()
{
    CVAR_SET_STRING("mp_gunmod_coop", "1");
    CVAR_SET_STRING("mp_ctf", "0");
    CVAR_SET_STRING("mp_zombie", "0");
    CVAR_SET_STRING("coop", "1");
    CVAR_SET_STRING("deathmatch", "0");
    // CHalfLifeMultiplay's base constructor initializes map-config and skill
    // context from this flag. The derived constructor clears it immediately.
    gpGlobals->coop = 1;
    gpGlobals->deathmatch = 0;
    g_teamplay = 0;
    CGameRules* rules = new CGunmodCoopGameRules();
    // Do not clear gpGlobals->coop after construction: inherited Featureful
    // multiplayer routines use this flag to choose Co-op rather than DM paths.
    return rules;
}

#endif // CLIENT_DLL
