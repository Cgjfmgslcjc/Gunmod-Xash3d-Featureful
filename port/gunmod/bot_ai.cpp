#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "relationship.h"
#include "skill.h"
#include "gateofbabylon.h"
#include "bot_cliff_behavior.h"
#include "bot_drop_memory.h"
#include "bot_panic_fall.h"
#include "bot_chat_lines.h"
#include "bot_chat_interaction.h"
#include "gunmod_rules.h"
#include "ctf_mode.h"
#include "ctf_entities.h"
#include "zombie_mode.h"

extern unsigned int GunmodPortalGun_GetBotTeleportSerial(CBasePlayer* player);
extern unsigned int GunmodPortalGun_GetBotPortalFireSerial(CBasePlayer* player, int color);
extern void GunmodPortalGun_ClearBotPortals(CBasePlayer* player);
extern bool GunmodPortalGun_GetBotPortalState(CBasePlayer* player,
    Vector& blueOrigin, Vector& blueNormal, bool& bluePlaced,
    Vector& orangeOrigin, Vector& orangeNormal, bool& orangePlaced);
extern bool GunmodPortalGun_PredictBotExit(CBasePlayer* player,
    const Vector& entryVelocity, const Vector& entryForward,
    Vector& exitOrigin, Vector& exitVelocity, Vector& exitForward);
extern int GunmodGateOfBabylon_GetBotSpawnerCount(CBasePlayer* player);
extern bool GunmodCoop_IsTransitionObserver(CBasePlayer* player);

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
// Runtime mode is used by early Bot navigation helpers; define it before
// those helpers rather than below them in the implementation file.
enum class BotRuntimeMode {
Multiplayer,
Coop,
SinglePlayer
};
BotRuntimeMode GetBotRuntimeMode();

// Xash3D PhysicsAPI v6 prefix through pfnGetFilesList.
// The API pointer passed by Server_GetPhysicsInterface points directly to
// the structure; it is NOT a pointer-to-pointer.
typedef char** (*GunmodGetFilesListFn)(const char*, int*, int);
struct GunmodServerPhysicsApiPrefix {
    void (*pfnLinkEdict)(edict_t*, qboolean);
    double (*pfnGetServerTime)();
    double (*pfnGetFrameTime)();
    void* (*pfnGetModel)(int);
    void* (*pfnGetHeadnode)();
    int (*pfnServerState)();
    void (*pfnHost_Error)(const char*, ...);
    void* pTriAPI;
    int (*pfnDrawConsoleString)(int, int, char*);
    void (*pfnDrawSetTextColor)(float, float, float);
    void (*pfnDrawConsoleStringLen)(const char*, int*, int*);
    void (*Con_NPrintf)(int, const char*, ...);
    void (*Con_NXPrintf)(void*, const char*, ...);
    const char* (*pfnGetLightStyle)(int);
    void (*pfnUpdateFogSettings)(unsigned int);
    GunmodGetFilesListFn pfnGetFilesList;
};

static GunmodGetFilesListFn g_gunmodGetFilesList = nullptr;

extern "C" void Gunmod_StoreServerPhysicsAPI(
    int version, server_physics_api_t* api) {
    if (version != 6 || !api)
        return;

    const GunmodServerPhysicsApiPrefix* physicsApi =
        reinterpret_cast<const GunmodServerPhysicsApiPrefix*>(api);
    g_gunmodGetFilesList = physicsApi->pfnGetFilesList;
}
#include <dirent.h>
#include <sys/stat.h>

extern qboolean ClientConnect(edict_t* entity, const char* name, const char* address, char rejectReason[128]);
extern void ClientPutInServer(edict_t* entity);
extern void ClientDisconnect(edict_t* entity);
extern void ClientUserInfoChanged(edict_t* entity, char* infobuffer);
extern void GunmodCrowbarSecondaryAttack(CBasePlayer* player, CBasePlayerWeapon* weapon);

#include "bot_singleplayer.h"

namespace GunmodBot {
bool IsCoopModeActive();
namespace {
// Runtime mode is shared by the internal navigation and lifecycle helpers.
enum class BotRuntimeMode {
    Multiplayer,
    Coop,
    SinglePlayer
};
BotRuntimeMode GetBotRuntimeMode();

const int MAX_GUNMOD_BOTS = 32;
const float BOT_THINK_INTERVAL = 0.05f;
const float BOT_MOVE_SPEED = 260.0f;
const float BOT_ZOMBIE_SPRINT_SPEED = 320.0f;
const float BOT_MAX_SIGHT = 2048.0f;

enum BotHobby {
    BOT_HOBBY_NONE = 0,
    BOT_HOBBY_SHOTGUN,
    BOT_HOBBY_MP5,
    BOT_HOBBY_PISTOL,
    BOT_HOBBY_MAGNUM,
    BOT_HOBBY_CROSSBOW,
    BOT_HOBBY_RPG,
    BOT_HOBBY_GAUSS,
    BOT_HOBBY_AR2,
    BOT_HOBBY_TRIPMINE,
    BOT_HOBBY_EGON,
    BOT_HOBBY_HORNETGUN,
    BOT_HOBBY_DISPLACER,
    BOT_HOBBY_HANDGRENADE,
    BOT_HOBBY_SATCHEL,
    BOT_HOBBY_SNARK,
    BOT_HOBBY_GRAVGUN,
    BOT_HOBBY_PORTALGUN,
    BOT_HOBBY_GATEOFBABYLON,
    BOT_HOBBY_BIG_COCK
};

struct BotState {
    edict_t* entity;
    edict_t* enemy;
    edict_t* pickupTarget;
    edict_t* coopLeader;
    float nextCoopLeaderScan;
    // Each Cbot keeps an independent, slowly changing position around its
    // Co-op leader instead of converging on the same point.
    float coopFollowLateral;
    float coopFollowTrailing;
    float coopFollowHeading;
    float nextCoopFollowShuffle;
    bool coopFollowOffsetInitialized;
    bool coopPlayerWasClose;
    int coopPersonalSpaceMode;
    float coopPersonalSpaceUntil;
    float coopPersonalSpaceYaw;
    float nextThink;
    float nextForwardFanScan;
    // Persistent destination for multiplayer free-roam navigation.
    // Single-player NPC navigation deliberately never reads these fields.
    Vector navigationGoal;
    Vector navigationGoalLastOrigin;
    float navigationGoalUntil;
    float navigationGoalLastProgress;
    bool navigationGoalValid;
    float lastThinkTime;
    float nextEnemyScan;
    float nextWander;
    float nextStrafe;
    float nextAimJitter;
    float nextWeaponEvaluation;
    float nextElevatorScan;
    float elevatorWaitUntil;
    float nextLadderScan;
    float ladderDecisionUntil;
    Vector ladderApproach;
    int ladderDirection;
    bool ladderSelected;
    float nextCoopJump;
    bool coopTrailReplayActive;
    int coopTrailReplayIndex;
    int coopTrailHead;
    int coopTrailCount;
    float coopTrailTimes[64];
    Vector coopTrailOrigins[64];
    Vector coopTrailVelocities[64];
    unsigned short coopTrailFlags[64];
    edict_t* elevatorPlatform;
    float weaponTacticNextFire;
    float weaponTacticReleaseAt;
    const char* weaponTacticClass;
    bool weaponTacticGrenadeCooking;
    bool weaponTacticSatchelPlaced;
    bool respawnPending;
    float nextRespawnPulse;
    bool superMode;
    int hobbyWeapon;
    float hobbySkill;
    float yaw;
    float aimJitter;
    float strafeSign;
    float gaussChargeStart;
    float gaussNextCharge;
    float gaussJumpStart;
    float gaussJumpCooldown;
    float nextKZStrafe;
    float nextObstacleJump;
    int gaussJumpStage;
    int portalStage;
    int portalCrowbarThrows;
    unsigned int portalTeleportSerial;
    unsigned int portalPreviousBlueSerial;
    unsigned int portalPreviousOrangeSerial;
    float portalDeadline;
    float portalRetryAfter;
    float portalCrowbarNextThrow;
    Vector portalEntryOrigin;
    edict_t* portalTarget;
    float lastProgressCheck;
    Vector lastOrigin;
    int stuckCount;
    // Short-lived CTF detour memory prevents the local obstacle solver from
    // choosing a different side of the same obstacle every Bot think.
    Vector ctfRouteGoal;
    float ctfRouteYaw;
    float ctfRouteUntil;
    // Reusable short-lived route memory for player-follow navigation.
    Vector followRouteGoal;
    float followRouteYaw;
    float followRouteUntil;
    unsigned int serial;
    int entitySerialNumber;
    bool wasGrounded;
    bool dropTracking;
    bool dropMisjudged;
    DropTraversal pendingDropTraversal;
    bool panicReacted;
    bool deathChatSent;
    float dropStartTime;
    float dropStartHealth;
    float dropPredictedDamage;
    float panicCooldownUntil;
    float lastHealth;
    float nextIdleChat;
    Vector lastGroundedOrigin;
    Vector dropEdgeOrigin;
    Vector dropDirection;
    edict_t* chatTrackedEnemy;
    int chatCommandMode; // bit flags: hold, advance, follow, retreat, crouch, jump
    float chatCommandUntil;
    float chatCommandYaw;
    edict_t* chatCommandTarget;
    float chatCeaseFireUntil;
    bool zombieSprintOverrideActive;
    float zombieSavedMaxSpeedOverride;
    bool zombieSavedMaxSpeedOverrideIsAbsolute;
};

void ResetPortalAssault(BotState& state);

void UpdateZombieSprintOverride(BotState& state, CBasePlayer* player, bool enabled)
{
    if (!player)
        return;

    if (enabled)
    {
        if (!state.zombieSprintOverrideActive)
        {
            state.zombieSavedMaxSpeedOverride = player->m_maxSpeedOverride;
            state.zombieSavedMaxSpeedOverrideIsAbsolute =
                player->m_maxSpeedOverrideIsAbsolute;
            state.zombieSprintOverrideActive = true;
        }
        // Featureful's absolute override is scaled by weapon speed. Use a
        // relative multiplier so even a slow weapon reaches the normal server
        // run cap, without changing the weapon's actual movement metadata.
        const float baseSpeed = player->GetBaseMaxSpeed() > 1.0f
            ? player->GetBaseMaxSpeed() : BOT_ZOMBIE_SPRINT_SPEED;
        const float weaponSpeed = player->m_pActiveItem
            ? player->m_pActiveItem->GetMaxSpeed() : 0.0f;
        const float speedBasis = weaponSpeed > 1.0f ? weaponSpeed : baseSpeed;
        player->m_maxSpeedOverride = BOT_ZOMBIE_SPRINT_SPEED / speedBasis;
        player->m_maxSpeedOverrideIsAbsolute = false;
        return;
    }

    if (state.zombieSprintOverrideActive)
    {
        player->m_maxSpeedOverride = state.zombieSavedMaxSpeedOverride;
        player->m_maxSpeedOverrideIsAbsolute =
            state.zombieSavedMaxSpeedOverrideIsAbsolute;
        state.zombieSprintOverrideActive = false;
    }
}

BotState g_bots[MAX_GUNMOD_BOTS] = {};

edict_t* g_singlePlayerSuppressedBots[MAX_GUNMOD_BOTS] = {};
int g_singlePlayerSuppressedBotSerials[MAX_GUNMOD_BOTS] = {};
int g_singlePlayerSuppressedBotSolids[MAX_GUNMOD_BOTS] = {};
edict_t* g_singlePlayerCollisionOwner = nullptr;
DropMemory g_botDropMemory(256);
std::uint32_t g_botDropMapCrc = 0;
bool g_aiPaused = false;
float g_lastGlobalTime = -1.0f;
float g_nextBotQuotaRetry = 0.0f;
unsigned int g_botSerial = 0;

// Stable logical identities survive fake-client recreation on changelevel.
char g_botPersistentNames[MAX_GUNMOD_BOTS][32] = {};
char g_botPersistentModels[MAX_GUNMOD_BOTS][32] = {};

// Player models are discovered through Xash3D's server PhysicsAPI file-list
// callback. Unlike opendir(), this enumerates the active VFS, including PAKs.
const int MAX_BOT_PLAYER_MODELS = 128;
char g_botPlayerModels[MAX_BOT_PLAYER_MODELS][32] = {};
int g_botPlayerModelCount = 0;
bool g_botPlayerModelsScanned = false;
float g_botPlayerModelsNextScanTime = 0.0f;

// Shuffle-bag selection prevents the same few models from dominating bot
// spawns. Every discovered model is considered once before the bag reshuffles.
int g_botModelShuffle[MAX_BOT_PLAYER_MODELS] = {};
int g_botModelShuffleCount = 0;
int g_botModelShuffleCursor = 0;
int g_botModelLastSelected = -1;

void RebuildBotModelShuffle() {
    g_botModelShuffleCount = g_botPlayerModelCount;
    g_botModelShuffleCursor = 0;
    for (int i = 0; i < g_botModelShuffleCount; ++i)
        g_botModelShuffle[i] = i;

    for (int i = g_botModelShuffleCount - 1; i > 0; --i) {
        const int j = g_engfuncs.pfnRandomLong(0, i);
        const int value = g_botModelShuffle[i];
        g_botModelShuffle[i] = g_botModelShuffle[j];
        g_botModelShuffle[j] = value;
    }

    // Avoid an identical model at the boundary between two shuffle rounds.
    if (g_botModelShuffleCount > 1 && g_botModelLastSelected >= 0 &&
        g_botModelShuffle[0] == g_botModelLastSelected) {
        const int swapIndex = g_engfuncs.pfnRandomLong(1,
            g_botModelShuffleCount - 1);
        const int value = g_botModelShuffle[0];
        g_botModelShuffle[0] = g_botModelShuffle[swapIndex];
        g_botModelShuffle[swapIndex] = value;
    }
}

bool EqualModelTextNoCase(const char* a, const char* b, size_t length) {
    if (!a || !b)
        return false;
    for (size_t i = 0; i < length; ++i) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb)
            return false;
    }
    return true;
}

bool IsValidBotModelName(const char* name, size_t length) {
    if (!name || length == 0 || length >= sizeof(g_botPlayerModels[0]))
        return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    }
    return true;
}

bool BotPlayerModelFileExists(const char* name, size_t length) {
    if (!IsValidBotModelName(name, length) ||
        !g_engfuncs.pfnLoadFileForMe || !g_engfuncs.pfnFreeFile)
        return false;

    char modelName[32] = {};
    std::memcpy(modelName, name, length);
    modelName[length] = '\0';

    char modelPath[800] = {};
    std::snprintf(modelPath, sizeof(modelPath),
        "models/player/%s/%s.mdl", modelName, modelName);
    int modelLength = 0;
    byte* modelData = g_engfuncs.pfnLoadFileForMe(modelPath, &modelLength);
    const bool exists = modelData && modelLength > 0;
    if (modelData)
        g_engfuncs.pfnFreeFile(modelData);
    return exists;
}

void AddBotPlayerModel(const char* name, size_t length) {
    if (!BotPlayerModelFileExists(name, length) ||
        g_botPlayerModelCount >= MAX_BOT_PLAYER_MODELS)
        return;

    for (int i = 0; i < g_botPlayerModelCount; ++i) {
        const size_t existingLength = std::strlen(g_botPlayerModels[i]);
        if (existingLength == length &&
            EqualModelTextNoCase(g_botPlayerModels[i], name, length))
            return;
    }

    std::memcpy(g_botPlayerModels[g_botPlayerModelCount], name, length);
    g_botPlayerModels[g_botPlayerModelCount][length] = '\0';
    ++g_botPlayerModelCount;
}

void ScanBotPlayerModels() {
    if (g_botPlayerModelsScanned || !gpGlobals)
        return;

    const float now = gpGlobals->time;
    if (now < g_botPlayerModelsNextScanTime)
        return;

    // The PhysicsAPI callback is installed by Featureful's
    // Server_GetPhysicsInterface hook. Retry until the VFS is ready instead
    // of permanently caching an empty first-frame result.
    if (!g_gunmodGetFilesList || !g_engfuncs.pfnLoadFileForMe ||
        !g_engfuncs.pfnFreeFile) {
        g_botPlayerModelsNextScanTime = now + 0.5f;
        return;
    }

    int entryCount = 0;
    char** entries = g_gunmodGetFilesList("models/player/*", &entryCount, 0);
    if (!entries || entryCount <= 0) {
        // A valid default skin may still be directly readable even when this
        // engine build returns no directory entries for the wildcard search.
        AddBotPlayerModel("gordon", 6);
        if (g_botPlayerModelCount > 0) {
            g_botPlayerModelsScanned = true;
            return;
        }
        g_botPlayerModelsNextScanTime = now + 1.0f;
        return;
    }

    static const char prefix[] = "models/player/";
    for (int i = 0; i < entryCount &&
         g_botPlayerModelCount < MAX_BOT_PLAYER_MODELS; ++i) {
        const char* path = entries[i];
        if (!path || !EqualModelTextNoCase(path, prefix, sizeof(prefix) - 1))
            continue;

        const char* relative = path + sizeof(prefix) - 1;
        const char* slash = std::strchr(relative, '/');
        const char* name = relative;
        size_t nameLength = 0;

        if (slash) {
            // Some VFS builds return a canonical model file rather than
            // the immediate directory entry. Accept only <name>/<name>.mdl.
            if (slash == relative || std::strchr(slash + 1, '/') ||
                std::strchr(slash + 1, '\\'))
                continue;
            nameLength = static_cast<size_t>(slash - relative);
            const char* filename = slash + 1;
            const size_t filenameLength = std::strlen(filename);
            if (filenameLength != nameLength + 4 ||
                !EqualModelTextNoCase(filename, relative, nameLength) ||
                filename[nameLength] != '.' ||
                (filename[nameLength + 1] != 'm' && filename[nameLength + 1] != 'M') ||
                (filename[nameLength + 2] != 'd' && filename[nameLength + 2] != 'D') ||
                (filename[nameLength + 3] != 'l' && filename[nameLength + 3] != 'L'))
                continue;
        } else {
            // FS_Search("models/player/*") normally returns immediate
            // child directories. A root-level player.mdl is rejected by
            // the name validator; only its canonical subdirectory file
            // can be added by BotPlayerModelFileExists().
            nameLength = std::strlen(name);
            if (std::strchr(name, '\\'))
                continue;
        }

        if (!IsValidBotModelName(name, nameLength) ||
            (nameLength == sizeof("player") - 1 &&
             EqualModelTextNoCase(name, "player", nameLength)))
            continue;
        AddBotPlayerModel(name, nameLength);
    }

    // Gordon is only a fallback when its canonical model file exists.
    if (g_botPlayerModelCount == 0)
        AddBotPlayerModel("gordon", 6);

    if (g_botPlayerModelCount > 0) {
        g_botPlayerModelsScanned = true;
    } else {
        // Do not fall back to a model name that was never verified on disk.
        // Retry periodically in case a PAK/search path is mounted later.
        g_botPlayerModelsNextScanTime = now + 1.0f;
    }
}

const char* ChooseBotPlayerModel();

void EnsureBotModelsAssigned() {
    if (g_botPlayerModelCount <= 0 ||
        !g_engfuncs.pfnGetInfoKeyBuffer ||
        !g_engfuncs.pfnInfoKeyValue ||
        !g_engfuncs.pfnSetClientKeyValue ||
        !g_engfuncs.pfnIndexOfEdict)
        return;

    for (int slot = 0; slot < MAX_GUNMOD_BOTS; ++slot) {
        edict_t* bot = g_bots[slot].entity;
        if (!bot || bot->free || !bot->pvPrivateData ||
            !(bot->v.flags & FL_FAKECLIENT))
            continue;

        char* info = g_engfuncs.pfnGetInfoKeyBuffer(bot);
        const char* currentModel = info
            ? g_engfuncs.pfnInfoKeyValue(info, "model") : nullptr;
        bool currentModelIsValid = false;
        if (currentModel && currentModel[0]) {
            const size_t currentModelLength = std::strlen(currentModel);
            for (int i = 0; i < g_botPlayerModelCount; ++i) {
                const size_t modelLength = std::strlen(g_botPlayerModels[i]);
                if (currentModelLength == modelLength &&
                    EqualModelTextNoCase(currentModel,
                        g_botPlayerModels[i], modelLength)) {
                    currentModelIsValid = true;
                    break;
                }
            }
        }
        if (currentModelIsValid || !info)
            continue;

        const char* selectedModel = ChooseBotPlayerModel();
        if (!selectedModel || !selectedModel[0])
            continue;

        g_engfuncs.pfnSetClientKeyValue(
            g_engfuncs.pfnIndexOfEdict(bot) - 1, info,
            const_cast<char*>("model"), const_cast<char*>(selectedModel));
        ClientUserInfoChanged(bot, info);
    }
}

const char* ChooseBotPlayerModel() {
    ScanBotPlayerModels();
    if (g_botPlayerModelCount <= 0)
        return nullptr;

    bool inUse[MAX_BOT_PLAYER_MODELS] = {};
    for (int i = 0; i < g_botPlayerModelCount; ++i) {
        for (int slot = 0; slot < MAX_GUNMOD_BOTS; ++slot) {
            edict_t* other = g_bots[slot].entity;
            if (!other || other->free)
                continue;
            char* otherInfo = g_engfuncs.pfnGetInfoKeyBuffer(other);
            const char* otherModel = otherInfo
                ? g_engfuncs.pfnInfoKeyValue(otherInfo, "model") : nullptr;
            const size_t modelLength = std::strlen(g_botPlayerModels[i]);
            if (otherModel && std::strlen(otherModel) == modelLength &&
                EqualModelTextNoCase(otherModel, g_botPlayerModels[i],
                    modelLength)) {
                inUse[i] = true;
                break;
            }
        }
    }

    if (g_botModelShuffleCount != g_botPlayerModelCount ||
        g_botModelShuffleCursor >= g_botModelShuffleCount)
        RebuildBotModelShuffle();

    // Walk the shuffled bag and skip skins currently worn by another bot.
    // Skipped entries are consumed for this round, preventing repeated picks.
    while (g_botModelShuffleCursor < g_botModelShuffleCount) {
        const int modelIndex =
            g_botModelShuffle[g_botModelShuffleCursor++];
        if (modelIndex < 0 || modelIndex >= g_botPlayerModelCount ||
            inUse[modelIndex])
            continue;

        g_botModelLastSelected = modelIndex;
        return g_botPlayerModels[modelIndex];
    }

    // All models may be occupied by existing bots. Start a fresh round and
    // allow reuse only when the active bot population exhausts the model pool.
    RebuildBotModelShuffle();
    if (g_botModelShuffleCount <= 0)
        return nullptr;

    for (int i = 0; i < g_botModelShuffleCount; ++i) {
        const int modelIndex = g_botModelShuffle[g_botModelShuffleCursor++];
        if (modelIndex >= 0 && modelIndex < g_botPlayerModelCount) {
            g_botModelLastSelected = modelIndex;
            return g_botPlayerModels[modelIndex];
        }
    }
    return nullptr;
}
cvar_t gm_bot_quota = {"gm_bot_quota", "0", FCVAR_SERVER};
cvar_t gm_bot_skill = {"gm_bot_skill", "3", FCVAR_SERVER};
cvar_t gm_bot_enabled = {"gm_bot_enabled", "1", FCVAR_SERVER};
cvar_t gm_bot_debug = {"gm_bot_debug", "0", FCVAR_SERVER};
cvar_t gm_bot_hobby_enabled = {"gm_bot_hobby_enabled", "1", FCVAR_SERVER};
cvar_t gm_bot_hobby_spawn_chance = {"gm_bot_hobby_spawn_chance", "20", FCVAR_SERVER};
cvar_t gm_bot_panic_fall = {"gm_bot_panic_fall", "1", FCVAR_SERVER};
cvar_t gm_bot_panic_chance = {"gm_bot_panic_chance", "0.18", FCVAR_SERVER};
cvar_t gm_bot_chat_language = {"gm_bot_chat_language", "0", FCVAR_SERVER};
cvar_t gm_bot_separation = {"gm_bot_separation", "1", FCVAR_SERVER};
cvar_t gm_bot_separation_distance = {"gm_bot_separation_distance", "160", FCVAR_SERVER};

struct BotLoadoutWeaponSnapshot {
    char classname[64];
    int clip;
};

struct BotLoadoutSnapshot {
    bool valid;
    int weaponCount;
    BotLoadoutWeaponSnapshot weapons[MAX_WEAPONS];
    int ammo[MAX_AMMO_TYPES];
    char activeWeapon[64];
    bool longJump;
    int itemBits;
    int hobbyWeapon;
    float hobbySkill;
    bool superMode;
};

BotLoadoutSnapshot g_botLoadouts[MAX_GUNMOD_BOTS] = {};

float ClampFloat(float value, float low, float high);

void CaptureBotLoadout(int slot, CBasePlayer* player) {
    if (slot < 0 || slot >= MAX_GUNMOD_BOTS || !player)
        return;

    BotLoadoutSnapshot& snapshot = g_botLoadouts[slot];
    snapshot = {};
    for (int i = 0; i < MAX_WEAPONS; ++i) {
        CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
        if (!weapon || !weapon->pev || !weapon->pev->classname ||
            snapshot.weaponCount >= MAX_WEAPONS)
            continue;
        const char* classname = STRING(weapon->pev->classname);
        if (!classname || !classname[0] ||
            (IsCoopModeActive() &&
             (!std::strcmp(classname, "weapon_gravgun") ||
              !std::strcmp(classname, "weapon_portalgun"))))
            continue;
        BotLoadoutWeaponSnapshot& saved = snapshot.weapons[snapshot.weaponCount++];
        std::snprintf(saved.classname, sizeof(saved.classname), "%s", classname);
        saved.clip = weapon->m_iClip;
        if (weapon == player->m_pActiveItem)
            std::snprintf(snapshot.activeWeapon, sizeof(snapshot.activeWeapon), "%s", classname);
    }
    std::memcpy(snapshot.ammo, player->m_rgAmmo, sizeof(snapshot.ammo));
    snapshot.longJump = player->m_fLongJump;
    snapshot.itemBits = player->m_iItemsBits;
    snapshot.hobbyWeapon = g_bots[slot].hobbyWeapon;
    snapshot.hobbySkill = g_bots[slot].hobbySkill;
    snapshot.superMode = g_bots[slot].superMode;
    snapshot.valid = true;
}

bool RestoreBotLoadout(int slot, CBasePlayer* player) {
    if (slot < 0 || slot >= MAX_GUNMOD_BOTS || !player ||
        !g_botLoadouts[slot].valid)
        return false;

    BotLoadoutSnapshot& snapshot = g_botLoadouts[slot];
    player->RemoveAllWeapons();
    player->RemoveAllAmmo();
    for (int i = 0; i < snapshot.weaponCount; ++i) {
        const BotLoadoutWeaponSnapshot& saved = snapshot.weapons[i];
        if (!saved.classname[0] ||
            (IsCoopModeActive() &&
             (!std::strcmp(saved.classname, "weapon_gravgun") ||
              !std::strcmp(saved.classname, "weapon_portalgun"))))
            continue;
        player->GiveNamedItem(saved.classname);
        CBasePlayerWeapon* restored = player->GetWeaponByName(saved.classname);
        if (restored) {
            restored->m_iClip = saved.clip;
            restored->m_iClientClip = -1;
        }
    }
    std::memcpy(player->m_rgAmmo, snapshot.ammo, sizeof(snapshot.ammo));
    player->m_fLongJump = snapshot.longJump;
    player->m_iItemsBits = snapshot.itemBits;
    g_bots[slot].hobbyWeapon = IsCoopModeActive() &&
        (snapshot.hobbyWeapon == BOT_HOBBY_GRAVGUN ||
         snapshot.hobbyWeapon == BOT_HOBBY_PORTALGUN)
        ? BOT_HOBBY_NONE : snapshot.hobbyWeapon;
    g_bots[slot].hobbySkill = snapshot.hobbySkill;
    g_bots[slot].superMode = snapshot.superMode;
    if (snapshot.activeWeapon[0] &&
        !(IsCoopModeActive() &&
          (!std::strcmp(snapshot.activeWeapon, "weapon_gravgun") ||
           !std::strcmp(snapshot.activeWeapon, "weapon_portalgun"))) &&
        player->HasNamedPlayerItem(snapshot.activeWeapon))
        player->SelectItem(snapshot.activeWeapon);
    else
        player->SwitchToBestWeapon();

    snapshot.valid = false;
    return true;
}

// Forward declarations: separation logic appears before the shared ally/entity helpers.
bool UsesAllyCombatBehavior();
bool IsLiveBotEntity(const edict_t* entity);
int BotSlot(edict_t* entity);

void ApplyBotSeparation(BotState& state, float& forwardMove,
                        float& sideMove, const Vector& viewAngles) {
    // Separation is a Co-op formation rule. Keep it out of DM and the
    // independent single-player companion controller.
    if (!IsCoopModeActive() ||
        CVAR_GET_FLOAT("gm_bot_separation") == 0.0f ||
        !state.entity || state.entity->free)
        return;

    const float radius = ClampFloat(
        CVAR_GET_FLOAT("gm_bot_separation_distance"), 64.0f, 256.0f);
    Vector separation = g_vecZero;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        const edict_t* other = g_bots[i].entity;
        if (!other || other == state.entity || other->free ||
            !IsLiveBotEntity(other) ||
            other->v.deadflag != DEAD_NO || other->v.health <= 0.0f ||
            std::fabs(other->v.origin.z - state.entity->v.origin.z) > 64.0f)
            continue;

        Vector away = state.entity->v.origin - other->v.origin;
        away.z = 0.0f;
        const float distance = std::sqrt(away.x * away.x + away.y * away.y);
        if (distance >= radius)
            continue;

        if (distance < 0.5f) {
            // Use the logical Bot slot rather than client-edict numbering.
            // This produces stable, distinct escape directions even when
            // three or more Bots occupy exactly the same origin.
            const int selfSlot = BotSlot(state.entity);
            const float angle = static_cast<float>(
                (selfSlot >= 0 ? selfSlot : i) * 137.507764f);
            const float radians = angle * 0.01745329252f;
            away = Vector(std::cos(radians), std::sin(radians), 0.0f);
        } else {
            away = away * (1.0f / distance);
        }

        const float weight = (radius - distance) / radius;
        separation = separation + away * weight;
    }

    const float magnitude = std::sqrt(
        separation.x * separation.x + separation.y * separation.y);
    if (magnitude < 0.01f)
        return;

    separation = separation * (1.0f / magnitude);
    // Strong enough to create lateral clearance instead of merely nudging
    // Bots along the same leader path. Final movement remains speed-clamped.
    const float force = ClampFloat(magnitude, 0.0f, 1.0f) * 320.0f;
    const float yaw = viewAngles.y * 0.01745329252f;
    const float forwardSeparation =
        std::cos(yaw) * separation.x + std::sin(yaw) * separation.y;
    const float sideSeparation =
        std::sin(yaw) * separation.x - std::cos(yaw) * separation.y;

    forwardMove = ClampFloat(forwardMove + forwardSeparation * force,
        -BOT_MOVE_SPEED, BOT_MOVE_SPEED);
    sideMove = ClampFloat(sideMove + sideSeparation * force,
        -BOT_MOVE_SPEED, BOT_MOVE_SPEED);
}

void Print(const char* message) {
    if (g_engfuncs.pfnServerPrint)
        g_engfuncs.pfnServerPrint(message);
}

void Debug(const char* message) {
    if (CVAR_GET_FLOAT("gm_bot_debug") != 0.0f)
        Print(message);
}

int ClampInt(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

float ClampFloat(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

std::uint32_t CurrentBotMapCrc() {
    const char* mapName = gpGlobals ? STRING(gpGlobals->mapname) : nullptr;
    std::uint32_t hash = 2166136261u;
    if (mapName) {
        for (const unsigned char* p = reinterpret_cast<const unsigned char*>(mapName); *p; ++p) {
            hash ^= *p;
            hash *= 16777619u;
        }
    }
    return hash ? hash : 1u;
}

BotLanguage CurrentBotLanguage() {
    return CVAR_GET_FLOAT("gm_bot_chat_language") >= 0.5f
        ? BotLanguage::English : BotLanguage::Chinese;
}

void QueueBotChatLine(edict_t* bot, BotChatCategory category, float now) {
    if (!bot || bot->free)
        return;
    const unsigned int random = static_cast<unsigned int>(
        g_engfuncs.pfnRandomLong(1, 0x7fffffff));
    const char* line = BotChat_SelectLine(category, CurrentBotLanguage(), random);
    if (line && line[0])
        GunmodBotChat_QueueReply(bot, line, now + 0.12f, 0);
}

void QueueBotPanicLine(edict_t* bot, PanicFallMessage message, float now) {
    const char* line = PanicFallMessageText(message);
    if (bot && !bot->free && line && line[0])
        GunmodBotChat_QueueReply(bot, line, now + 0.12f, 0);
}

float Dot(const Vector& a, const Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float NormalizeAngle(float angle) {
    while (angle > 180.0f) angle -= 360.0f;
    while (angle < -180.0f) angle += 360.0f;
    return angle;
}

float DistanceSquared(const Vector& a, const Vector& b) {
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return x*x + y*y + z*z;
}

// BotState slots are logical Gunmod identities, not engine client slots.
// Keep this lookup independent of ENTINDEX()/pfnIndexOfEdict so the AI state
// manager can later own ordinary server edicts that are not FakeClients.
int BotSlot(edict_t* entity) {
    if (!entity)
        return -1;

    for (int slot = 0; slot < MAX_GUNMOD_BOTS; ++slot) {
        if (g_bots[slot].entity == entity)
            return slot;
    }
    return -1;
}

bool IsLiveFakeClient(const edict_t* entity) {
    return entity && !entity->free &&
        (entity->v.flags & FL_FAKECLIENT) != 0;
}

// A live Bot is identified by Gunmod's own entity registry, not by the
// engine's FakeClient flag. This allows server-owned Bot edicts to share
// the AI state manager without consuming an engine client slot.
bool IsLiveBotEntity(const edict_t* entity) {
    if (!entity || entity->free)
        return false;
    const int slot = BotSlot(const_cast<edict_t*>(entity));
    return slot >= 0 && g_bots[slot].entitySerialNumber == entity->serialnumber;
}

int CountHumanClients() {
    if (!gpGlobals || !g_engfuncs.pfnPEntityOfEntIndex)
        return 0;

    int count = 0;
    for (int i = 1; i <= gpGlobals->maxClients; ++i) {
        edict_t* entity = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!entity || entity->free || (entity->v.flags & FL_FAKECLIENT) ||
            !entity->pvPrivateData)
            continue;
        ++count;
    }
    return count;
}

int CountBots() {
    int count = 0;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        if (IsLiveBotEntity(g_bots[i].entity))
            ++count;
    }
    return count;
}

void ResetState(BotState& state, edict_t* entity) {
    state = BotState();
    state.entity = entity;
    state.entitySerialNumber = entity ? entity->serialnumber : -1;
    state.nextThink = (gpGlobals ? gpGlobals->time : 0.0f) +
        g_engfuncs.pfnRandomFloat(0.0f, BOT_THINK_INTERVAL);
    state.lastThinkTime = gpGlobals ? gpGlobals->time : 0.0f;
    state.nextEnemyScan = state.nextThink + 0.2f;
    state.nextWander = state.nextThink + g_engfuncs.pfnRandomFloat(0.2f, 1.0f);
    state.nextStrafe = state.nextThink + g_engfuncs.pfnRandomFloat(0.4f, 1.2f);
    state.nextKZStrafe = state.nextThink;
    state.nextObstacleJump = state.nextThink + g_engfuncs.pfnRandomFloat(0.05f, 0.18f);
    state.nextAimJitter = state.nextThink;
    state.nextWeaponEvaluation = state.nextThink;
    state.superMode = false;
    state.hobbyWeapon = BOT_HOBBY_NONE;
    state.hobbySkill = 1.0f;
    state.yaw = entity ? entity->v.angles.y : 0.0f;
    state.strafeSign = (g_engfuncs.pfnRandomLong(0, 1) == 0) ? -1.0f : 1.0f;
    state.lastProgressCheck = state.nextThink;
    state.lastOrigin = entity ? entity->v.origin : Vector(0, 0, 0);
    state.wasGrounded = entity && (entity->v.flags & FL_ONGROUND);
    state.lastGroundedOrigin = entity ? entity->v.origin : Vector(0, 0, 0);
    state.lastHealth = entity ? entity->v.health : 100.0f;
    state.nextIdleChat = state.nextThink + g_engfuncs.pfnRandomFloat(25.0f, 55.0f);
    state.serial = ++g_botSerial;
}

const char* HobbyWeaponClass(int hobby) {
    switch (hobby) {
    case BOT_HOBBY_SHOTGUN: return "weapon_shotgun";
    case BOT_HOBBY_MP5: return "weapon_9mmAR";
    case BOT_HOBBY_PISTOL: return "weapon_9mmhandgun";
    case BOT_HOBBY_MAGNUM: return "weapon_357";
    case BOT_HOBBY_CROSSBOW: return "weapon_crossbow";
    case BOT_HOBBY_RPG: return "weapon_rpg";
    case BOT_HOBBY_GAUSS: return "weapon_gauss";
    case BOT_HOBBY_AR2: return "weapon_ar2";
    // GoldSrc's laser tripmine is exposed as weapon_tripmine.
    case BOT_HOBBY_TRIPMINE: return "weapon_tripmine";
    case BOT_HOBBY_EGON: return "weapon_egon";
    case BOT_HOBBY_HORNETGUN: return "weapon_hornetgun";
    case BOT_HOBBY_DISPLACER: return "weapon_displacer";
    case BOT_HOBBY_HANDGRENADE: return "weapon_handgrenade";
    case BOT_HOBBY_SATCHEL: return "weapon_satchel";
    case BOT_HOBBY_SNARK: return "weapon_snark";
    case BOT_HOBBY_GRAVGUN: return "weapon_gravgun";
    case BOT_HOBBY_PORTALGUN: return "weapon_portalgun";
    case BOT_HOBBY_GATEOFBABYLON: return "weapon_gateofbabylon";
    case BOT_HOBBY_BIG_COCK: return "weapon_big_cock";
    default: return nullptr;
    }
}

// Refill only extension weapons whose dedicated ammo has no normal map
// pickup route. Do not top off shared Half-Life ammo such as 9mm or shells.
void GrantSpecialtyWeaponAmmo(CBasePlayer* player, const char* classname) {
    if (!player || !classname)
        return;

    if (!std::strcmp(classname, "weapon_ar2")) {
        // AR2 owns two dedicated ammo pools: its primary rounds and the
        // collision-kill energy ball. GiveAmmo applies the registered carry
        // limits, so this cannot exceed the server's ammo configuration.
        player->GiveAmmo(200, "AR2");
        player->GiveAmmo(20, "AR2grenades");
    }
}

bool IsPreferredWeapon(const BotState& state, const CBasePlayerWeapon* weapon) {
    if (!weapon || !weapon->pev || !weapon->pev->classname)
        return false;
    const char* preferred = HobbyWeaponClass(state.hobbyWeapon);
    return preferred && !std::strcmp(STRING(weapon->pev->classname), preferred);
}

void AssignBotHobby(BotState& state, CBasePlayer* player) {
    if (!player)
        return;

    // A quarter of bots have no fixed weapon specialty. The remaining
    // distribution covers ordinary HL weapons and Gunmod extensions.
    // Portal specialists are intentionally rare to prevent portal-gun
    // saturation in ordinary matches.
    state.hobbyWeapon = BOT_HOBBY_NONE;
    if (CVAR_GET_FLOAT("gm_bot_hobby_enabled") != 0.0f) {
        struct HobbyChoice { int hobby; int weight; };
        // Independent mode pools: same initial balance, separate future tuning.
        static const HobbyChoice deathmatchChoices[] = {
            {BOT_HOBBY_NONE, 20},
            {BOT_HOBBY_SHOTGUN, 9}, {BOT_HOBBY_MP5, 10},
            {BOT_HOBBY_PISTOL, 7}, {BOT_HOBBY_MAGNUM, 5},
            {BOT_HOBBY_CROSSBOW, 6}, {BOT_HOBBY_RPG, 7},
            {BOT_HOBBY_GAUSS, 5}, {BOT_HOBBY_AR2, 8},
            {BOT_HOBBY_TRIPMINE, 6}, {BOT_HOBBY_EGON, 4},
            {BOT_HOBBY_HORNETGUN, 4}, {BOT_HOBBY_DISPLACER, 3},
            {BOT_HOBBY_HANDGRENADE, 3}, {BOT_HOBBY_SATCHEL, 2},
            {BOT_HOBBY_SNARK, 2}, {BOT_HOBBY_GATEOFBABYLON, 4},
            {BOT_HOBBY_BIG_COCK, 2}
        };
        static const HobbyChoice coopChoices[] = {
            {BOT_HOBBY_NONE, 20},
            {BOT_HOBBY_SHOTGUN, 9}, {BOT_HOBBY_MP5, 10},
            {BOT_HOBBY_PISTOL, 7}, {BOT_HOBBY_MAGNUM, 5},
            {BOT_HOBBY_CROSSBOW, 6}, {BOT_HOBBY_RPG, 7},
            {BOT_HOBBY_GAUSS, 5}, {BOT_HOBBY_AR2, 8},
            {BOT_HOBBY_TRIPMINE, 6}, {BOT_HOBBY_EGON, 4},
            {BOT_HOBBY_HORNETGUN, 4}, {BOT_HOBBY_DISPLACER, 3},
            {BOT_HOBBY_HANDGRENADE, 3}, {BOT_HOBBY_SATCHEL, 2},
            {BOT_HOBBY_SNARK, 2}, {BOT_HOBBY_GATEOFBABYLON, 4},
            {BOT_HOBBY_BIG_COCK, 2}
        };
        const HobbyChoice* choices = IsCoopModeActive()
            ? coopChoices : deathmatchChoices;
        const unsigned int choiceCount = IsCoopModeActive()
            ? sizeof(coopChoices) / sizeof(coopChoices[0])
            : sizeof(deathmatchChoices) / sizeof(deathmatchChoices[0]);
        int totalWeight = 0;
        for (unsigned int i = 0; i < choiceCount; ++i)
            totalWeight += choices[i].weight;
        int roll = g_engfuncs.pfnRandomLong(1, totalWeight);
        for (unsigned int i = 0; i < choiceCount; ++i) {
            roll -= choices[i].weight;
            if (roll <= 0) {
                state.hobbyWeapon = choices[i].hobby;
                break;
            }
        }
    }

    state.hobbySkill = state.hobbyWeapon == BOT_HOBBY_NONE
        ? 1.0f : g_engfuncs.pfnRandomFloat(1.15f, 1.55f);

    // Hobbies influence preference, not free inventory grants. Only grant
    // the preferred weapon occasionally, preserving normal map pickup flow.
    const int spawnChance = ClampInt(static_cast<int>(CVAR_GET_FLOAT("gm_bot_hobby_spawn_chance")), 0, 100);
    const bool guaranteedSpecialtyKit =
        state.hobbyWeapon == BOT_HOBBY_PORTALGUN ||
        state.hobbyWeapon == BOT_HOBBY_GATEOFBABYLON;
    if (state.hobbyWeapon != BOT_HOBBY_NONE &&
        (guaranteedSpecialtyKit || g_engfuncs.pfnRandomLong(1, 100) <= spawnChance)) {
        const char* classname = HobbyWeaponClass(state.hobbyWeapon);
        if (classname) {
            player->GiveNamedItem(classname);
            GrantSpecialtyWeaponAmmo(player, classname);
            if (state.hobbyWeapon == BOT_HOBBY_GATEOFBABYLON) {
                // Equip the specialty weapon directly. Its deliberately low
                // native priority must not prevent the bot from trying it.
                for (int i = 0; i < MAX_WEAPONS; ++i) {
                    CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
                    if (weapon && weapon->pev && weapon->pev->classname &&
                        !std::strcmp(STRING(weapon->pev->classname), classname)) {
                        player->SwitchWeapon(weapon);
                        break;
                    }
                }
            } else {
                player->SwitchToBestWeapon();
            }
        }
    }
}

bool IsTrackedBot(edict_t* entity) {
    const int slot = BotSlot(entity);
    return slot >= 0 && IsLiveBotEntity(entity) && g_bots[slot].entity == entity;
}

void RemoveBotAt(int slot) {
    if (slot < 0 || slot >= MAX_GUNMOD_BOTS)
        return;

    edict_t* entity = g_bots[slot].entity;
    if (!IsLiveBotEntity(entity)) {
        // Client edicts are reused across map transitions. Never neutralize or
        // kick a human if an old bot state now points at a reused player slot.
        g_bots[slot] = BotState();
        g_botPersistentNames[slot][0] = '\0';
        g_botPersistentModels[slot][0] = '\0';
        return;
    }

    // A server-owned Bot has no sv_client_t to disconnect. Remove its
    // ordinary server edict directly; FakeClients still use the kick path.
    if (!(entity->v.flags & FL_FAKECLIENT)) {
        g_bots[slot] = BotState();
        g_botPersistentNames[slot][0] = '\0';
        g_botPersistentModels[slot][0] = '\0';
        if (g_engfuncs.pfnRemoveEntity)
            g_engfuncs.pfnRemoveEntity(entity);
        return;
    }

    // Xash3D keeps client edicts allocated after disconnect. Neutralize the
    // game entity immediately so other bots cannot acquire it as a live
    // target and its old player model cannot remain visible while the engine
    // processes the disconnect command.
    entity->v.flags |= FL_NOTARGET;
    entity->v.takedamage = DAMAGE_NO;
    entity->v.solid = SOLID_NOT;
    entity->v.movetype = MOVETYPE_NONE;
    entity->v.health = 0.0f;
    entity->v.deadflag = DEAD_DEAD;
    entity->v.velocity = g_vecZero;
    entity->v.modelindex = 0;
    entity->v.model = 0;

    // A fake client occupies both a game edict and an engine sv_client_t
    // slot. Removing only the edict does not release the engine client slot.
    // Queue Xash3D's kick command so SV_DropClient performs the real client
    // disconnect, broadcasts the empty userinfo record and frees the slot.
    // Do not call ServerExecute here: this function can run from a game-DLL
    // callback, and recursively executing the command buffer is unsafe.
    const int userId = g_engfuncs.pfnGetPlayerUserId
        ? g_engfuncs.pfnGetPlayerUserId(entity) : -1;
    g_bots[slot] = BotState();
    // A manually removed bot no longer owns its old skin; the next bot in
    // this slot receives a fresh shuffle-bag selection.
    g_botPersistentNames[slot][0] = '\0';
    g_botPersistentModels[slot][0] = '\0';

    if (userId < 0 || !g_engfuncs.pfnServerCommand) {
        Debug("[Gunmod Bot] Could not queue engine disconnect for fake client.\n");
        return;
    }

    char command[48];
    std::snprintf(command, sizeof(command), "kick #%d\n", userId);
    g_engfuncs.pfnServerCommand(command);
}
void RemoveAllBots() {
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i)
        RemoveBotAt(i);
}

bool CreateBot(const char* requestedName) {
    if (!g_pGameRules || !gpGlobals) {
        Print("[Gunmod Bot] Game rules are not ready.\\n");
        return false;
    }

    const bool singlePlayerNpc = !g_pGameRules->IsMultiplayer();
    // NPC companions do not occupy player slots. In single-player, the
    // local player can be absent from the client list during early map init;
    // do not apply the multiplayer FakeClient first-human gate to NPCs.
    if (!singlePlayerNpc && CountHumanClients() <= 0) {
        Debug("[Gunmod Bot] Waiting for a human client before creating multiplayer bots.\\n");
        return false;
    }
    const bool coopMode = IsCoopModeActive();
    int slot = -1;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        if (!IsLiveBotEntity(g_bots[i].entity)) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        Print("[Gunmod Bot] Bot tracking capacity reached.\\n");
        return false;
    }

    char name[32];
    if (requestedName && requestedName[0]) {
        std::snprintf(name, sizeof(name), "%s", requestedName);
        std::snprintf(g_botPersistentNames[slot], sizeof(g_botPersistentNames[slot]), "%s", name);
    } else {
        if (!g_botPersistentNames[slot][0])
            std::snprintf(g_botPersistentNames[slot], sizeof(g_botPersistentNames[slot]), "GunmodBot%02d", slot + 1);
        std::snprintf(name, sizeof(name), "%s", g_botPersistentNames[slot]);
    }
    name[sizeof(name) - 1] = '\0';

    if (!g_botPersistentModels[slot][0]) {
        const char* chosenModel = ChooseBotPlayerModel();
        if (chosenModel && chosenModel[0])
            std::snprintf(g_botPersistentModels[slot], sizeof(g_botPersistentModels[slot]), "%s", chosenModel);
    }
    char selectedModel[32] = {};
    std::snprintf(selectedModel, sizeof(selectedModel), "%s", g_botPersistentModels[slot]);

    edict_t* entity = nullptr;
    if (singlePlayerNpc) {
        // Single-player companions are ordinary server-owned NPC-style player
        // entities. They do not consume a client slot and have independent
        // CBasePlayer inventory/health state.
        entity = g_engfuncs.pfnCreateNamedEntity
            ? g_engfuncs.pfnCreateNamedEntity(ALLOC_STRING("gunmod_bot")) : nullptr;
        if (!entity || entity->free) {
            Print("[Gunmod Bot] Engine could not allocate a single-player Bot entity.\\n");
            return false;
        }
        if (DispatchSpawn(entity) < 0) {
            g_engfuncs.pfnRemoveEntity(entity);
            Print("[Gunmod Bot] Single-player Bot entity Spawn failed.\\n");
            return false;
        }

        // Single-player maps often have only one info_player_start. Spawn the
        // companion beside the human instead of stacking both player hulls.
        edict_t* human = nullptr;
        for (int clientIndex = 1; clientIndex <= gpGlobals->maxClients; ++clientIndex) {
            edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(clientIndex);
            if (!candidate || candidate == entity || candidate->free ||
                !candidate->pvPrivateData || (candidate->v.flags & FL_FAKECLIENT))
                continue;
            CBasePlayer* humanPlayer = (CBasePlayer*)CBasePlayer::Instance(&candidate->v);
            if (humanPlayer && humanPlayer->IsFullyAlive()) {
                human = candidate;
                break;
            }
        }
        if (human) {
            const float yaw = human->v.angles.y * 0.017453292519943295f;
            const Vector forward(std::cos(yaw), std::sin(yaw), 0.0f);
            const Vector right(std::sin(yaw), -std::cos(yaw), 0.0f);
            const Vector offsets[] = {
                right * 72.0f, right * -72.0f,
                forward * -88.0f, forward * 104.0f,
                right * 112.0f + forward * -48.0f,
                right * -112.0f + forward * -48.0f
            };
            bool placedBesideHuman = false;
            for (unsigned int i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
                const Vector candidateOrigin = human->v.origin + offsets[i];
                TraceResult placement;
                UTIL_TraceHull(candidateOrigin, candidateOrigin, dont_ignore_monsters,
                    1, entity, &placement);
                if (placement.fStartSolid || placement.fAllSolid ||
                    placement.flFraction < 1.0f)
                    continue;
                SET_ORIGIN(entity, candidateOrigin);
                entity->v.groundentity = nullptr;
                entity->v.flags &= ~FL_ONGROUND;
                placedBesideHuman = true;
                break;
            }
            // Never leave a newly-created companion at the human's origin.
            // That makes the two entities touch the same pickups and can
            // route player-facing effects through the overlapping hulls.
            if (!placedBesideHuman) {
                g_engfuncs.pfnRemoveEntity(entity);
                Print("[Gunmod Bot] No collision-free single-player spawn position was found.\\n");
                return false;
            }
        }

        // This companion is a monster-side server entity, not a player.
        // CBasePlayer inheritance supplies its private weapon/inventory frame,
        // while clearing FL_CLIENT keeps it out of every player/client scan.
        entity->v.classname = ALLOC_STRING("gunmod_bot");
        entity->v.netname = ALLOC_STRING(name);
        entity->v.movetype = MOVETYPE_STEP;
        entity->v.flags |= FL_MONSTER;
        entity->v.flags &= ~(FL_CLIENT | FL_FAKECLIENT);
        entity->v.solid = SOLID_SLIDEBOX;
        entity->v.takedamage = DAMAGE_AIM;
        if (selectedModel[0]) {
            char modelPath[96] = {};
            std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
                selectedModel, selectedModel);
            SET_MODEL(entity, modelPath);
        }

        // DispatchSpawn ran before the player model was assigned. Rebuild the
        // player hull and animation state now that LookupActivity/LookupSequence
        // can query the actual studio model.
        UTIL_SetSize(&entity->v,
            (entity->v.flags & FL_DUCKING) ? VEC_DUCK_HULL_MIN : VEC_HULL_MIN,
            (entity->v.flags & FL_DUCKING) ? VEC_DUCK_HULL_MAX : VEC_HULL_MAX);
        UTIL_SetOrigin(&entity->v, entity->v.origin);
        CBasePlayer* npcPlayer =
            (CBasePlayer*)CBasePlayer::Instance(&entity->v);
        if (npcPlayer) {
            npcPlayer->SetAnimation(PLAYER_IDLE);
            npcPlayer->StudioFrameAdvance();
        }
    } else {
        // Deathmatch and Co-op retain the original engine FakeClient lifecycle.
        // This keeps normal multiplayer spawn, damage, equipment and client
        // frame handling isolated from the single-player NPC implementation.
        entity = g_engfuncs.pfnCreateFakeClient
            ? g_engfuncs.pfnCreateFakeClient(name) : nullptr;
        if (!entity) {
            Print("[Gunmod Bot] Engine could not allocate a multiplayer FakeClient slot.\\n");
            return false;
        }
        entity->v.flags |= FL_FAKECLIENT;
        char* info = g_engfuncs.pfnGetInfoKeyBuffer
            ? g_engfuncs.pfnGetInfoKeyBuffer(entity) : nullptr;
        if (info && g_engfuncs.pfnSetClientKeyValue && g_engfuncs.pfnIndexOfEdict) {
            const int clientIndex = g_engfuncs.pfnIndexOfEdict(entity) - 1;
            g_engfuncs.pfnSetClientKeyValue(clientIndex, info, const_cast<char*>("name"), name);
            if (selectedModel[0])
                g_engfuncs.pfnSetClientKeyValue(clientIndex, info,
                    const_cast<char*>("model"), selectedModel);
            g_engfuncs.pfnSetClientKeyValue(clientIndex, info,
                const_cast<char*>("topcolor"), const_cast<char*>("0"));
            g_engfuncs.pfnSetClientKeyValue(clientIndex, info,
                const_cast<char*>("bottomcolor"), const_cast<char*>("0"));
        }

        char rejectReason[128] = {};
        if (!ClientConnect(entity, name, "127.0.0.1", rejectReason)) {
            Print("[Gunmod Bot] ClientConnect rejected bot: ");
            Print(rejectReason);
            Print("\\n");
            g_engfuncs.pfnRemoveEntity(entity);
            return false;
        }
        ClientPutInServer(entity);
        entity->v.flags |= FL_FAKECLIENT | FL_CLIENT;
        entity->v.solid = SOLID_SLIDEBOX;
        entity->v.takedamage = DAMAGE_AIM;
        entity->v.movetype = MOVETYPE_WALK;

        info = g_engfuncs.pfnGetInfoKeyBuffer
            ? g_engfuncs.pfnGetInfoKeyBuffer(entity) : nullptr;
        if (info) {
            if (selectedModel[0] && g_engfuncs.pfnSetClientKeyValue &&
                g_engfuncs.pfnIndexOfEdict) {
                g_engfuncs.pfnSetClientKeyValue(g_engfuncs.pfnIndexOfEdict(entity) - 1,
                    info, const_cast<char*>("model"), selectedModel);
            }
            ClientUserInfoChanged(entity, info);
        }
        if (!entity->v.netname)
            entity->v.netname = ALLOC_STRING(name);
    }

    CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&entity->v);
    if (!player) {
        Print(singlePlayerNpc
            ? "[Gunmod Bot] Single-player NPC player initialization failed.\\n"
            : "[Gunmod Bot] FakeClient player initialization failed.\\n");
        if (!singlePlayerNpc && entity->pvPrivateData)
            ClientDisconnect(entity);
        g_engfuncs.pfnRemoveEntity(entity);
        return false;
    }

    // CTF FakeClients do not receive the human InitHUD team-assignment path.
    // Assign their team explicitly so CTF objectives, teammate relations and
    // the stock name/health/armor target status bar can identify them.
    if (!singlePlayerNpc && GunmodCTF_IsActive() && g_pGameRules)
        g_pGameRules->SetDefaultPlayerTeam(player);

    // PlayerSpawn may provide the ordinary campaign arsenal. NPC companions
    // start with an empty, private inventory so the one-weapon pickup rule is
    // meaningful instead of being blocked by default pistol/crowbar items.
    if (singlePlayerNpc) {
        player->RemoveAllWeapons();
        player->RemoveAllAmmo();
    }

    player->SwitchToBestWeapon();
    ResetState(g_bots[slot], entity);
    AssignBotHobby(g_bots[slot], player);

    // Only Co-op persists FakeClient loadouts across map transitions. Filter
    // forbidden utility weapons at the persistence boundary as well.
    if (coopMode)
        RestoreBotLoadout(slot, player);
    else
        g_botLoadouts[slot].valid = false;

    char message[112];
    std::snprintf(message, sizeof(message),
        "[Gunmod Bot] Added %s (%s, slot %d).\\n", name,
        singlePlayerNpc ? "single-player NPC" :
            (coopMode ? "Co-op FakeClient" : "DM FakeClient"),
        slot + 1);
    Print(message);
    return true;
}

bool IsValidPlayer(edict_t* entity) {
    if (!entity || entity->free || !entity->pvPrivateData)
        return false;
    CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&entity->v);
    return player && player->IsFullyAlive() && !player->IsObserver();
}

bool HasLineOfSight(edict_t* observer, edict_t* target) {
    if (!observer || !target)
        return false;
    const Vector start = observer->v.origin + observer->v.view_ofs;
    const Vector end = target->v.origin + target->v.view_ofs * 0.72f;
    TraceResult trace;
    g_engfuncs.pfnTraceLine(&start.x, &end.x, 0, observer, &trace);
    return trace.flFraction >= 0.995f || trace.pHit == target;
}

edict_t* FindEnemy(edict_t* bot, bool superMode) {
    if (!bot || !g_pGameRules || !gpGlobals)
        return nullptr;

    CBasePlayer* botPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    if (!botPlayer)
        return nullptr;

    if (GunmodCTF_IsActive()) {
        Vector objective = g_vecZero;
        edict_t* flagCarrier = nullptr;
        int role = 0;
        if (GunmodCTF_GetBotObjective(botPlayer, objective, &flagCarrier, &role) &&
            role == GUNMOD_CTF_BOT_HUNT_CARRIER && flagCarrier &&
            IsValidPlayer(flagCarrier) && HasLineOfSight(bot, flagCarrier))
            return flagCarrier;
    }

    edict_t* best = nullptr;
    float bestDistance = superMode ? 1.0e30f : BOT_MAX_SIGHT * BOT_MAX_SIGHT;

    if (UsesAllyCombatBehavior()) {
        // In Co-op and single-player, target hostile server-side monsters rather than players.
        // The SDK relationship table keeps allied scientists and guards safe.
        CBaseEntity* candidate = nullptr;
        float bestCoopScore = 1.0e30f;
        while ((candidate = UTIL_FindEntityInSphere(candidate, bot->v.origin, BOT_MAX_SIGHT)) != nullptr) {
            if (candidate == botPlayer || !candidate->pev || candidate->IsPlayer() ||
                candidate->Classify() == CLASS_NONE || !candidate->IsFullyAlive() ||
                (candidate->pev->flags & FL_NOTARGET))
                continue;

            const int relation = botPlayer->IRelationship(candidate);
            if (relation < R_DL || !botPlayer->FVisible(candidate))
                continue;

            const float distance = DistanceSquared(bot->v.origin, candidate->pev->origin);

            // In Co-op, help the human who is actually under pressure instead
            // of selecting only the monster nearest to the bot itself.
            float humanThreatDistance = 1.0e30f;
            for (int i = 1; i <= gpGlobals->maxClients; ++i) {
                edict_t* human = g_engfuncs.pfnPEntityOfEntIndex(i);
                if (!human || human == bot || (human->v.flags & FL_FAKECLIENT) ||
                    !IsValidPlayer(human))
                    continue;
                const float threatDistance =
                    DistanceSquared(human->v.origin, candidate->pev->origin);
                if (threatDistance < humanThreatDistance)
                    humanThreatDistance = threatDistance;
            }

            const float botDistance = std::sqrt(distance);
            const float humanDistance = std::sqrt(humanThreatDistance);
            const float score = botDistance +
                (humanDistance < 900.0f ? humanDistance * 0.42f : 380.0f);
            if (score >= bestCoopScore)
                continue;
            bestCoopScore = score;
            best = candidate->edict();
            bestDistance = distance;
        }
        return best;
    }

    for (int i = 1; i <= gpGlobals->maxClients; ++i) {
        edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!candidate || candidate == bot || !IsValidPlayer(candidate) ||
            (candidate->v.flags & FL_NOTARGET))
            continue;

        CBasePlayer* candidatePlayer = (CBasePlayer*)CBasePlayer::Instance(&candidate->v);
        if (!candidatePlayer)
            continue;

        const int relation = g_pGameRules->PlayerRelationship(botPlayer, candidatePlayer);
        // In free-for-all modes Xash may report GR_NEUTRAL for opponents.
        // Only explicit teammates/allies should be excluded from targeting.
        if (relation == GR_TEAMMATE || relation == GR_ALLY)
            continue;

        const float distance = DistanceSquared(bot->v.origin, candidate->v.origin);
        if (distance >= bestDistance || (!superMode && !HasLineOfSight(bot, candidate)))
            continue;
        best = candidate;
        bestDistance = distance;
    }
    return best;
}

// Compatibility entry point retained for the build-boundary audit. Ordinary
// callers use the standard visibility-limited target search.
edict_t* FindEnemy(edict_t* bot) {
    return FindEnemy(bot, false);
}

struct CombatSituation {
    int enemyCount;
    int clusteredCount;
    float fastestEnemy;
    float averageEnemySpeed;
    float nearestDistance;
    float targetDistance;
    bool friendlyNearTarget;
};

bool IsHostilePlayer(CBasePlayer* observer, CBasePlayer* candidate) {
    if (!observer || !candidate || !g_pGameRules)
        return false;
    const int relation = g_pGameRules->PlayerRelationship(observer, candidate);
    // Neutral is hostile in FFA; only explicit team/ally relations are friendly.
    return relation != GR_TEAMMATE && relation != GR_ALLY;
}

void AddSituationEnemy(CombatSituation& situation, edict_t* candidate,
                       const Vector& origin, const edict_t* primaryTarget) {
    if (!candidate || candidate->free)
        return;
    const float distanceSq = DistanceSquared(origin, candidate->v.origin);
    if (distanceSq > 1500.0f * 1500.0f)
        return;
    const float distance = std::sqrt(distanceSq);
    ++situation.enemyCount;
    situation.averageEnemySpeed += candidate->v.velocity.Length();
    situation.fastestEnemy = std::max(situation.fastestEnemy, candidate->v.velocity.Length());
    situation.nearestDistance = std::min(situation.nearestDistance, distance);
    if (primaryTarget &&
        DistanceSquared(primaryTarget->v.origin, candidate->v.origin) < 420.0f * 420.0f)
        ++situation.clusteredCount;
}

CombatSituation AnalyzeCombatSituation(edict_t* bot, edict_t* primaryTarget) {
    CombatSituation situation = {};
    situation.nearestDistance = 1.0e30f;
    if (!bot || bot->free || !g_pGameRules || !gpGlobals)
        return situation;
    if (primaryTarget && (primaryTarget->free || !primaryTarget->pvPrivateData ||
        (primaryTarget->v.flags & FL_NOTARGET) ||
        primaryTarget->v.deadflag != DEAD_NO || primaryTarget->v.health <= 0.0f))
        primaryTarget = nullptr;
    situation.targetDistance = primaryTarget
        ? std::sqrt(DistanceSquared(bot->v.origin, primaryTarget->v.origin)) : 1.0e30f;

    CBasePlayer* observer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    if (!observer)
        return situation;

    if (UsesAllyCombatBehavior()) {
        CBaseEntity* candidate = nullptr;
        while ((candidate = UTIL_FindEntityInSphere(candidate, bot->v.origin, 1500.0f)) != nullptr) {
            if (candidate == observer || !candidate->pev || candidate->IsPlayer() ||
                !candidate->IsFullyAlive() || (candidate->pev->flags & FL_NOTARGET))
                continue;
            if (observer->IRelationship(candidate) < R_DL || !observer->FVisible(candidate))
                continue;
            AddSituationEnemy(situation, candidate->edict(), bot->v.origin, primaryTarget);
        }
        // Co-op players are allies, not targets, but their proximity to an
        // explosive splash point must still suppress unsafe RPG shots.
        for (int i = 1; i <= gpGlobals->maxClients; ++i) {
            edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
            if (!candidate || candidate == bot || !IsValidPlayer(candidate))
                continue;
            if (primaryTarget &&
                DistanceSquared(primaryTarget->v.origin, candidate->v.origin) < 520.0f * 520.0f)
                situation.friendlyNearTarget = true;
        }
    } else {
        for (int i = 1; i <= gpGlobals->maxClients; ++i) {
            edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
            if (!candidate || candidate == bot || !IsValidPlayer(candidate) ||
                (candidate->v.flags & FL_NOTARGET))
                continue;
            CBasePlayer* candidatePlayer = (CBasePlayer*)CBasePlayer::Instance(&candidate->v);
            if (!candidatePlayer)
                continue;
            if (!IsHostilePlayer(observer, candidatePlayer)) {
                if (primaryTarget && DistanceSquared(primaryTarget->v.origin, candidate->v.origin) < 520.0f * 520.0f)
                    situation.friendlyNearTarget = true;
                continue;
            }
            AddSituationEnemy(situation, candidate, bot->v.origin, primaryTarget);
        }
    }

    if (situation.enemyCount > 0)
        situation.averageEnemySpeed /= situation.enemyCount;
    else
        situation.nearestDistance = 1.0e30f;
    if (primaryTarget && situation.clusteredCount == 0)
        situation.clusteredCount = 1;
    return situation;
}

float MaxSafeFallDrop(edict_t* bot, float verticalVelocity)
{
    if (!bot)
        return 0.0f;
    float gravity = CVAR_GET_FLOAT("sv_gravity");
    if (gravity < 1.0f)        gravity = 800.0f;    gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;

    // GoldSrc starts applying fall damage above 580 units/sec. Keep a small
    // margin so movement and hull-trace quantization cannot cross that limit.
    const float maxSafeSpeed = 580.0f;
    const float downwardSpeed = std::max(0.0f, -verticalVelocity);
    const float remainingSpeedSq = maxSafeSpeed * maxSafeSpeed -
        downwardSpeed * downwardSpeed;
    if (remainingSpeedSq <= 0.0f)
        return 0.0f;
    return std::max(0.0f, remainingSpeedSq / (2.0f * gravity) - 4.0f);
}

void TraceForwardAndFloor(edict_t* bot, float yaw, bool& blocked, bool& safeFloor, float* stairRiseOut = nullptr, float* floorDeltaOut = nullptr) {
    if (stairRiseOut)
        *stairRiseOut = 0.0f;
    if (floorDeltaOut)
        *floorDeltaOut = 0.0f;
    const float radians = yaw * 0.01745329252f;
    const Vector forward(std::cos(radians), std::sin(radians), 0.0f);

    const Vector hullEnd = bot->v.origin + forward * 72.0f;
    TraceResult wall;
    UTIL_TraceHull(bot->v.origin, hullEnd, dont_ignore_monsters, 1, bot, &wall);
    blocked = wall.fStartSolid || wall.flFraction < 0.82f;

    const float safeDrop = MaxSafeFallDrop(bot, bot->v.velocity.z);
    // Start above the expected ground plane so uphill ramps do not begin
    // the floor trace inside the slope.
    const Vector floorStart = bot->v.origin + forward * 64.0f + Vector(0, 0, 64);
    const Vector floorEnd = floorStart - Vector(0, 0, safeDrop + 96.0f);
    TraceResult floor;
    UTIL_TraceLine(floorStart, floorEnd, dont_ignore_monsters, bot, &floor);
    const float floorDelta = bot->v.origin.z - floor.vecEndPos.z;
    if (floorDeltaOut)
        *floorDeltaOut = floorDelta;
    safeFloor = floor.flFraction < 0.98f &&
        floor.vecPlaneNormal[2] > 0.55f &&
        floorDelta >= -80.0f && floorDelta <= safeDrop;

    // A horizontal standing-hull sweep treats stair risers as walls. A
    // forward floor ray can also land on the vertical riser or miss the next
    // tread, so validate the step-up envelope whenever the ordinary floor
    // probe failed, not only when the horizontal sweep reported a wall.
    if ((blocked || !safeFloor) && (bot->v.flags & FL_ONGROUND)) {
        // A walkable ramp can intersect the horizontal hull sweep while still
        // being traversable by GoldSrc movement. Accept a verified upward
        // plane before trying discrete stair steps.
        if (floor.flFraction < 0.98f && floor.vecPlaneNormal[2] > 0.70f &&
            floorDelta < -18.0f && floorDelta >= -112.0f) {
            blocked = false;
            safeFloor = true;
        }

        // Probe the normal GoldSrc 18-unit step height. Try two short forward
        // distances so the ray is less likely to hit a riser's vertical face.
        static const float stepDistances[] = {20.0f, 30.0f, 40.0f};
        for (unsigned int si = 0; si < sizeof(stepDistances) / sizeof(stepDistances[0]); ++si) {
            const float stepDistance = stepDistances[si];
            const Vector stepStart = bot->v.origin + Vector(0, 0, 18.0f);
            const Vector stepEnd = stepStart + forward * stepDistance;
            TraceResult stepSweep;
            UTIL_TraceHull(stepStart, stepEnd, dont_ignore_monsters, 1, bot, &stepSweep);
            if (stepSweep.fStartSolid || stepSweep.flFraction < 0.97f)
                continue;

            const Vector stepFloorStart = bot->v.origin + forward * stepDistance +
                Vector(0, 0, 38.0f);
            const Vector stepFloorEnd = bot->v.origin + forward * stepDistance -
                Vector(0, 0, 8.0f);
            TraceResult stepFloor;
            UTIL_TraceLine(stepFloorStart, stepFloorEnd, dont_ignore_monsters, bot, &stepFloor);
            if (stepFloor.fStartSolid || stepFloor.flFraction >= 0.98f ||
                stepFloor.vecPlaneNormal[2] <= 0.65f)
                continue;

            const float stepRise = stepFloor.vecEndPos.z - bot->v.origin.z;
            if (stepRise < -8.0f || stepRise > 18.0f)
                continue;

            blocked = false;
            safeFloor = true;
            if (stairRiseOut)
                *stairRiseOut = std::max(0.0f, stepRise);
            if (floorDeltaOut)
                *floorDeltaOut = -stepRise;
            break;
        }

        // Treat a walkable ramp or a flight of ordinary stairs as one
        // continuous ground route. The horizontal player hull intersects
        // ramp faces and stair risers, so it must not be interpreted as a
        // solid obstacle when the sampled floor profile proves it traversable.
        if (blocked || !safeFloor) {
            static const float sampleDistances[] = {
                16.0f, 32.0f, 48.0f, 64.0f, 80.0f, 96.0f, 112.0f
            };
            static const float lateralOffsets[] = {-12.0f, 0.0f, 12.0f};
            float previousDelta = 0.0f;
            float lastDelta = 0.0f;
            float maxStepRise = 0.0f;
            float totalProfileChange = 0.0f;
            bool profileValid = true;

            for (unsigned int i = 0;
                 i < sizeof(sampleDistances) / sizeof(sampleDistances[0]); ++i) {
                float heights[3] = {};
                int validSamples = 0;
                for (unsigned int lane = 0;
                     lane < sizeof(lateralOffsets) / sizeof(lateralOffsets[0]); ++lane) {
                    const Vector sample = bot->v.origin +
                        forward * sampleDistances[i] +
                        Vector(-forward.y, forward.x, 0.0f) * lateralOffsets[lane];
                    TraceResult sampleFloor;
                    UTIL_TraceLine(sample + Vector(0, 0, 96.0f),
                        sample - Vector(0, 0, 192.0f),
                        dont_ignore_monsters, bot, &sampleFloor);
                    if (sampleFloor.fStartSolid || sampleFloor.flFraction >= 0.98f ||
                        sampleFloor.vecPlaneNormal[2] < 0.55f)
                        continue;
                    heights[validSamples++] = sampleFloor.vecEndPos.z;
                }

                // At least two lanes must find ground, so a narrow ledge or
                // a floor edge beside the bot cannot masquerade as a route.
                if (validSamples < 2) {
                    profileValid = false;
                    break;
                }

                float routeHeight = heights[0];
                if (validSamples == 3) {
                    const float a = heights[0], b = heights[1], c = heights[2];
                    routeHeight = std::max(std::min(a, b),
                        std::min(std::max(a, b), c));
                } else {
                    routeHeight = (heights[0] + heights[1]) * 0.5f;
                }

                const float delta = bot->v.origin.z - routeHeight;
                if (delta < -112.0f || delta > safeDrop) {
                    profileValid = false;
                    break;
                }

                if (i > 0) {
                    const float rise = previousDelta - delta;
                        // 16-unit samples permit a continuous ramp or a normal
                    // GoldSrc step (18 units), but reject walls and cliffs.
                    if (rise > 24.0f || -rise > 24.0f) {
                        profileValid = false;
                        break;
                    }
                    maxStepRise = std::max(maxStepRise, rise);
                } else {
                    totalProfileChange = std::fabs(delta);
                }
                totalProfileChange = std::max(totalProfileChange, std::fabs(delta));
                previousDelta = delta;
                lastDelta = delta;
            }

            if (profileValid && totalProfileChange > 6.0f) {
                blocked = false;
                safeFloor = true;
                if (stairRiseOut)
                    *stairRiseOut = std::max(*stairRiseOut, maxStepRise);
                if (floorDeltaOut)
                    *floorDeltaOut = lastDelta;
            }
        }
    }
}

bool BuildDropLanding(edict_t* bot, float yaw, Vector& landing,
                      float& dropHeight, bool& hullValid, bool& hazardFree,
                      float minimumDrop = 24.0f) {
    hullValid = false;
    hazardFree = false;
    if (!bot)
        return false;
    const float radians = yaw * 0.01745329252f;
    const Vector forward(std::cos(radians), std::sin(radians), 0.0f);
    const Vector edge = bot->v.origin + forward * 72.0f;
    const Vector traceStart = edge + Vector(0, 0, 80.0f);
    TraceResult floor;
    UTIL_TraceLine(traceStart, traceStart - Vector(0, 0, 1200.0f),
        dont_ignore_monsters, bot, &floor);
    if (floor.fStartSolid || floor.flFraction >= 0.995f ||
        floor.vecPlaneNormal[2] < 0.65f)
        return false;
    landing = floor.vecEndPos;
    landing.z -= bot->v.mins.z;
    dropHeight = bot->v.origin.z - landing.z;
    if (dropHeight < minimumDrop)
        return false;

    TraceResult landingHull;
    UTIL_TraceHull(landing + Vector(0, 0, 24.0f),
        landing - Vector(0, 0, 42.0f), dont_ignore_monsters, 1, bot, &landingHull);
    hullValid = !landingHull.fStartSolid && !landingHull.fAllSolid &&
        landingHull.flFraction < 0.995f && landingHull.vecPlaneNormal[2] > 0.65f;
    if (!hullValid)
        return true;

    hazardFree = true;
    CBaseEntity* nearby = nullptr;
    while ((nearby = UTIL_FindEntityInSphere(nearby, landing, 64.0f)) != nullptr) {
        if (nearby->edict() == bot || !nearby->pev)
            continue;
        if ((nearby->IsPlayer() || nearby->Classify() != CLASS_NONE) && nearby->IsFullyAlive()) {
            hazardFree = false;
            break;
        }
    }
    return true;
}

bool ApplyCliffPolicy(BotState& state, float now, float& forwardMove,
                      float& sideMove, unsigned short& buttons, Vector& viewAngles) {
    edict_t* bot = state.entity;
    if (!bot || !(bot->v.flags & FL_ONGROUND) ||
        (std::fabs(forwardMove) < 20.0f && std::fabs(sideMove) < 20.0f))
        return false;
    const float radians = viewAngles.y * 0.01745329252f;
    const float moveX = std::cos(radians) * forwardMove + std::sin(radians) * sideMove;
    const float moveY = std::sin(radians) * forwardMove - std::cos(radians) * sideMove;
    if (moveX * moveX + moveY * moveY < 400.0f)
        return false;
    const float moveYaw = std::atan2(moveY, moveX) * 57.29577951f;
    bool blocked = false, safeFloor = false;
    TraceForwardAndFloor(bot, moveYaw, blocked, safeFloor);
    if (safeFloor)
        return false;

    Vector landing = g_vecZero;
    float dropHeight = 0.0f;
    bool hullValid = false, hazardFree = false;
    const bool lowerGroundVisible = BuildDropLanding(bot, moveYaw, landing,
        dropHeight, hullValid, hazardFree);
    const std::uint32_t mapCrc = CurrentBotMapCrc();
    DropQuery query = {};
    query.mapCrc = mapCrc;
    query.edgeX = bot->v.origin.x + std::cos(moveYaw * 0.01745329252f) * 72.0f;
    query.edgeY = bot->v.origin.y + std::sin(moveYaw * 0.01745329252f) * 72.0f;
    query.edgeZ = bot->v.origin.z;
    query.dirX = std::cos(moveYaw * 0.01745329252f);
    query.dirY = std::sin(moveYaw * 0.01745329252f);
    query.landingX = landing.x; query.landingY = landing.y; query.landingZ = landing.z;
    query.maxEdgeError = 88.0f; query.maxLandingError = 128.0f;
    const DropDecision memory = lowerGroundVisible
        ? g_botDropMemory.Query(query) : DropDecision();

    float gravity = CVAR_GET_FLOAT("sv_gravity");
    if (gravity < 1.0f) gravity = 800.0f;
    gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;
    const float rememberedHeight = memory.found && memory.confidence >= 0.70f
        ? std::max(dropHeight, memory.rememberedDropHeight) : dropHeight;
    const float impactSpeed = lowerGroundVisible
        ? std::sqrt(std::max(0.0f, 2.0f * gravity * rememberedHeight)) : 1000.0f;
    float predictedDamage = std::max(0.0f, (impactSpeed - 580.0f) * 0.01f);
    if (memory.found && memory.outcome != DropOutcome::Unsafe &&
        memory.confidence >= 0.70f)
        predictedDamage = std::max(predictedDamage, memory.rememberedDamage);

    CliffContext context = {};
    context.cliffDetected = true;
    context.stableObservationPoint = (bot->v.flags & FL_ONGROUND) &&
        std::sqrt(bot->v.velocity.x * bot->v.velocity.x +
                  bot->v.velocity.y * bot->v.velocity.y) < 260.0f;
    context.lowerGroundVisible = lowerGroundVisible;
    context.landingHullValidated = hullValid;
    context.landingHazardFree = hazardFree;
    context.geometryMatchesMemory = memory.found;
    context.grounded = (bot->v.flags & FL_ONGROUND) != 0;
    context.enemyThreat = state.enemy && !state.enemy->free &&
        DistanceSquared(bot->v.origin, state.enemy->v.origin) < 460.0f * 460.0f;
    context.damagedRecently = bot->v.health < state.lastHealth - 3.0f;
    context.enoughRunup = std::sqrt(bot->v.velocity.x * bot->v.velocity.x +
        bot->v.velocity.y * bot->v.velocity.y) >= 180.0f;
    context.hasAirControlSkill = state.superMode;
    context.currentHealth = bot->v.health;
    context.predictedDamage = predictedDamage;
    context.horizontalSpeed = std::sqrt(bot->v.velocity.x * bot->v.velocity.x +
        bot->v.velocity.y * bot->v.velocity.y);
    context.requiredKzSpeed = 230.0f;

    const CliffPlan plan = ChooseCliffAction(context, memory);
    if (plan.raiseView)
        viewAngles.x = 0.0f;
    if (plan.releaseCrouch) {
        buttons &= ~IN_DUCK;
    }
    if (plan.abort) {
        // A threat at the edge takes priority over any multi-stage traversal.
        state.pickupTarget = nullptr;
        state.gaussChargeStart = 0.0f;
        state.gaussJumpStage = 0;
        if (state.portalStage)
            ResetPortalAssault(state);
    }
    const float relativeYaw = (moveYaw - viewAngles.y) * 0.01745329252f;
    const float forwardFactor = std::cos(relativeYaw);
    const float sideFactor = -std::sin(relativeYaw);
    switch (plan.action) {
    case CliffAction::Retreat:
        forwardMove = -95.0f * forwardFactor;
        sideMove = -95.0f * sideFactor;
        buttons &= ~(IN_JUMP | IN_DUCK); return true;
    case CliffAction::ApproachCrouched:
        forwardMove = 0.0f; sideMove = 0.0f;
        buttons |= IN_DUCK; viewAngles.x = 28.0f; return true;
    case CliffAction::InspectDownward:
        forwardMove = 0.0f; sideMove = 0.0f;
        buttons |= IN_DUCK; viewAngles.x = 38.0f; return true;
    case CliffAction::WalkDown:
        state.pendingDropTraversal = DropTraversal::WalkOff;
        forwardMove = 58.0f * forwardFactor;
        sideMove = 58.0f * sideFactor;
        buttons &= ~IN_JUMP; return true;
    case CliffAction::ControlledDrop:
        state.pendingDropTraversal = DropTraversal::ControlledDrop;
        forwardMove = 42.0f * forwardFactor;
        sideMove = 42.0f * sideFactor;
        buttons |= IN_DUCK; return true;
    case CliffAction::JumpDown:
        state.pendingDropTraversal = DropTraversal::Jump;
        forwardMove = 120.0f * forwardFactor;
        sideMove = 120.0f * sideFactor;
        buttons |= IN_JUMP; return true;
    case CliffAction::KzChainDown:
        state.pendingDropTraversal = DropTraversal::KzChain;
        forwardMove = BOT_MOVE_SPEED * 0.88f * forwardFactor;
        sideMove = BOT_MOVE_SPEED * 0.88f * sideFactor;
        buttons |= IN_JUMP; return true;
    default:
        (void)now; return false;
    }
}

void RecordBotDrop(BotState& state, CBasePlayer* player, bool survived) {
    if (!state.dropTracking || !state.entity)
        return;
    DropObservation observation = {};
    observation.mapCrc = CurrentBotMapCrc();
    observation.edgeX = static_cast<int>(state.dropEdgeOrigin.x);
    observation.edgeY = static_cast<int>(state.dropEdgeOrigin.y);
    observation.edgeZ = static_cast<int>(state.dropEdgeOrigin.z);
    observation.dirX = static_cast<int>(state.dropDirection.x * 1000.0f);
    observation.dirY = static_cast<int>(state.dropDirection.y * 1000.0f);
    observation.landingX = static_cast<int>(state.entity->v.origin.x);
    observation.landingY = static_cast<int>(state.entity->v.origin.y);
    observation.landingZ = static_cast<int>(state.entity->v.origin.z);
    observation.dropHeight = std::max(0.0f, state.dropEdgeOrigin.z - state.entity->v.origin.z);
    observation.predictedDamage = state.dropPredictedDamage;
    observation.actualDamage = player
        ? std::max(0.0f, state.dropStartHealth - player->pev->health)
        : state.dropStartHealth;
    observation.confidence = survived ? 0.95f : 0.90f;
    observation.outcome = !survived ? DropOutcome::Unsafe :
        (observation.actualDamage > 30.0f ? DropOutcome::Cautious : DropOutcome::Safe);
    observation.traversal = state.pendingDropTraversal;
    state.pendingDropTraversal = DropTraversal::WalkOff;
    observation.successfullyTraversed = survived;
    observation.validationStamp = static_cast<std::uint32_t>(gpGlobals->time * 1000.0f);
    g_botDropMemory.Record(observation);
    state.dropTracking = false;
    state.dropMisjudged = false;
}

bool ApplyPanicFall(BotState& state, CBasePlayer* player, float now,
                    float& forwardMove, float& sideMove,
                    unsigned short& buttons, Vector& viewAngles) {
    edict_t* bot = state.entity;
    if (!bot || !player || !state.dropTracking || (bot->v.flags & FL_ONGROUND))
        return false;
    TraceResult below;
    const Vector start = bot->v.origin + Vector(0, 0, 24.0f);
    UTIL_TraceLine(start, start - Vector(0, 0, 1200.0f),
        dont_ignore_monsters, bot, &below);
    PanicFallContext context = {};
    context.enabled = CVAR_GET_FLOAT("gm_bot_panic_fall") != 0.0f;
    context.botAlive = player->IsFullyAlive();
    context.falling = bot->v.velocity.z < -100.0f;
    context.lowerGroundVisible = !below.fStartSolid && below.flFraction < 0.995f;
    context.dropWasMisjudged = state.dropMisjudged;
    context.fallDistance = std::max(0.0f, state.dropEdgeOrigin.z - bot->v.origin.z);
    context.predictedDamage = state.dropPredictedDamage;
    context.currentHealth = bot->v.health;
    context.fallSpeed = -bot->v.velocity.z;
    context.panicChance = CVAR_GET_FLOAT("gm_bot_panic_chance");
    context.language = CurrentBotLanguage();
    context.alreadyReacted = state.panicReacted;
    context.cooldownReady = now >= state.panicCooldownUntil;
    const PanicFallPlan plan = ChoosePanicFallAction(context,
        static_cast<unsigned int>(g_engfuncs.pfnRandomLong(1, 0x7fffffff)));
    if (plan.stopPanicInput) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        buttons &= ~(IN_JUMP | IN_DUCK);
        return true;
    }
    if (plan.action != PanicFallAction::PanicSpinAndAirSteer)
        return false;
    state.panicReacted = true;
    state.panicCooldownUntil = now + 12.0f;
    if (plan.rotateView) {
        viewAngles.y = NormalizeAngle(viewAngles.y +
            g_engfuncs.pfnRandomFloat(85.0f, 175.0f) *
            (g_engfuncs.pfnRandomLong(0, 1) ? 1.0f : -1.0f));
        viewAngles.x = ClampFloat(viewAngles.x +
            g_engfuncs.pfnRandomFloat(-20.0f, 20.0f), -60.0f, 60.0f);
    }
    if (plan.applyAirSteer) {
        sideMove = (g_engfuncs.pfnRandomLong(0, 1) ? 1.0f : -1.0f) * 145.0f;
        forwardMove = std::max(forwardMove, 35.0f);
    }
    if (plan.attemptJumpInput) buttons |= IN_JUMP;
    return true;
}

bool CanJumpCrouchObstacle(edict_t* bot, float yaw) {
    if (!bot || !(bot->v.flags & FL_ONGROUND))
        return false;

    float gravity = CVAR_GET_FLOAT("sv_gravity");
    if (gravity < 1.0f) gravity = 800.0f;
    gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;
    // GoldSrc standing jump impulse is approximately 270 units/s.
    // Keep a small margin for air-control and collision tolerances.
    const float jumpHeight = std::max(0.0f, (270.0f * 270.0f) / (2.0f * gravity) - 3.0f);
    if (jumpHeight < 24.0f) return false;

    const float radians = yaw * 0.01745329252f;
    const Vector forward(std::cos(radians), std::sin(radians), 0.0f);
    bool lowBlocked = false;
    static const float probeDistances[] = {32.0f, 48.0f, 64.0f, 80.0f};
    for (unsigned int i = 0; i < sizeof(probeDistances) / sizeof(probeDistances[0]); ++i) {
        const Vector lowStart = bot->v.origin + Vector(0, 0, 18.0f);
        TraceResult lowTrace;
        UTIL_TraceLine(lowStart, lowStart + forward * probeDistances[i],
                       dont_ignore_monsters, bot, &lowTrace);
        if (lowTrace.fStartSolid || lowTrace.flFraction < 0.97f) {
            lowBlocked = true;
            break;
        }
    }
    if (!lowBlocked) return false;

    // During a duck-jump the player hull is about 36 units high. Test the
    // centre of that crouched hull at the apex to ensure the obstacle can
    // actually be cleared without hitting a ceiling or wall.
    const float crouchedClearance = jumpHeight + 18.0f;
    TraceResult upperTrace;
    const Vector upperStart = bot->v.origin + Vector(0, 0, crouchedClearance);
    UTIL_TraceLine(upperStart, upperStart + forward * 88.0f,
                   dont_ignore_monsters, bot, &upperTrace);
    if (upperTrace.fStartSolid || upperTrace.flFraction < 0.97f)
        return false;

    // Require a walkable landing surface within the jump's vertical reach.
    const Vector landingStart = bot->v.origin + forward * 96.0f +
        Vector(0, 0, jumpHeight + 48.0f);
    const Vector landingEnd = landingStart - Vector(0, 0, jumpHeight + 96.0f);
    TraceResult landingTrace;
    UTIL_TraceLine(landingStart, landingEnd, dont_ignore_monsters, bot, &landingTrace);
    if (landingTrace.fStartSolid || landingTrace.flFraction >= 0.98f ||
        landingTrace.vecPlaneNormal[2] < 0.65f)
        return false;
    const float landingRise = landingTrace.vecEndPos.z - bot->v.origin.z;
    return landingRise <= jumpHeight + 8.0f &&
        landingRise >= -MaxSafeFallDrop(bot, bot->v.velocity.z);
}
bool CanVaultRail(edict_t* bot, float yaw) {
    if (!bot || !(bot->v.flags & FL_ONGROUND))
        return false;

    const float radians = yaw * 0.01745329252f;
    const Vector forward(std::cos(radians), std::sin(radians), 0.0f);

    // A railing blocks the waist/chest probe, while the space above it is
    // open. Keep the height band narrow so full walls are not treated as rails.
    const Vector railStart = bot->v.origin + Vector(0, 0, 20);
    const Vector railEnd = bot->v.origin + forward * 64.0f + Vector(0, 0, 20);
    TraceResult railTrace;
    UTIL_TraceLine(railStart, railEnd, dont_ignore_monsters, bot, &railTrace);
    if (railTrace.flFraction >= 0.97f)
        return false;

    const Vector upperStart = bot->v.origin + Vector(0, 0, 52);
    const Vector upperEnd = upperStart + forward * 64.0f;
    TraceResult upperTrace;
    UTIL_TraceLine(upperStart, upperEnd, dont_ignore_monsters, bot, &upperTrace);
    if (upperTrace.fStartSolid || upperTrace.flFraction < 0.97f)
        return false;

    // Require headroom for the jump and a walkable landing surface beyond it.
    const Vector headStart = bot->v.origin + Vector(0, 0, 54);
    const Vector headEnd = bot->v.origin + Vector(0, 0, 116);
    TraceResult headTrace;
    UTIL_TraceLine(headStart, headEnd, dont_ignore_monsters, bot, &headTrace);
    if (headTrace.fStartSolid || headTrace.flFraction < 0.98f)
        return false;

    const Vector landingStart = bot->v.origin + forward * 104.0f + Vector(0, 0, 48);
    const Vector landingEnd = landingStart - Vector(0, 0, 88);
    TraceResult landingTrace;
    UTIL_TraceLine(landingStart, landingEnd, dont_ignore_monsters, bot, &landingTrace);
    return landingTrace.flFraction < 0.98f &&
        landingTrace.vecPlaneNormal[2] > 0.65f;
}

bool CanKZJump(edict_t* bot, float yaw) {
    if (!bot || !(bot->v.flags & FL_ONGROUND))
        return false;

    const float radians = yaw * 0.01745329252f;
    const Vector forward(std::cos(radians), std::sin(radians), 0.0f);

    // Probe several obstacle heights rather than recognizing only one
    // railing profile. This covers boxes, low walls, raised trim and similar
    // geometry as long as a normal jump can clear it.
    static const float obstacleHeights[] = {12.0f, 20.0f, 28.0f, 36.0f, 44.0f, 52.0f, 60.0f};
    bool jumpPathClear = false;
    for (unsigned int i = 0; i < sizeof(obstacleHeights) / sizeof(obstacleHeights[0]); ++i) {
        const float lowHeight = obstacleHeights[i];
        const float highHeight = lowHeight + 34.0f;
        const Vector lowStart = bot->v.origin + Vector(0, 0, lowHeight);
        const Vector highStart = bot->v.origin + Vector(0, 0, highHeight);
        TraceResult lowTrace, highTrace;
        UTIL_TraceLine(lowStart, lowStart + forward * 86.0f,
                       dont_ignore_monsters, bot, &lowTrace);
        UTIL_TraceLine(highStart, highStart + forward * 86.0f,
                       dont_ignore_monsters, bot, &highTrace);
        if (lowTrace.flFraction < 0.97f && !lowTrace.fStartSolid &&
            highTrace.flFraction >= 0.97f && !highTrace.fStartSolid) {
            jumpPathClear = true;
            break;
        }
    }
    if (!jumpPathClear)
        return false;

    // Check jump headroom and a safe landing beyond the obstacle.
    TraceResult headroomTrace, landingTrace;
    const Vector headroomStart = bot->v.origin + Vector(0, 0, 58);
    const Vector headroomEnd = bot->v.origin + Vector(0, 0, 142);
    UTIL_TraceLine(headroomStart, headroomEnd, dont_ignore_monsters, bot, &headroomTrace);
    if (headroomTrace.fStartSolid || headroomTrace.flFraction < 0.98f)
        return false;

    const Vector landingStart = bot->v.origin + forward * 150.0f + Vector(0, 0, 76);
    const Vector landingEnd = landingStart - Vector(0, 0, 240);
    UTIL_TraceLine(landingStart, landingEnd, dont_ignore_monsters, bot, &landingTrace);
    if (landingTrace.flFraction >= 0.98f || landingTrace.vecPlaneNormal[2] < 0.65f)
        return false;

    const float landingDelta = bot->v.origin.z - landingTrace.vecEndPos.z;
    return landingDelta >= -48.0f &&
        landingDelta <= MaxSafeFallDrop(bot, bot->v.velocity.z);
}

bool PredictSafeLanding(edict_t* bot, float horizon, Vector& landing) {
    if (!bot || horizon <= 0.0f)
        return false;

    float gravity = CVAR_GET_FLOAT("sv_gravity");
    if (gravity < 1.0f)
        gravity = 800.0f;
    gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;

    Vector predicted = bot->v.origin + bot->v.velocity * horizon;
    predicted.z -= 0.5f * gravity * horizon * horizon;

    TraceResult pathTrace;
    UTIL_TraceHull(bot->v.origin, predicted, dont_ignore_monsters, 1, bot, &pathTrace);
    if (pathTrace.fStartSolid || pathTrace.fAllSolid)
        return false;
    if (pathTrace.flFraction < 0.995f && pathTrace.vecPlaneNormal[2] > 0.65f) {
        const float drop = bot->v.origin.z - pathTrace.vecEndPos.z;
        if (drop > MaxSafeFallDrop(bot, bot->v.velocity.z))
            return false;
        landing = pathTrace.vecEndPos;
        return true;
    }

    const Vector floorStart = predicted + Vector(0, 0, 36);
    const Vector floorEnd = predicted - Vector(0, 0, 220);
    TraceResult floorTrace;
    UTIL_TraceLine(floorStart, floorEnd, dont_ignore_monsters, bot, &floorTrace);
    if (floorTrace.flFraction >= 0.98f || floorTrace.vecPlaneNormal[2] < 0.65f)
        return false;

    const float drop = bot->v.origin.z - floorTrace.vecEndPos.z;
    if (drop > MaxSafeFallDrop(bot, bot->v.velocity.z) || drop < -128.0f)
        return false;
    landing = floorTrace.vecEndPos;
    return true;
}

void ApplyKZAirControl(BotState& state, float now, float& forwardMove,
                       float& sideMove, const Vector& viewAngles) {
    edict_t* bot = state.entity;
    const float speed = std::sqrt(bot->v.velocity.x * bot->v.velocity.x +
                                  bot->v.velocity.y * bot->v.velocity.y);
    if (speed < 25.0f) {
        forwardMove = BOT_MOVE_SPEED;
        sideMove = 0.0f;
        return;
    }

    Vector landing;
    const bool safeLanding = PredictSafeLanding(bot, 0.42f, landing);
    if (now >= state.nextKZStrafe) {
        state.strafeSign = -state.strafeSign;
        state.nextKZStrafe = now + g_engfuncs.pfnRandomFloat(0.16f, 0.28f);
    }

    const float velocityYaw = std::atan2(bot->v.velocity.y, bot->v.velocity.x) * 57.2957795f;
    const float speedRatio = ClampFloat(BOT_MOVE_SPEED / speed, 0.05f, 0.98f);
    const float optimalStrafeAngle = ClampFloat(
        std::acos(speedRatio) * 57.2957795f, 18.0f, 72.0f);
    const float desiredWishYaw = velocityYaw +
        state.strafeSign * (safeLanding ? optimalStrafeAngle : 90.0f);
    const float relativeYaw = NormalizeAngle(desiredWishYaw - viewAngles.y) * 0.01745329252f;
    forwardMove = std::cos(relativeYaw) * BOT_MOVE_SPEED;
    sideMove = std::sin(relativeYaw) * BOT_MOVE_SPEED;

    // If the ballistic probe finds no safe landing, bias the air input toward
    // braking instead of continuing to accelerate toward an unverified drop.
    if (!safeLanding) {
        forwardMove *= -0.35f;
        sideMove *= 0.35f;
    }
}

// Lightweight 180-degree forward fan used when the current route is blocked.
// It samples world geometry before the Bot commits to a turn, rather than
// waiting for the player hull to touch the obstacle. This is intentionally a
// local sensor, not a persistent waypoint system.
struct BotForwardFanSample {
    float yaw;
    float distance;
    float upwardDistance;
    float downwardDistance;
    float doorwayHint;
    // Estimated lateral clearance of the continuous opening around this ray.
    // This is a ranking hint only; the player-hull trace remains authoritative.
    float openingWidth;
};

const int BOT_FORWARD_FAN_SAMPLES = 37; // -90..+90 degrees, 5-degree spacing
const float BOT_FORWARD_FAN_RANGE = 512.0f;

void ScanBotForwardFan(edict_t* bot, float forwardYaw,
    BotForwardFanSample samples[BOT_FORWARD_FAN_SAMPLES], bool reducedCost = false) {
    if (!bot)
        return;

    const Vector eyeStart = bot->v.origin + Vector(0.0f, 0.0f, 36.0f);
    // Infection matches many FakeClients against one another. Keep the same
    // 180-degree navigation coverage but sample every third bearing and
    // interpolate the gaps, cutting expensive geometry traces by two thirds.
    const int sampleStride = reducedCost ? 3 : 1;
    for (int i = 0; i < BOT_FORWARD_FAN_SAMPLES; i += sampleStride) {
        const float offset = -90.0f + static_cast<float>(i) * 5.0f;
        const float yaw = NormalizeAngle(forwardYaw + offset);
        const float radians = yaw * 0.01745329252f;
        const Vector direction(std::cos(radians), std::sin(radians), 0.0f);
        TraceResult trace;
        UTIL_TraceLine(eyeStart,
            eyeStart + direction * BOT_FORWARD_FAN_RANGE,
            dont_ignore_monsters, bot, &trace);

        samples[i].yaw = yaw;
        samples[i].distance = (trace.fStartSolid || trace.flFraction <= 0.0f)
            ? 0.0f : BOT_FORWARD_FAN_RANGE * trace.flFraction;

        // Add vertical coverage to every horizontal bearing. The modest
        // +/-20 degree pitch catches overhead geometry and descending/
        // ascending surfaces without turning the sensor into a near-floor
        // ray that immediately terminates at the Bot's own ground.
        const float pitchRadians = 20.0f * 0.01745329252f;
        const Vector upwardDirection(
            direction.x * std::cos(pitchRadians),
            direction.y * std::cos(pitchRadians),
            std::sin(pitchRadians));
        const Vector downwardDirection(
            direction.x * std::cos(pitchRadians),
            direction.y * std::cos(pitchRadians),
            -std::sin(pitchRadians));
        TraceResult upwardTrace;
        TraceResult downwardTrace;
        UTIL_TraceLine(eyeStart,
            eyeStart + upwardDirection * BOT_FORWARD_FAN_RANGE,
            dont_ignore_monsters, bot, &upwardTrace);
        UTIL_TraceLine(eyeStart,
            eyeStart + downwardDirection * BOT_FORWARD_FAN_RANGE,
            dont_ignore_monsters, bot, &downwardTrace);
        samples[i].upwardDistance =
            (upwardTrace.fStartSolid || upwardTrace.flFraction <= 0.0f)
            ? 0.0f : BOT_FORWARD_FAN_RANGE * upwardTrace.flFraction;
        samples[i].downwardDistance =
            (downwardTrace.fStartSolid || downwardTrace.flFraction <= 0.0f)
            ? 0.0f : BOT_FORWARD_FAN_RANGE * downwardTrace.flFraction;
        samples[i].doorwayHint = 0.0f;
        samples[i].openingWidth = 0.0f;
    }

    if (sampleStride > 1)
    {
        for (int i = 1; i < BOT_FORWARD_FAN_SAMPLES - 1; ++i)
        {
            if (i % sampleStride == 0)
                continue;
            const int lower = (i / sampleStride) * sampleStride;
            const int upper = std::min(lower + sampleStride, BOT_FORWARD_FAN_SAMPLES - 1);
            const float fraction = static_cast<float>(i - lower) /
                static_cast<float>(upper - lower);
            samples[i].yaw = samples[lower].yaw +
                (samples[upper].yaw - samples[lower].yaw) * fraction;
            samples[i].distance = samples[lower].distance +
                (samples[upper].distance - samples[lower].distance) * fraction;
            samples[i].upwardDistance = samples[lower].upwardDistance +
                (samples[upper].upwardDistance - samples[lower].upwardDistance) * fraction;
            samples[i].downwardDistance = samples[lower].downwardDistance +
                (samples[upper].downwardDistance - samples[lower].downwardDistance) * fraction;
            samples[i].doorwayHint = 0.0f;
            samples[i].openingWidth = 0.0f;
        }
    }

    // A long central sightline bordered by shorter side sightlines is a
    // doorway-like opening between solid map geometry. Estimate its usable
    // angular width as well: a single long ray may be a crack, not a passage.
    // This remains a heuristic; full player-hull validation is authoritative.
    for (int i = 0; i < BOT_FORWARD_FAN_SAMPLES; ++i) {
        const float probeDistance = std::min(samples[i].distance, 256.0f);
        if (probeDistance < 96.0f)
            continue;

        int left = i;
        int right = i;
        while (left > 0 &&
               samples[left - 1].distance >= probeDistance - 24.0f)
            --left;
        while (right + 1 < BOT_FORWARD_FAN_SAMPLES &&
               samples[right + 1].distance >= probeDistance - 24.0f)
            ++right;

        const float halfAngle =
            static_cast<float>(right - left) * 2.5f * 0.01745329252f;
        samples[i].openingWidth =
            2.0f * probeDistance * std::sin(halfAngle);

        if (i >= 2 && i < BOT_FORWARD_FAN_SAMPLES - 2) {
            const float sideDistance = std::max(
                samples[i - 2].distance, samples[i + 2].distance);
            const float openingDepth = samples[i].distance - sideDistance;
            if (samples[i].distance >= 192.0f && openingDepth >= 72.0f)
                samples[i].doorwayHint = std::min(openingDepth, 192.0f);
        }
    }
}

// Select a persistent ground destination from the existing forward fan.
// Horizontal fan rays identify open corridors; a separate downward trace
// supplies the actual walkable floor point, and a player-hull sweep verifies
// that the candidate can be reached without crossing solid geometry.
bool SelectForwardNavigationGoal(edict_t* bot, float forwardYaw,
    const BotForwardFanSample samples[BOT_FORWARD_FAN_SAMPLES],
    Vector& selectedGoal) {
    if (!bot || !(bot->v.flags & FL_ONGROUND))
        return false;

    const float safeDrop = MaxSafeFallDrop(bot, bot->v.velocity.z);
    const float yawRadians = forwardYaw * 0.01745329252f;
    const Vector forward(std::cos(yawRadians), std::sin(yawRadians), 0.0f);
    float bestScore = -1.0e30f;
    bool found = false;

    // 15-degree spacing keeps the number of floor and hull traces bounded.
    for (int sampleIndex = 0; sampleIndex < BOT_FORWARD_FAN_SAMPLES;
         sampleIndex += 3) {
        const BotForwardFanSample& sample = samples[sampleIndex];
        const float offset = -90.0f + static_cast<float>(sampleIndex) * 5.0f;

        // The eye-level ray often terminates on a stair riser or ramp face.
        // Do not discard that bearing immediately: ask the ground-profile
        // solver whether the obstruction is actually a walkable ascent.
        bool terrainBlocked = false;
        bool terrainFloorSafe = false;
        TraceForwardAndFloor(bot, sample.yaw,
            terrainBlocked, terrainFloorSafe);
        const bool walkableAscent = !terrainBlocked && terrainFloorSafe;
        const float visibleDistance = sample.distance - 56.0f;
        const float maxDistance = std::min(
            std::max(visibleDistance, walkableAscent ? 304.0f : 0.0f),
            416.0f);
        if (maxDistance < 144.0f)
            continue;

        const float radians = sample.yaw * 0.01745329252f;
        const Vector direction(std::cos(radians), std::sin(radians), 0.0f);
        const float candidateDistances[] = {
            std::min(maxDistance, 192.0f),
            std::min(maxDistance, 304.0f),
            maxDistance
        };

        for (int distanceIndex = 0; distanceIndex < 3; ++distanceIndex) {
            const float distance = candidateDistances[distanceIndex];
            if (distance < 128.0f ||
                (distanceIndex > 0 &&
                 distance <= candidateDistances[distanceIndex - 1] + 24.0f))
                continue;

            const Vector probeXY = bot->v.origin + direction * distance;
            const Vector floorStart = probeXY + Vector(0.0f, 0.0f, 96.0f);
            TraceResult floor;
            UTIL_TraceLine(floorStart,
                floorStart - Vector(0.0f, 0.0f, safeDrop + 224.0f),
                dont_ignore_monsters, bot, &floor);
            if (floor.fStartSolid || floor.fAllSolid ||
                floor.flFraction >= 0.995f || floor.vecPlaneNormal[2] < 0.65f)
                continue;

            Vector goal = floor.vecEndPos;
            goal.z -= bot->v.mins.z;
            const float floorDelta = bot->v.origin.z - goal.z;
            if (floorDelta < -112.0f || floorDelta > safeDrop)
                continue;

            // First try the ordinary full-hull route. On stairs and ramps,
            // a level sweep collides with the riser even though GoldSrc's
            // step movement can climb it. In that case verify a raised hull
            // corridor and require the ground-profile test to confirm a
            // continuous, walkable ascent in this direction.
            TraceResult route;
            UTIL_TraceHull(bot->v.origin, goal,
                dont_ignore_monsters, 1, bot, &route);
            bool routeValid = !route.fStartSolid && !route.fAllSolid &&
                route.flFraction >= 0.94f;
            if (!routeValid && walkableAscent) {
                const Vector raisedStart = bot->v.origin + Vector(0, 0, 18.0f);
                const Vector raisedGoal = goal + Vector(0, 0, 18.0f);
                TraceResult raisedRoute;
                UTIL_TraceHull(raisedStart, raisedGoal,
                    dont_ignore_monsters, 1, bot, &raisedRoute);
                routeValid = !raisedRoute.fStartSolid &&
                    !raisedRoute.fAllSolid && raisedRoute.flFraction >= 0.94f;
            }
            if (!routeValid)
                continue;

            const float forwardBias = direction.x * forward.x +
                direction.y * forward.y;
            // Prefer openings wide enough for the player hull. Narrow
            // cracks remain candidates only when the later hull sweep proves
            // that the route is actually traversable.
            const float widthScore = ClampFloat(
                (sample.openingWidth - 32.0f) * 0.30f, -24.0f, 36.0f);
            const float score = distance * 0.30f +
                forwardBias * 92.0f -
                std::fabs(offset) * 0.42f +
                sample.doorwayHint * 0.18f +
                widthScore +
                g_engfuncs.pfnRandomFloat(0.0f, 5.0f);
            if (!found || score > bestScore) {
                found = true;
                bestScore = score;
                selectedGoal = goal;
            }
        }
    }
    return found;
}

bool FindSafeHeading(edict_t* bot, float currentYaw, float& resultYaw) {
    if (!bot)
        return false;

    // Preserve the existing single-player Bot navigation behavior exactly.
    if (GetBotRuntimeMode() == BotRuntimeMode::SinglePlayer) {
        static const float offsets[] = {
            45.0f, -45.0f, 90.0f, -90.0f, 135.0f, -135.0f, 180.0f
        };
        float bestScore = -1.0f;
        bool found = false;
        for (unsigned int i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
            const float candidateYaw = NormalizeAngle(currentYaw + offsets[i]);
            bool blocked = false;
            bool safeFloor = false;
            TraceForwardAndFloor(bot, candidateYaw, blocked, safeFloor);
            if (blocked || !safeFloor)
                continue;
            const float score = 100.0f - std::fabs(offsets[i]) +
                g_engfuncs.pfnRandomFloat(0.0f, 8.0f);
            if (!found || score > bestScore) {
                found = true;
                bestScore = score;
                resultYaw = candidateYaw;
            }
        }
        return found;
    }

    BotForwardFanSample samples[BOT_FORWARD_FAN_SAMPLES] = {};
    ScanBotForwardFan(bot, currentYaw, samples, GunmodZombie_IsActive());

    // A clear first step is not enough: corner traps usually have a short
    // opening followed by a wall. Score each candidate through three
    // consecutive player-hull segments and reject paths that end in a pocket.
    const float safeDrop = MaxSafeFallDrop(bot, bot->v.velocity.z);
    const Vector directionBase(bot->v.origin.x, bot->v.origin.y, bot->v.origin.z);
    float bestScore = -1.0e30f;
    bool found = false;

    const int routeSampleStride = GunmodZombie_IsActive() ? 3 : 1;
    for (int i = 0; i < BOT_FORWARD_FAN_SAMPLES; i += routeSampleStride) {
        if (samples[i].distance < 72.0f)
            continue;

        const float offset = -90.0f + static_cast<float>(i) * 5.0f;
        const float radians = samples[i].yaw * 0.01745329252f;
        const Vector direction(std::cos(radians), std::sin(radians), 0.0f);
        Vector segmentStart = directionBase;
        float routeDepth = 0.0f;
        float clearanceScore = 0.0f;
        bool routeValid = true;

        for (int leg = 0; leg < 3; ++leg) {
            const Vector segmentEnd = segmentStart + direction * 96.0f;
            TraceResult hull;
            UTIL_TraceHull(segmentStart, segmentEnd,
                ignore_monsters, 1, bot, &hull);
            if (hull.fStartSolid || hull.fAllSolid || hull.flFraction < 0.84f) {
                routeValid = false;
                break;
            }

            TraceResult floor;
            UTIL_TraceLine(segmentEnd + Vector(0, 0, 64),
                segmentEnd - Vector(0, 0, safeDrop + 96.0f),
                dont_ignore_monsters, bot, &floor);
            if (floor.fStartSolid || floor.flFraction >= 0.98f ||
                floor.vecPlaneNormal[2] <= 0.55f) {
                routeValid = false;
                break;
            }

            const float floorDelta = segmentEnd.z - floor.vecEndPos.z;
            if (floorDelta < -80.0f || floorDelta > safeDrop) {
                routeValid = false;
                break;
            }

            // Follow the sampled floor height for the next look-ahead leg.
            segmentStart = Vector(segmentEnd.x, segmentEnd.y, floor.vecEndPos.z);
            routeDepth += 96.0f;
            clearanceScore += hull.flFraction * 12.0f;
        }

        if (!routeValid)
            continue;

        const float widthScore = ClampFloat(
            (samples[i].openingWidth - 32.0f) * 0.22f, -18.0f, 28.0f);
        const float score = routeDepth * 0.72f +
            samples[i].distance * 0.12f +
            samples[i].doorwayHint * 0.30f +
            widthScore + clearanceScore -
            std::fabs(offset) * 0.48f +
            g_engfuncs.pfnRandomFloat(0.0f, 2.0f);
        if (!found || score > bestScore) {
            found = true;
            bestScore = score;
            resultYaw = samples[i].yaw;
        }
    }
    return found;
}
void UpdateWander(BotState& state, float now, float& forwardMove, float& sideMove, unsigned short& buttons) {
    edict_t* bot = state.entity;

    // Persistent goal navigation is for multiplayer free roaming only.
    // Combat, Co-op leader following, objective movement and single-player
    // NPC behavior use their existing dedicated controllers.
    if (GetBotRuntimeMode() != BotRuntimeMode::SinglePlayer) {
        const float goalDistance = state.navigationGoalValid
            ? std::sqrt(DistanceSquared(bot->v.origin, state.navigationGoal))
            : 0.0f;
        if (state.navigationGoalValid) {
            const float moved = std::sqrt(DistanceSquared(
                bot->v.origin, state.navigationGoalLastOrigin));
            if (moved >= 20.0f) {
                state.navigationGoalLastOrigin = bot->v.origin;
                state.navigationGoalLastProgress = now;
            }

            bool goalBlocked = false;
            bool goalFloorSafe = false;
            const Vector toGoal = state.navigationGoal - bot->v.origin;
            const float horizontalGoalDistance =
                std::sqrt(toGoal.x * toGoal.x + toGoal.y * toGoal.y);
            const float goalYaw = horizontalGoalDistance > 1.0f
                ? std::atan2(toGoal.y, toGoal.x) * 57.29577951f
                : state.yaw;
            TraceForwardAndFloor(bot, goalYaw, goalBlocked, goalFloorSafe);

            if (goalDistance < 76.0f ||
                now >= state.navigationGoalUntil ||
                now - state.navigationGoalLastProgress > 1.65f ||
                (goalBlocked || !goalFloorSafe)) {
                state.navigationGoalValid = false;
            } else {
                const float yawError = NormalizeAngle(goalYaw - state.yaw);
                state.yaw = NormalizeAngle(state.yaw +
                    ClampFloat(yawError, -22.0f, 22.0f));
                if (std::fabs(yawError) > 65.0f) {
                    forwardMove = 0.0f;
                    sideMove = 0.0f;
                } else {
                    forwardMove = BOT_MOVE_SPEED * 0.72f;
                    sideMove = 0.0f;
                }
                (void)buttons;
                return;
            }
        }
    }

    // Proactively inspect the forward 180-degree sector at a throttled rate.
    // The center ray reaches 512 units, so route selection can begin well
    // before the 72-unit player-hull obstacle check would report contact.
    if (GetBotRuntimeMode() != BotRuntimeMode::SinglePlayer &&
        now >= state.nextForwardFanScan) {
        const bool infectionMode = GunmodZombie_IsActive();
        state.nextForwardFanScan = now + (infectionMode ? 1.25f : 0.25f);
        BotForwardFanSample samples[BOT_FORWARD_FAN_SAMPLES] = {};
        ScanBotForwardFan(bot, state.yaw, samples, infectionMode);

        // Choose and lock a ground destination instead of changing the
        // movement heading every Bot think. Replanning happens only after
        // arrival, obstruction or a measured lack of progress.
        Vector newGoal = g_vecZero;
        if (SelectForwardNavigationGoal(bot, state.yaw, samples, newGoal)) {
            state.navigationGoal = newGoal;
            state.navigationGoalValid = true;
            state.navigationGoalUntil = now + 8.0f;
            state.navigationGoalLastProgress = now;
            state.navigationGoalLastOrigin = bot->v.origin;

            // Begin following the newly selected destination immediately;
            // do not fall through to the old random-heading timer this frame.
            const Vector route = state.navigationGoal - bot->v.origin;
            const float routeYaw = std::atan2(route.y, route.x) * 57.29577951f;
            const float yawError = NormalizeAngle(routeYaw - state.yaw);
            state.yaw = NormalizeAngle(state.yaw +
                ClampFloat(yawError, -22.0f, 22.0f));
            forwardMove = std::fabs(yawError) > 65.0f
                ? 0.0f : BOT_MOVE_SPEED * 0.72f;
            sideMove = 0.0f;
            (void)buttons;
            return;
        }

        const BotForwardFanSample& forwardSample =
            samples[BOT_FORWARD_FAN_SAMPLES / 2];
        if (!state.navigationGoalValid && forwardSample.distance < 240.0f) {
            float earlyEscapeYaw = state.yaw;
            if (FindSafeHeading(bot, state.yaw, earlyEscapeYaw)) {
                state.yaw = earlyEscapeYaw;
                state.nextWander = now + 0.6f;
                forwardMove = BOT_MOVE_SPEED * 0.48f;
                sideMove = 0.0f;
                return;
            }
        }
    }

    if (now >= state.nextWander) {
        state.navigationGoalValid = false;
        state.yaw = NormalizeAngle(state.yaw + g_engfuncs.pfnRandomFloat(-105.0f, 105.0f));
        state.nextWander = now + g_engfuncs.pfnRandomFloat(1.5f, 4.5f);
    }

    bool blocked = false;
    bool safeFloor = false;
    TraceForwardAndFloor(bot, state.yaw, blocked, safeFloor);
    if (blocked || !safeFloor) {
        float escapeYaw = state.yaw;
        if (FindSafeHeading(bot, state.yaw, escapeYaw)) {
            state.yaw = escapeYaw;
            state.nextWander = now + g_engfuncs.pfnRandomFloat(1.0f, 1.8f);
            forwardMove = BOT_MOVE_SPEED * 0.48f;
            sideMove = 0.0f;
        } else {
            // No locally safe heading: stop, reverse course, and retry later.
            state.yaw = NormalizeAngle(state.yaw + g_engfuncs.pfnRandomFloat(150.0f, 210.0f));
            state.nextWander = now + g_engfuncs.pfnRandomFloat(0.8f, 1.4f);
            forwardMove = 0.0f;
            sideMove = 0.0f;
        }
        return;
    }

    forwardMove = BOT_MOVE_SPEED * 0.72f;
    if (now >= state.nextStrafe) {
        state.strafeSign = -state.strafeSign;
        state.nextStrafe = now + g_engfuncs.pfnRandomFloat(1.0f, 2.8f);
    }
    sideMove = state.strafeSign * 25.0f;

    // Never jump blindly during exploration. A jump is issued only when a
    // later movement planner has verified both obstacle clearance and landing.
    (void)buttons;
}


bool IsCoopTransitionTarget(edict_t* entity) {
    if (!entity || entity->free || !entity->pvPrivateData || !entity->v.classname)
        return false;
    return std::strcmp(STRING(entity->v.classname), "trigger_changelevel") == 0;
}

edict_t* FindCoopTransitionTarget(BotState& state) {
    if (!gpGlobals || !state.entity || !IsCoopModeActive())
        return nullptr;

    float bestScore = 1.0e30f;
    edict_t* best = nullptr;
    for (int i = 1; i <= gpGlobals->maxClients; ++i) {
        edict_t* humanEdict = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!humanEdict || humanEdict == state.entity || humanEdict->free ||
            !humanEdict->pvPrivateData || (humanEdict->v.flags & FL_FAKECLIENT))
            continue;
        CBasePlayer* human = (CBasePlayer*)CBasePlayer::Instance(&humanEdict->v);
        if (!human || !GunmodCoop_IsTransitionObserver(human))
            continue;

        const Vector humanOrigin = humanEdict->v.origin;
        CBaseEntity* triggerEntity = nullptr;
        while ((triggerEntity = UTIL_FindEntityByClassname(triggerEntity, "trigger_changelevel")) != nullptr) {
            edict_t* trigger = triggerEntity->edict();
            if (!trigger || trigger->free || !trigger->pvPrivateData ||
                trigger->v.solid != SOLID_TRIGGER)
                continue;

            const Vector boxMin = trigger->v.origin + trigger->v.mins;
            const Vector boxMax = trigger->v.origin + trigger->v.maxs;
            const float dx = humanOrigin.x < boxMin.x ? boxMin.x - humanOrigin.x :
                (humanOrigin.x > boxMax.x ? humanOrigin.x - boxMax.x : 0.0f);
            const float dy = humanOrigin.y < boxMin.y ? boxMin.y - humanOrigin.y :
                (humanOrigin.y > boxMax.y ? humanOrigin.y - boxMax.y : 0.0f);
            const float dz = humanOrigin.z < boxMin.z ? boxMin.z - humanOrigin.z :
                (humanOrigin.z > boxMax.z ? humanOrigin.z - boxMax.z : 0.0f);
            const float score = dx * dx + dy * dy + dz * dz;
            if (score < bestScore) {
                bestScore = score;
                best = trigger;
            }
        }
    }

    // Transition observers are kept at their original trigger position. A
    // small fallback radius tolerates brush-bound rounding differences.
    return bestScore <= 256.0f * 256.0f ? best : nullptr;
}

edict_t* FindCoopLeader(BotState& state, float now) {
    if (!gpGlobals || !state.entity)
        return nullptr;

    if (now < state.nextCoopLeaderScan) {
        if (IsCoopTransitionTarget(state.coopLeader))
            return state.coopLeader;
        if (state.coopLeader && !state.coopLeader->free &&
            IsValidPlayer(state.coopLeader) &&
            !(state.coopLeader->v.flags & FL_FAKECLIENT))
            return state.coopLeader;
        return nullptr;
    }

    state.nextCoopLeaderScan = now + 0.75f;

    // Once a human has entered a transition, every Cbot should head for the
    // same changelevel volume instead of following a teammate who is still
    // roaming the map. Resolve the trigger from the waiting player's position.
    edict_t* transitionTarget = FindCoopTransitionTarget(state);
    if (transitionTarget) {
        state.coopLeader = transitionTarget;
        state.nextCoopLeaderScan = now + 0.25f;
        return transitionTarget;
    }
    edict_t* best = nullptr;
    float bestDistance = 1.0e30f;
    for (int i = 1; i <= gpGlobals->maxClients; ++i) {
        edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!candidate || candidate == state.entity ||
            (candidate->v.flags & FL_FAKECLIENT) || !IsValidPlayer(candidate))
            continue;
        const float distance = DistanceSquared(state.entity->v.origin, candidate->v.origin);
        if (distance < bestDistance) {
            best = candidate;
            bestDistance = distance;
        }
    }
    state.coopLeader = best;
    return best;
}


void RecordCoopLeaderTrail(BotState& state, edict_t* leader, float now) {
    if (!leader || leader->free)
        return;
    if (state.coopTrailCount > 0) {
        const int last = (state.coopTrailHead + 63) % 64;
        const Vector delta = leader->v.origin - state.coopTrailOrigins[last];
        const float movedSq = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
        if (movedSq < 18.0f * 18.0f && now - state.coopTrailTimes[last] < 0.35f)
            return;
    }
    const int slot = state.coopTrailHead;
    state.coopTrailOrigins[slot] = leader->v.origin;
    state.coopTrailVelocities[slot] = leader->v.velocity;
    state.coopTrailFlags[slot] = static_cast<unsigned short>(
        leader->v.flags & (FL_ONGROUND | FL_DUCKING));
    state.coopTrailTimes[slot] = now;
    state.coopTrailHead = (slot + 1) % 64;
    if (state.coopTrailCount < 64)
        ++state.coopTrailCount;
}

bool FindCoopIntermediateLanding(edict_t* bot, float desiredYaw,
    float targetX, float targetY, Vector& landing, float& landingYaw) {
    if (!bot || !(bot->v.flags & FL_ONGROUND))
        return false;
    float bestScore = -1.0e30f;
    bool found = false;
    static const float distances[] = {80.0f, 104.0f, 132.0f, 160.0f, 190.0f, 220.0f};
    static const float offsets[] = {0.0f, -12.0f, 12.0f, -24.0f, 24.0f, -38.0f, 38.0f};
    for (unsigned int oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
        const float yaw = NormalizeAngle(desiredYaw + offsets[oi]);
        const float radians = yaw * 0.01745329252f;
        const Vector forward(std::cos(radians), std::sin(radians), 0.0f);
        for (unsigned int di = 0; di < sizeof(distances) / sizeof(distances[0]); ++di) {
            const float distance = distances[di];
            const Vector probe = bot->v.origin + forward * distance;
            TraceResult floor;
            UTIL_TraceLine(probe + Vector(0, 0, 112), probe - Vector(0, 0, 112),
                dont_ignore_monsters, bot, &floor);
            if (floor.fStartSolid || floor.flFraction >= 0.98f ||
                floor.vecPlaneNormal[2] < 0.68f)
                continue;
            const float rise = floor.vecEndPos.z - bot->v.origin.z;
            if (rise < 10.0f || rise > 50.0f)
                continue;
            TraceResult path;
            UTIL_TraceLine(bot->v.origin + Vector(0, 0, 42),
                Vector(probe.x, probe.y, floor.vecEndPos.z + 42),
                dont_ignore_monsters, bot, &path);
            if (path.fStartSolid || path.flFraction < 0.94f)
                continue;
            const float progress = forward.x * (targetX - bot->v.origin.x) +
                forward.y * (targetY - bot->v.origin.y);
            const float score = progress - std::fabs(offsets[oi]) * 1.8f -
                std::fabs(distance - 150.0f) * 0.12f;
            if (!found || score > bestScore) {
                found = true;
                bestScore = score;
                landing = Vector(probe.x, probe.y, floor.vecEndPos.z);
                landingYaw = yaw;
            }
        }
    }
    return found;
}

bool UpdateCoopTrailReplay(BotState& state, edict_t* bot, edict_t* leader,
    float now, float& forwardMove, float& sideMove, unsigned short& buttons,
    Vector& viewAngles) {
    if (!bot || !leader || state.coopTrailCount < 2)
        return false;
    if (!state.coopTrailReplayActive) {
        float bestDistance = 1.0e30f;
        int bestIndex = -1;
        const int oldest = (state.coopTrailHead - state.coopTrailCount + 64) % 64;
        for (int i = 0; i < state.coopTrailCount; ++i) {
            const int index = (oldest + i) % 64;
            if (now - state.coopTrailTimes[index] > 9.0f)
                continue;
            const float d = DistanceSquared(bot->v.origin, state.coopTrailOrigins[index]);
            if (d < bestDistance) {
                bestDistance = d;
                bestIndex = index;
            }
        }
        if (bestIndex < 0)
            return false;
        state.coopTrailReplayIndex = bestIndex;
        state.coopTrailReplayActive = true;
    }

    int targetIndex = state.coopTrailReplayIndex;
    Vector target = state.coopTrailOrigins[targetIndex];
    Vector route = target - bot->v.origin;
    float horizontal = std::sqrt(route.x * route.x + route.y * route.y);
    for (int advance = 0; advance < state.coopTrailCount; ++advance) {
        if (horizontal > 46.0f && std::fabs(route.z) < 72.0f)
            break;
        const int next = (targetIndex + 1) % 64;
        if (next == state.coopTrailHead)
            break;
        targetIndex = next;
        target = state.coopTrailOrigins[targetIndex];
        route = target - bot->v.origin;
        horizontal = std::sqrt(route.x * route.x + route.y * route.y);
        state.coopTrailReplayIndex = targetIndex;
    }
    const int newest = (state.coopTrailHead + 63) % 64;
    if (targetIndex == newest &&
        std::sqrt(DistanceSquared(bot->v.origin, leader->v.origin)) < 150.0f) {
        state.coopTrailReplayActive = false;
        return false;
    }
    if (horizontal < 1.0f) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        return true;
    }
    const float yaw = std::atan2(route.y, route.x) * 57.29577951f;
    state.yaw = NormalizeAngle(state.yaw +
        ClampFloat(NormalizeAngle(yaw - state.yaw), -25.0f, 25.0f));
    viewAngles.x = 0.0f;
    viewAngles.y = state.yaw;
    viewAngles.z = 0.0f;
    forwardMove = BOT_MOVE_SPEED * (horizontal > 240.0f ? 0.78f : 0.58f);
    sideMove = 0.0f;
    const unsigned short recordedFlags = state.coopTrailFlags[targetIndex];
    if (recordedFlags & FL_DUCKING)
        buttons |= IN_DUCK;
    if ((bot->v.flags & FL_ONGROUND) && now >= state.nextCoopJump &&
        (route.z > 18.0f ||
         (!(recordedFlags & FL_ONGROUND) &&
          state.coopTrailVelocities[targetIndex].z > 70.0f))) {
        buttons |= IN_JUMP;
        state.nextCoopJump = now + 0.82f;
    }
    return true;
}

void UpdateAllyFollow(BotState& state, float now, float& forwardMove,
                      float& sideMove, unsigned short& buttons, Vector& viewAngles) {
    edict_t* bot = state.entity;
    edict_t* leader = FindCoopLeader(state, now);
    if (!bot || !leader) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        viewAngles.x = 0.0f;
        viewAngles.y = state.yaw;
        viewAngles.z = 0.0f;
        return;
    }

    if (IsCoopTransitionTarget(leader)) {
        const Vector volumeMin = leader->v.origin + leader->v.mins;
        const Vector volumeMax = leader->v.origin + leader->v.maxs;
        const Vector botMin = bot->v.origin + bot->v.mins;
        const Vector botMax = bot->v.origin + bot->v.maxs;
        const bool inside =
            botMax.x >= volumeMin.x && botMin.x <= volumeMax.x &&
            botMax.y >= volumeMin.y && botMin.y <= volumeMax.y &&
            botMax.z >= volumeMin.z && botMin.z <= volumeMax.z;
        if (inside) {
            forwardMove = 0.0f;
            sideMove = 0.0f;
            buttons = 0;
            viewAngles.x = 0.0f;
            viewAngles.y = state.yaw;
            viewAngles.z = 0.0f;
            return;
        }

        Vector route = leader->v.origin + (leader->v.mins + leader->v.maxs) * 0.5f -
            bot->v.origin;
        route.z = 0.0f;
        const float distance = route.Length();
        if (distance <= 1.0f) {
            forwardMove = 0.0f;
            sideMove = 0.0f;
            return;
        }

        const float desiredYaw = std::atan2(route.y, route.x) * 57.29577951f;
        state.yaw = NormalizeAngle(state.yaw +
            ClampFloat(NormalizeAngle(desiredYaw - state.yaw), -24.0f, 24.0f));
        bool blocked = false;
        bool safeFloor = false;
        TraceForwardAndFloor(bot, state.yaw, blocked, safeFloor);

        const bool jumpCrouchRoute = (blocked || !safeFloor) &&
            CanJumpCrouchObstacle(bot, state.yaw);
        if ((blocked || !safeFloor) && !jumpCrouchRoute) {
            static const float offsets[] = {
                20.0f, -20.0f, 40.0f, -40.0f, 65.0f, -65.0f,
                95.0f, -95.0f, 130.0f, -130.0f, 165.0f, -165.0f, 180.0f
            };
            float bestProgress = -1.0e30f;
            bool found = false;
            for (unsigned int i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
                const float candidateYaw = NormalizeAngle(desiredYaw + offsets[i]);
                bool candidateBlocked = false;
                bool candidateFloor = false;
                TraceForwardAndFloor(bot, candidateYaw, candidateBlocked, candidateFloor);
                if (candidateBlocked || !candidateFloor)
                    continue;
                const float radians = candidateYaw * 0.01745329252f;
                const float progress = std::cos(radians) * route.x +
                    std::sin(radians) * route.y - std::fabs(offsets[i]) * 0.45f;
                if (!found || progress > bestProgress) {
                    found = true;
                    bestProgress = progress;
                    state.yaw = candidateYaw;
                }
            }
            if (found) {
                blocked = false;
                safeFloor = true;
                state.followRouteGoal = leader->v.origin +
                    (leader->v.mins + leader->v.maxs) * 0.5f;
                state.followRouteYaw = state.yaw;
                state.followRouteUntil = now + 1.15f;
            }
        }

        viewAngles.x = 0.0f;
        viewAngles.y = state.yaw;
        viewAngles.z = 0.0f;
        if (jumpCrouchRoute) {
            forwardMove = BOT_MOVE_SPEED * 0.78f;
            sideMove = 0.0f;
            if ((bot->v.flags & FL_ONGROUND) && now >= state.nextCoopJump) {
                buttons |= IN_JUMP | IN_DUCK;
                state.nextCoopJump = now + 0.82f;
            }
        } else if (blocked || !safeFloor) {
            forwardMove = 0.0f;
            sideMove = 0.0f;
            if ((bot->v.flags & FL_ONGROUND) && now >= state.nextCoopJump &&
                (CanVaultRail(bot, state.yaw) || CanKZJump(bot, state.yaw))) {
                buttons |= IN_JUMP | IN_DUCK;
                state.nextCoopJump = now + 0.82f;
            }
        } else {
            forwardMove = BOT_MOVE_SPEED * (distance > 720.0f ? 0.92f :
                (distance > 300.0f ? 0.78f : 0.62f));
            sideMove = 0.0f;
            if ((bot->v.flags & FL_ONGROUND) && now >= state.nextCoopJump &&
                CanVaultRail(bot, state.yaw)) {
                buttons |= IN_JUMP | IN_DUCK;
                state.nextCoopJump = now + 0.82f;
            }
        }
        return;
    }

    const Vector delta = leader->v.origin - bot->v.origin;
    const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    const float leaderSpeed = std::sqrt(
        leader->v.velocity.x * leader->v.velocity.x +
        leader->v.velocity.y * leader->v.velocity.y);
    float leaderHeading = leader->v.v_angle.y;
    if (leaderSpeed > 45.0f)
        leaderHeading = std::atan2(leader->v.velocity.y, leader->v.velocity.x) *
            57.29577951f;

    RecordCoopLeaderTrail(state, leader, now);

    // GoldSrc ladders put the player in MOVETYPE_FLY. First approach the
    // ladder at the leader's horizontal position; once close, copy the
    // leader's ladder-facing angles and forward/back input direction.
    if (leader->v.movetype == MOVETYPE_FLY) {
        const float ladderRadians = leader->v.v_angle.y * 0.01745329252f;
        const Vector ladderApproach = leader->v.origin -
            Vector(std::cos(ladderRadians), std::sin(ladderRadians), 0.0f) * 58.0f;
        Vector ladderRoute = ladderApproach - bot->v.origin;
        ladderRoute.z = 0.0f;
        const float ladderDistance = ladderRoute.Length();
        if (ladderDistance > 24.0f) {
            const float approachYaw = std::atan2(ladderRoute.y, ladderRoute.x) *
                57.29577951f;
            state.yaw = NormalizeAngle(state.yaw +
                ClampFloat(NormalizeAngle(approachYaw - state.yaw), -22.0f, 22.0f));
            viewAngles.x = 0.0f;
            viewAngles.y = state.yaw;
            viewAngles.z = 0.0f;
            bool blocked = false;
            bool safeFloor = false;
            TraceForwardAndFloor(bot, state.yaw, blocked, safeFloor);
            forwardMove = (blocked || !safeFloor) ? 0.0f : BOT_MOVE_SPEED * 0.78f;
            sideMove = 0.0f;
        } else {
            viewAngles = leader->v.v_angle;
            viewAngles.x = ClampFloat(viewAngles.x, -89.0f, 89.0f);
            viewAngles.z = 0.0f;
            state.yaw = viewAngles.y;
            // Forward movement climbs; negative forward movement descends.
            // Do not combine positive forwardMove with IN_BACK: that cancels
            // or conflicts with the ladder input on GoldSrc movement code.
            forwardMove = leader->v.velocity.z < -35.0f
                ? -BOT_MOVE_SPEED * 0.72f : BOT_MOVE_SPEED * 0.72f;
            sideMove = 0.0f;
        }
        return;
    }

    // Keep an individual follow slot for each Cbot. The slot is refreshed
    // occasionally, creating gentle wandering without making bots orbit the
    // player every time they turn their camera.
    const bool leaderMoving = leaderSpeed > 55.0f;
    if (leaderMoving)
        state.coopFollowHeading = leaderHeading;
    if (!state.coopFollowOffsetInitialized || now >= state.nextCoopFollowShuffle) {
        if (!state.coopFollowOffsetInitialized)
            state.coopFollowHeading = leaderHeading;
        state.coopFollowLateral = g_engfuncs.pfnRandomFloat(-170.0f, 170.0f);
        state.coopFollowTrailing = g_engfuncs.pfnRandomFloat(112.0f, 218.0f);
        state.nextCoopFollowShuffle = now + g_engfuncs.pfnRandomFloat(6.0f, 11.0f);
        state.coopFollowOffsetInitialized = true;
    }

    const float anchorRadians = state.coopFollowHeading * 0.01745329252f;
    const Vector anchorForward(std::cos(anchorRadians), std::sin(anchorRadians), 0.0f);
    const Vector anchorRight(-std::sin(anchorRadians), std::cos(anchorRadians), 0.0f);
    const Vector followPoint = leader->v.origin -
        anchorForward * state.coopFollowTrailing +
        anchorRight * state.coopFollowLateral;
    Vector route = followPoint - bot->v.origin;
    route.z = 0.0f;
    const float routeLength = route.Length();

    // React only once per close encounter. Most of the time the bot keeps
    // its place; sometimes it pauses briefly or steps aside from the player.
    if (distance > 168.0f) {
        state.coopPlayerWasClose = false;
        state.coopPersonalSpaceMode = 0;
    } else if (distance < 112.0f && !state.coopPlayerWasClose) {
        state.coopPlayerWasClose = true;
        const int reaction = g_engfuncs.pfnRandomLong(0, 99);
        if (reaction < 28) {
            state.coopPersonalSpaceMode = 1; // brief pause
            state.coopPersonalSpaceUntil = now + g_engfuncs.pfnRandomFloat(0.9f, 2.0f);
        } else if (reaction < 66) {
            state.coopPersonalSpaceMode = 2; // short sidestep away
            const float awayYaw = std::atan2(-delta.y, -delta.x) * 57.29577951f;
            const float side = g_engfuncs.pfnRandomLong(0, 1) ? 1.0f : -1.0f;
            state.coopPersonalSpaceYaw = NormalizeAngle(
                awayYaw + side * g_engfuncs.pfnRandomFloat(22.0f, 48.0f));
            state.coopPersonalSpaceUntil = now + g_engfuncs.pfnRandomFloat(0.65f, 1.05f);
        }
    }

    if (state.coopPersonalSpaceMode != 0 && now < state.coopPersonalSpaceUntil) {
        if (state.coopPersonalSpaceMode == 1) {
            forwardMove = 0.0f;
            sideMove = 0.0f;
            viewAngles.x = 0.0f;
            viewAngles.y = state.yaw;
            viewAngles.z = 0.0f;
        } else {
            bool dodgeBlocked = false;
            bool dodgeFloor = false;
            TraceForwardAndFloor(bot, state.coopPersonalSpaceYaw,
                dodgeBlocked, dodgeFloor);
            viewAngles.x = 0.0f;
            viewAngles.y = state.coopPersonalSpaceYaw;
            viewAngles.z = 0.0f;
            state.yaw = state.coopPersonalSpaceYaw;
            forwardMove = (!dodgeBlocked && dodgeFloor)
                ? BOT_MOVE_SPEED * 0.38f : 0.0f;
            sideMove = 0.0f;
        }
        return;
    }
    if (state.coopPersonalSpaceMode != 0)
        state.coopPersonalSpaceMode = 0;

    // The bot settles at its own offset point, not at the leader's origin.
    if (routeLength <= 48.0f) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        state.yaw = NormalizeAngle(state.yaw +
            ClampFloat(NormalizeAngle(leaderHeading - state.yaw), -7.0f, 7.0f));
        viewAngles.x = 0.0f;
        viewAngles.y = state.yaw;
        viewAngles.z = 0.0f;
    } else {
        if (routeLength < 1.0f)
            route = delta;
        const float desiredYaw = std::atan2(route.y, route.x) * 57.29577951f;
        state.yaw = NormalizeAngle(state.yaw +
            ClampFloat(NormalizeAngle(desiredYaw - state.yaw), -20.0f, 20.0f));

        bool blocked = false;
        bool safeFloor = false;
        TraceForwardAndFloor(bot, state.yaw, blocked, safeFloor);
        if (blocked || !safeFloor) {
            bool cachedFollowRoute = false;
            if (state.followRouteUntil > now &&
                DistanceSquared(state.followRouteGoal, followPoint) < 192.0f * 192.0f) {
                bool cachedBlocked = false;
                bool cachedFloor = false;
                TraceForwardAndFloor(bot, state.followRouteYaw, cachedBlocked, cachedFloor);
                if (!cachedBlocked && cachedFloor) {
                    state.yaw = state.followRouteYaw;
                    blocked = false;
                    safeFloor = true;
                    cachedFollowRoute = true;
                } else {
                    state.followRouteUntil = 0.0f;
                }
            }
            if (!cachedFollowRoute) {
            static const float offsets[] = {
                20.0f, -20.0f, 40.0f, -40.0f, 65.0f, -65.0f,
                95.0f, -95.0f, 130.0f, -130.0f, 165.0f, -165.0f, 180.0f
            };
            float bestScore = -1.0e30f;
            bool found = false;
            for (unsigned int i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
                const float candidateYaw = NormalizeAngle(desiredYaw + offsets[i]);
                bool candidateBlocked = false;
                bool candidateFloor = false;
                TraceForwardAndFloor(bot, candidateYaw, candidateBlocked, candidateFloor);
                if (candidateBlocked || !candidateFloor)
                    continue;
                const float radians = candidateYaw * 0.01745329252f;
                const float progress = std::cos(radians) * route.x +
                    std::sin(radians) * route.y;
                // When ordinary steering has repeatedly failed, widen the
                // detour preference instead of recalculating the same blocked
                // shortest route every frame.
                const float recoveryBias = state.stuckCount >= 2
                    ? offsets[i] * state.strafeSign * 0.85f : 0.0f;
                const float turnPenalty = state.stuckCount >= 2 ? 0.28f : 0.62f;
                const Vector firstDirection(std::cos(radians),
                    std::sin(radians), 0.0f);
                const Vector projected = bot->v.origin + firstDirection * 72.0f;
                Vector secondRoute = followPoint - projected;
                secondRoute.z = 0.0f;
                float lookAheadBonus = 0.0f;
                const float safeDrop = MaxSafeFallDrop(bot, bot->v.velocity.z);
                Vector secondEnd = projected;
                if (secondRoute.Length() > 48.0f) {
                    const float secondYaw = std::atan2(secondRoute.y, secondRoute.x);
                    const Vector secondDirection(std::cos(secondYaw),
                        std::sin(secondYaw), 0.0f);
                    secondEnd = projected + secondDirection * 72.0f;
                    TraceResult secondHull;
                    UTIL_TraceHull(projected, secondEnd, ignore_monsters,
                        1, bot, &secondHull);
                    TraceResult secondFloor;
                    UTIL_TraceLine(secondEnd + Vector(0, 0, 64),
                        secondEnd - Vector(0, 0, safeDrop + 96.0f),
                        dont_ignore_monsters, bot, &secondFloor);
                    const float floorDelta = projected.z - secondFloor.vecEndPos.z;
                    if (!secondHull.fStartSolid && secondHull.flFraction >= 0.82f &&
                        !secondFloor.fStartSolid && secondFloor.flFraction < 0.98f &&
                        secondFloor.vecPlaneNormal[2] > 0.55f &&
                        floorDelta >= -80.0f && floorDelta <= safeDrop)
                        lookAheadBonus = 180.0f;
                }
                float thirdLegBonus = 0.0f;
                if (lookAheadBonus > 0.0f) {
                    Vector thirdRoute = followPoint - secondEnd;
                    thirdRoute.z = 0.0f;
                    if (thirdRoute.Length() > 48.0f) {
                        const float thirdYaw = std::atan2(thirdRoute.y, thirdRoute.x);
                        const Vector thirdDirection(std::cos(thirdYaw),
                            std::sin(thirdYaw), 0.0f);
                        const Vector thirdEnd = secondEnd + thirdDirection * 72.0f;
                        TraceResult thirdHull;
                        UTIL_TraceHull(secondEnd, thirdEnd, ignore_monsters,
                            1, bot, &thirdHull);
                        TraceResult thirdFloor;
                        UTIL_TraceLine(thirdEnd + Vector(0, 0, 64),
                            thirdEnd - Vector(0, 0, safeDrop + 96.0f),
                            dont_ignore_monsters, bot, &thirdFloor);
                        const float floorDelta = secondEnd.z - thirdFloor.vecEndPos.z;
                        if (!thirdHull.fStartSolid && thirdHull.flFraction >= 0.82f &&
                            !thirdFloor.fStartSolid && thirdFloor.flFraction < 0.98f &&
                            thirdFloor.vecPlaneNormal[2] > 0.55f &&
                            floorDelta >= -80.0f && floorDelta <= safeDrop)
                            thirdLegBonus = 120.0f;
                    }
                }
                const float score = progress -
                    std::fabs(offsets[i]) * turnPenalty + recoveryBias +
                    lookAheadBonus + thirdLegBonus;
                if (!found || score > bestScore) {
                    found = true;
                    bestScore = score;
                    state.yaw = candidateYaw;
                }
            }
            if (found) {
                blocked = false;
                safeFloor = true;
            }
            }
        }

        viewAngles.x = 0.0f;
        viewAngles.y = state.yaw;
        viewAngles.z = 0.0f;
        if (blocked || !safeFloor) {
            forwardMove = 0.0f;
            sideMove = 0.0f;
        } else {
            const float speed = routeLength > 720.0f ? 1.0f :
                (routeLength > 360.0f ? 0.82f : 0.66f);
            forwardMove = BOT_MOVE_SPEED * speed;
            sideMove = 0.0f;
        }
    }

    if (state.stuckCount >= 2)
        state.coopTrailReplayActive = true;
    if (state.coopTrailReplayActive &&
        UpdateCoopTrailReplay(state, bot, leader, now, forwardMove,
            sideMove, buttons, viewAngles))
        return;

    const bool leaderAirborne = !(leader->v.flags & FL_ONGROUND);
    const bool leaderRising = leaderAirborne && leader->v.velocity.z > 70.0f;
    const bool leaderAbove = distance < 760.0f &&
        leader->v.origin.z > bot->v.origin.z + 42.0f;
    const bool leaderCrouching = (leader->v.flags & FL_DUCKING) != 0;
    if (leaderCrouching)
        buttons |= IN_DUCK;

    if (bot->v.flags & FL_ONGROUND) {
        bool blocked = false;
        bool safeFloor = false;
        float stairRise = 0.0f;
        float floorDelta = 0.0f;
        TraceForwardAndFloor(bot, viewAngles.y, blocked, safeFloor, &stairRise, &floorDelta);
        // GoldSrc's normal player movement already steps up ordinary
        // stairs (up to 18 units). Do not classify a verified tread as a
        // jump obstacle while following a higher co-op leader.
        const bool ordinaryStep = safeFloor && stairRise > 0.5f &&
            stairRise <= 18.0f;
        const bool rail = !ordinaryStep && CanVaultRail(bot, viewAngles.y);
        const bool jumpable = !ordinaryStep && CanKZJump(bot, viewAngles.y);
        bool issuedJump = false;

        if (now >= state.nextCoopJump && safeFloor &&
            (leaderRising || (leaderAbove && delta.z <= 58.0f && (rail || jumpable)))) {
            if (rail || jumpable) {
                buttons |= IN_JUMP;
                if (rail)
                    buttons |= IN_DUCK;
                forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.72f);
                state.nextCoopJump = now + 0.82f;
                issuedJump = true;
            }
        }

        if (!issuedJump && now >= state.nextCoopJump && leaderAbove &&
            (delta.z > 58.0f || !jumpable || blocked)) {
            Vector stagingPoint;
            float stagingYaw = state.yaw;
            const float stagingDesiredYaw = std::atan2(delta.y, delta.x) *
                57.29577951f;
            if (FindCoopIntermediateLanding(bot, stagingDesiredYaw,
                    leader->v.origin.x, leader->v.origin.y,
                    stagingPoint, stagingYaw)) {
                const Vector stagingRoute = stagingPoint - bot->v.origin;
                const float stagingDistance = std::sqrt(
                    stagingRoute.x * stagingRoute.x + stagingRoute.y * stagingRoute.y);
                state.yaw = stagingYaw;
                viewAngles.x = 0.0f;
                viewAngles.y = state.yaw;
                viewAngles.z = 0.0f;
                forwardMove = BOT_MOVE_SPEED * 0.74f;
                sideMove = 0.0f;
                if (stagingDistance < 205.0f) {
                    buttons |= IN_JUMP;
                    state.nextCoopJump = now + 0.82f;
                    issuedJump = true;
                }
            }
        }

        if (!issuedJump && !leaderAbove && now >= state.nextCoopJump &&
            blocked && rail) {
            buttons |= IN_JUMP | IN_DUCK;
            forwardMove = BOT_MOVE_SPEED * 0.70f;
            state.nextCoopJump = now + 0.82f;
        } else if (!issuedJump && !leaderAbove && now >= state.nextCoopJump &&
            blocked && jumpable) {
            buttons |= IN_JUMP;
            forwardMove = BOT_MOVE_SPEED * 0.68f;
            state.nextCoopJump = now + 0.82f;
        } else if (leaderAbove && safeFloor &&
            (stairRise > 8.0f || floorDelta < -24.0f)) {
            if (stairRise > 8.0f && now >= state.nextCoopJump) {
                buttons |= IN_JUMP;
                state.nextCoopJump = now + 0.82f;
            }
            forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.78f);
        } else if (leaderCrouching && !blocked) {
            buttons |= IN_DUCK;
        }
    } else if (leaderAirborne && leader->v.origin.z > bot->v.origin.z + 24.0f) {
        forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.58f);
    }
}

void UpdateCombat(BotState& state, float now, float& forwardMove, float& sideMove,
                  unsigned short& buttons, Vector& viewAngles) {
    edict_t* bot = state.entity;
    edict_t* enemy = state.enemy;
    const bool chatCeaseFire = now < state.chatCeaseFireUntil;
    if (chatCeaseFire) {
        state.enemy = nullptr;
        enemy = nullptr;
    } else if (now >= state.nextEnemyScan) {
        state.nextEnemyScan = now + (GunmodZombie_IsActive()
            ? g_engfuncs.pfnRandomFloat(0.45f, 0.65f)
            : g_engfuncs.pfnRandomFloat(0.18f, 0.32f));
        bool cachedEnemyIsTeammate = false;
        if (GunmodZombie_IsActive() && enemy && !enemy->free &&
            enemy->pvPrivateData && (enemy->v.flags & (FL_CLIENT | FL_FAKECLIENT)))
        {
            CBasePlayer* botPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
            CBasePlayer* enemyPlayer = (CBasePlayer*)CBasePlayer::Instance(&enemy->v);
            if (botPlayer && enemyPlayer)
            {
                const int relation = g_pGameRules->PlayerRelationship(botPlayer, enemyPlayer);
                cachedEnemyIsTeammate = relation == GR_TEAMMATE || relation == GR_ALLY;
            }
        }
        if (!enemy || enemy->free || !enemy->pvPrivateData ||
            (enemy->v.flags & FL_NOTARGET) || enemy->v.deadflag != DEAD_NO ||
            enemy->v.health <= 0.0f || cachedEnemyIsTeammate ||
            (!state.superMode && !HasLineOfSight(bot, enemy))) {
            state.enemy = state.superMode ? FindEnemy(bot, true) : FindEnemy(bot);
            enemy = state.enemy;
        }
    }
    if (!enemy) {
        if (state.gaussChargeStart > 0.0f) {
            state.gaussChargeStart = 0.0f;
            state.gaussNextCharge = now + 0.5f;
        }
        // Releasing IN_ATTACK is required to throw a cooked hand grenade.
        // Clear stale cook state when the target disappears.
        if (state.weaponTacticGrenadeCooking) {
            state.weaponTacticGrenadeCooking = false;
            state.weaponTacticReleaseAt = 0.0f;
            state.weaponTacticNextFire = now + 2.8f;
        }
        if (UsesAllyCombatBehavior())
            UpdateAllyFollow(state, now, forwardMove, sideMove, buttons, viewAngles);
        else {
            UpdateWander(state, now, forwardMove, sideMove, buttons);
            viewAngles.x = 0.0f;
            viewAngles.y = state.yaw;
            viewAngles.z = 0.0f;
        }
        return;
    }

    const Vector eye = bot->v.origin + bot->v.view_ofs;
    // Super mode uses authoritative server-side player coordinates and aims
    // at the upper head region without visibility or distance gating.
    const bool superMode = state.superMode;
    const Vector target = enemy->v.origin + enemy->v.view_ofs * (superMode ? 0.96f : 0.72f);
    const Vector direction = target - eye;
    const float distanceSquared = DistanceSquared(eye, target);
    Vector desiredAngles;
    CBasePlayer* aimPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    CBasePlayerWeapon* aimWeapon = aimPlayer ? aimPlayer->m_pActiveItem : nullptr;
    const char* aimWeaponClass = aimWeapon && aimWeapon->pev && aimWeapon->pev->classname
        ? STRING(aimWeapon->pev->classname) : "";
    const bool gateMuzzleAim = aimPlayer &&
        !std::strcmp(aimWeaponClass, "weapon_gateofbabylon") &&
        GunmodGateOfBabylon_GetBotAimAngles(aimPlayer, target, desiredAngles);
    if (!gateMuzzleAim) {
        g_engfuncs.pfnVecToAngles(&direction.x, &desiredAngles.x);
        desiredAngles.x = -desiredAngles.x;
        desiredAngles.z = 0.0f;
    }

    const int skill = ClampInt(static_cast<int>(CVAR_GET_FLOAT("gm_bot_skill")), 1, 5);
    const float pitchError = NormalizeAngle(desiredAngles.x - viewAngles.x);
    const float yawError = NormalizeAngle(desiredAngles.y - viewAngles.y);
    if (superMode) {
        // Zero-interpolation snap: the server sets the bot's view angles to
        // the target point in this same AI tick.
        viewAngles.x = desiredAngles.x;
        viewAngles.y = desiredAngles.y;
        state.aimJitter = 0.0f;
    } else {
        CBasePlayer* aimingPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
        const bool hobbyWeapon = !superMode && aimingPlayer &&
            IsPreferredWeapon(state, aimingPlayer->m_pActiveItem);
        const float aimSpeed = 0.12f + 0.065f * skill +
            (hobbyWeapon ? 0.045f * state.hobbySkill : 0.0f);
        viewAngles.x = NormalizeAngle(viewAngles.x + pitchError * aimSpeed);
        viewAngles.y = NormalizeAngle(viewAngles.y + yawError * aimSpeed);
        if (now >= state.nextAimJitter) {
            const float spread = (6 - skill) * 1.35f *
                (hobbyWeapon ? 0.62f / state.hobbySkill : 1.0f);
            state.aimJitter = g_engfuncs.pfnRandomFloat(-spread, spread);
            state.nextAimJitter = now + g_engfuncs.pfnRandomFloat(0.18f, 0.38f);
        }
    }
    viewAngles.z = 0.0f;
    state.yaw = viewAngles.y;

    // Weapon range checks use the full 3D distance above, but movement
    // spacing must use the horizontal plane. Mixing the two makes bots run
    // forward/backward incorrectly when a target is on another floor.
    const float horizontalX = target.x - eye.x;
    const float horizontalY = target.y - eye.y;
    const float horizontalDistance = std::sqrt(
        horizontalX * horizontalX + horizontalY * horizontalY);
    CBasePlayer* combatPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    const bool hobbyWeapon = !superMode && combatPlayer &&
        IsPreferredWeapon(state, combatPlayer->m_pActiveItem);
    if (hobbyWeapon) {
        float preferredRange = 700.0f;
        switch (state.hobbyWeapon) {
        case BOT_HOBBY_SHOTGUN:
        case BOT_HOBBY_GRAVGUN: preferredRange = 260.0f; break;
        case BOT_HOBBY_PISTOL: preferredRange = 480.0f; break;
        case BOT_HOBBY_MAGNUM: preferredRange = 600.0f; break;
        case BOT_HOBBY_MP5:
        case BOT_HOBBY_AR2: preferredRange = 620.0f; break;
        case BOT_HOBBY_CROSSBOW: preferredRange = 760.0f; break;
        case BOT_HOBBY_RPG: preferredRange = 650.0f; break;
        case BOT_HOBBY_GAUSS: preferredRange = 850.0f; break;
        case BOT_HOBBY_TRIPMINE: preferredRange = 320.0f; break;
        case BOT_HOBBY_EGON:
        case BOT_HOBBY_HORNETGUN: preferredRange = 450.0f; break;
        case BOT_HOBBY_DISPLACER: preferredRange = 700.0f; break;
        case BOT_HOBBY_HANDGRENADE:
        case BOT_HOBBY_SATCHEL:
        case BOT_HOBBY_SNARK: preferredRange = 500.0f; break;
        case BOT_HOBBY_PORTALGUN: preferredRange = 800.0f; break;
        case BOT_HOBBY_GATEOFBABYLON:
        case BOT_HOBBY_BIG_COCK: preferredRange = 600.0f; break;
        default: preferredRange = 700.0f; break;
        }
        if (horizontalDistance > preferredRange + 120.0f)
            forwardMove = BOT_MOVE_SPEED * 0.72f;
        else if (horizontalDistance < preferredRange - 120.0f)
            forwardMove = -BOT_MOVE_SPEED * 0.55f;
        else
            forwardMove = 0.0f;
    } else if (horizontalDistance > 300.0f) {
        forwardMove = BOT_MOVE_SPEED;
    } else if (horizontalDistance < 120.0f) {
        forwardMove = -BOT_MOVE_SPEED * 0.45f;
    } else {
        forwardMove = BOT_MOVE_SPEED * 0.12f;
    }
    if (now >= state.nextStrafe) {        state.strafeSign = -state.strafeSign;
        state.nextStrafe = now + g_engfuncs.pfnRandomFloat(0.7f, 1.8f);
    }

    // Do not strafe blindly into a wall or off a ledge. Positive sideMove
    // corresponds to the right-hand direction (view yaw - 90 degrees).
    const float strafeDistance = horizontalDistance < 180.0f ? 135.0f : 95.0f;
    bool preferredSideBlocked = false;
    bool preferredSideSafe = false;
    bool alternateSideBlocked = false;
    bool alternateSideSafe = false;
    const float preferredSideYaw = NormalizeAngle(
        viewAngles.y + (state.strafeSign > 0.0f ? -90.0f : 90.0f));
    const float alternateSideYaw = NormalizeAngle(
        viewAngles.y + (state.strafeSign > 0.0f ? 90.0f : -90.0f));
    TraceForwardAndFloor(bot, preferredSideYaw, preferredSideBlocked, preferredSideSafe);
    TraceForwardAndFloor(bot, alternateSideYaw, alternateSideBlocked, alternateSideSafe);

    if (!preferredSideBlocked && preferredSideSafe) {
        sideMove = state.strafeSign * strafeDistance;
    } else if (!alternateSideBlocked && alternateSideSafe) {
        state.strafeSign = -state.strafeSign;
        sideMove = state.strafeSign * strafeDistance;
    } else {
        // Both lateral routes are unsafe. Stop feeding movement into the
        // obstruction and let the next think select a different approach.
        sideMove = 0.0f;
        forwardMove *= 0.35f;
    }

    // Low-health bots disengage instead of blindly trading damage at point
    // blank range. The retreat direction is checked independently for floor
    // and hull clearance while the bot keeps its aim on the enemy.
    const float maxHealth = bot->v.max_health > 1.0f ? bot->v.max_health : 100.0f;
    const bool criticallyWounded = bot->v.health <= maxHealth * 0.35f;
    if (criticallyWounded && horizontalDistance < 460.0f) {
        bool retreatBlocked = false;
        bool retreatSafe = false;
        TraceForwardAndFloor(bot, NormalizeAngle(viewAngles.y + 180.0f),
            retreatBlocked, retreatSafe);
        if (!retreatBlocked && retreatSafe) {
            forwardMove = -BOT_MOVE_SPEED * 0.78f;
        } else if (sideMove == 0.0f) {
            // If backing away is impossible, take whichever lateral escape
            // route remains safe rather than standing still under fire.
            if (!preferredSideBlocked && preferredSideSafe)
                sideMove = state.strafeSign * BOT_MOVE_SPEED * 0.72f;
            else if (!alternateSideBlocked && alternateSideSafe) {
                state.strafeSign = -state.strafeSign;
                sideMove = state.strafeSign * BOT_MOVE_SPEED * 0.72f;
            }
        }
    }

    // Judge the angle remaining after this tick's turn, not the stale angle
    // from before interpolation. Otherwise bots can begin firing while their
    // view is still visibly offset from the target.
    const float remainingPitchError = std::fabs(
        NormalizeAngle(desiredAngles.x - viewAngles.x));
    const float remainingYawError = std::fabs(
        NormalizeAngle(desiredAngles.y - viewAngles.y));
    const float aimError = remainingPitchError + remainingYawError;
    const float allowedError = 8.0f - skill * 0.8f;
    bool usingGaussCharge = false;
    bool gaussReleaseShot = false;
    CBasePlayer* botPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    CBasePlayerWeapon* activeWeapon = botPlayer ? botPlayer->m_pActiveItem : nullptr;
    const char* activeClass = activeWeapon && activeWeapon->pev && activeWeapon->pev->classname
        ? STRING(activeWeapon->pev->classname) : "";
    if (activeWeapon && !std::strcmp(activeClass, "weapon_gauss")) {
        const CombatSituation situation = AnalyzeCombatSituation(bot, enemy);
        if (situation.enemyCount >= 1 && HasLineOfSight(bot, enemy) &&
            now >= state.gaussNextCharge) {
        // Native Featureful Gauss uses a fixed 1.5s multiplayer charge;
        // its max-spin damage is implemented in gauss.cpp rather than JSON.
        const float chargeTime = 1.54f;
        if (state.gaussChargeStart <= 0.0f)
            state.gaussChargeStart = now;
        if (now - state.gaussChargeStart < chargeTime) {
            buttons |= IN_ATTACK2;
            usingGaussCharge = true;
        } else {
            // Releasing secondary fire discharges the accumulated shot.
            state.gaussChargeStart = 0.0f;
            state.gaussNextCharge = now + g_engfuncs.pfnRandomFloat(1.0f, 1.45f);
            buttons &= ~(IN_ATTACK | IN_ATTACK2);
            gaussReleaseShot = true;
        }
        } else if (state.gaussChargeStart > 0.0f) {
            // Losing the single-target firing solution cancels the charge safely.
            state.gaussChargeStart = 0.0f;
            state.gaussNextCharge = now + 0.5f;
        }
    } else if (state.gaussChargeStart > 0.0f) {
        state.gaussChargeStart = 0.0f;
        state.gaussNextCharge = now + 0.5f;
    }

    if (!usingGaussCharge && !gaussReleaseShot && (superMode || (distanceSquared < 1850.0f * 1850.0f &&
        aimError < allowedError + std::fabs(state.aimJitter)))) {
        // Fire through the normal weapon code; weapon spread and damage rules
        // remain authoritative and are not bypassed.
        buttons |= IN_ATTACK;
    }

    // If the bot is pressing into a wall while tracking a target, briefly
    // favor a lateral escape rather than repeatedly pushing forward.
    // Validate the actual movement vector, not just the direction the bot
    // is looking. This matters when retreating while keeping the enemy aimed.
    const float yawRadians = viewAngles.y * 0.01745329252f;
    const float moveX = std::cos(yawRadians) * forwardMove +
        std::sin(yawRadians) * sideMove;
    const float moveY = std::sin(yawRadians) * forwardMove -
        std::cos(yawRadians) * sideMove;
    const float movementYaw = (std::fabs(moveX) + std::fabs(moveY) > 1.0f)
        ? std::atan2(moveY, moveX) * 57.2957795f : viewAngles.y;
    bool blocked = false;
    bool safeFloor = false;
    TraceForwardAndFloor(bot, movementYaw, blocked, safeFloor);
    if (blocked) {
        forwardMove = 0.0f;
        // The primary forward route is blocked. Keep the previously checked
        // safe side route; never force a fixed strafe into unknown geometry.
        if (sideMove == 0.0f) {
            if (!preferredSideBlocked && preferredSideSafe)
                sideMove = state.strafeSign * BOT_MOVE_SPEED * 0.55f;
            else if (!alternateSideBlocked && alternateSideSafe) {
                state.strafeSign = -state.strafeSign;
                sideMove = state.strafeSign * BOT_MOVE_SPEED * 0.55f;
            }
        }
    } else if (!safeFloor) {
        // Fail closed at an unverified edge instead of carrying momentum
        // toward a drop. A retreating bot is checked along its rearward path.
        forwardMove = 0.0f;
        sideMove = 0.0f;
    }
}

// Weapon-specific combat handling. This deliberately drives the normal
// GoldSrc weapon input path: weapon cooldowns, ammo, damage and projectiles
// remain authoritative in each weapon implementation.
bool UpdateWeaponTactics(BotState& state, CBasePlayer* player, float now,
                         float distance, unsigned short& buttons,
                         float& forwardMove)
{
    if (!player || !player->m_pActiveItem || !player->m_pActiveItem->pev ||
        !player->m_pActiveItem->pev->classname || !state.enemy)
        return false;

    CBasePlayerWeapon* weapon = player->m_pActiveItem;
    const char* classname = STRING(weapon->pev->classname);
    if (!state.weaponTacticClass || std::strcmp(state.weaponTacticClass, classname) != 0) {
        state.weaponTacticClass = classname;
        // Randomize the first shot/burst so newly spawned bots do not fire in lockstep.
        state.weaponTacticNextFire = now + g_engfuncs.pfnRandomFloat(0.08f, 0.42f);
        state.weaponTacticReleaseAt = 0.0f;
        state.weaponTacticGrenadeCooking = false;
        state.weaponTacticSatchelPlaced = false;
    }

    float idealRange = 560.0f;
    float fireInterval = 0.0f;
    bool primary = true;
    bool special = false;

    if (!std::strcmp(classname, "weapon_shotgun")) {
        idealRange = 245.0f; fireInterval = 0.62f;
    } else if (!std::strcmp(classname, "weapon_9mmAR")) {
        idealRange = 560.0f; special = true;
    } else if (!std::strcmp(classname, "weapon_9mmhandgun")) {
        idealRange = 430.0f; fireInterval = 0.18f;
    } else if (!std::strcmp(classname, "weapon_357")) {
        idealRange = 650.0f; fireInterval = 0.48f;
    } else if (!std::strcmp(classname, "weapon_crossbow")) {
        idealRange = 850.0f; fireInterval = 0.92f;
    } else if (!std::strcmp(classname, "weapon_rpg")) {
        idealRange = 720.0f; fireInterval = 1.15f;
        const CombatSituation situation = AnalyzeCombatSituation(state.entity, state.enemy);
        if (distance < 360.0f || situation.friendlyNearTarget) {
            buttons &= ~IN_ATTACK;
            return true;
        }
    } else if (!std::strcmp(classname, "weapon_gauss")) {
        idealRange = 900.0f; fireInterval = 0.22f;
        // Gauss is controlled exclusively by the charge/release state machine.
        buttons &= ~IN_ATTACK;
        if (state.gaussChargeStart <= 0.0f && now < state.gaussNextCharge)
            buttons &= ~IN_ATTACK2;
        return true;
    } else if (!std::strcmp(classname, "weapon_ar2")) {
        idealRange = 650.0f;
        // The energy ball is a direct collision-kill projectile, not primarily
        // an area-damage grenade. Use it whenever ammo is available and let
        // AR2's native weapon cooldown control the actual firing cadence.
        const int energyAmmo = player->GetAmmoIndex("AR2grenades");
        if (energyAmmo >= 0 && player->m_rgAmmo[energyAmmo] > 0) {
            buttons &= ~IN_ATTACK;
            buttons |= IN_ATTACK2;
            return true;
        }
        fireInterval = 0.16f;
    } else if (!std::strcmp(classname, "weapon_tripmine")) {
        idealRange = 360.0f;
        // A tripmine is only useful when a BSP surface is actually in front
        // of the bot; never waste the mine by firing into open space.
        TraceResult surface;
        UTIL_TraceLine(state.entity->v.origin + state.entity->v.view_ofs,
            state.entity->v.origin + state.entity->v.view_ofs +
                Vector(std::cos(state.yaw * 0.01745329252f),
                       std::sin(state.yaw * 0.01745329252f), 0.0f) * 420.0f,
            ignore_monsters, state.entity, &surface);
        if (surface.flFraction >= 0.995f || !surface.pHit ||
            surface.pHit->v.solid != SOLID_BSP || distance < 240.0f || distance > 560.0f) {
            buttons &= ~IN_ATTACK;
            return true;
        }
        fireInterval = 2.0f;
    } else if (!std::strcmp(classname, "weapon_egon")) {
        idealRange = 420.0f; special = true;
    } else if (!std::strcmp(classname, "weapon_hornetgun")) {
        idealRange = 500.0f; special = true;
    } else if (!std::strcmp(classname, "weapon_displacer")) {
        idealRange = 720.0f; fireInterval = 0.85f;
    } else if (!std::strcmp(classname, "weapon_handgrenade")) {
        idealRange = 560.0f;
        // Cook briefly, then release to throw. Keep a long recovery window so
        // the bot does not waste its grenade stock in a single burst.
        buttons &= ~IN_ATTACK;
        if (!state.weaponTacticGrenadeCooking && now >= state.weaponTacticNextFire &&
            distance > 300.0f && distance < 900.0f) {
            state.weaponTacticGrenadeCooking = true;
            state.weaponTacticReleaseAt = now + 0.55f;
        }
        if (state.weaponTacticGrenadeCooking) {
            if (now < state.weaponTacticReleaseAt)
                buttons |= IN_ATTACK;
            else {
                state.weaponTacticGrenadeCooking = false;
                state.weaponTacticNextFire = now + 2.8f;
            }
        }
        primary = false;
    } else if (!std::strcmp(classname, "weapon_satchel")) {
        idealRange = 460.0f;
        buttons &= ~(IN_ATTACK | IN_ATTACK2);
        if (!state.weaponTacticSatchelPlaced && distance > 230.0f && distance < 700.0f &&
            now >= state.weaponTacticNextFire) {
            buttons |= IN_ATTACK;
            state.weaponTacticSatchelPlaced = true;
            state.weaponTacticNextFire = now + 0.65f;
        } else if (state.weaponTacticSatchelPlaced && distance < 360.0f &&
                   now >= state.weaponTacticNextFire) {
            buttons |= IN_ATTACK2;
            state.weaponTacticSatchelPlaced = false;
            state.weaponTacticNextFire = now + 1.0f;
        }
        primary = false;
    } else if (!std::strcmp(classname, "weapon_snark")) {
        idealRange = 520.0f; fireInterval = 1.25f;
        if (distance < 230.0f) {
            buttons &= ~IN_ATTACK;
            return true;
        }
    } else if (!std::strcmp(classname, "weapon_gravgun")) {
        idealRange = 190.0f;
        // Gravity Gun attacks physics objects, not player hitboxes. Hazard
        // response and nearby-prop interactions own its actual firing.
        buttons &= ~IN_ATTACK;
        return true;
    } else if (!std::strcmp(classname, "weapon_portalgun")) {
        buttons &= ~(IN_ATTACK | IN_ATTACK2);
        return true; // portal assault planner is the only firing controller
    } else if (!std::strcmp(classname, "weapon_gateofbabylon")) {
        idealRange = 620.0f;
        // Gate of Babylon requires secondary fire to deploy launch portals.
        // Once three portals are ready, primary fire launches bolts from them.
        const int portalCount = GunmodGateOfBabylon_GetBotSpawnerCount(player);
        buttons &= static_cast<unsigned short>(~(IN_ATTACK | IN_ATTACK2));
        if (now >= state.weaponTacticNextFire) {
            buttons |= portalCount < 3 ? IN_ATTACK2 : IN_ATTACK;
            state.weaponTacticNextFire = now +
                (portalCount < 3 ? 1.05f : 0.72f);
        }
        primary = false;
    } else if (!std::strcmp(classname, "weapon_big_cock")) {
        idealRange = 570.0f; fireInterval = 0.42f;
    } else {
        return false;
    }

    // Close-range weapons commit; precision weapons create distance. Keep
    // the existing collision/ledge planner as the final movement safety net.
    if (distance > idealRange + 140.0f)
        forwardMove = BOT_MOVE_SPEED * 0.68f;
    else if (distance < idealRange - 150.0f)
        forwardMove = -BOT_MOVE_SPEED * 0.48f;
    else
        forwardMove *= 0.35f;

    if (!primary)
        return true;

    if (special) {
        // Automatic weapons use short, controlled bursts rather than holding
        // fire indefinitely. The normal weapon code still sets their cadence.
        if (now >= state.weaponTacticNextFire) {
            buttons |= IN_ATTACK;
            state.weaponTacticNextFire = now + g_engfuncs.pfnRandomFloat(0.27f, 0.49f);
        } else {
            buttons &= ~IN_ATTACK;
        }
    } else if (fireInterval > 0.0f) {
        if (now >= state.weaponTacticNextFire) {
            buttons |= IN_ATTACK;
            state.weaponTacticNextFire = now + fireInterval *
                g_engfuncs.pfnRandomFloat(0.86f, 1.16f) +
                g_engfuncs.pfnRandomFloat(0.0f, 0.08f);
        } else {
            buttons &= ~IN_ATTACK;
        }
    }
    return true;
}

float WeaponDamageEstimate(const WeaponParameters& params, bool altMode) {
    const DamageInfoPatch damageInfo = params.fire.damageInfo.Get(altMode);
    if (!damageInfo.damage.has_value())
        return 0.0f;

    const SkillBasedValue& value = *damageInfo.damage;
    FloatRange range = 0.0f;
    if (value.type == SkillBasedValue::STRING && !value.skillVariable.empty()) {
        range = GetSkillValueRange(value.skillVariable.c_str());
    } else if (value.type == SkillBasedValue::COMMON) {
        range = value.easy;
    } else if (value.type == SkillBasedValue::DIFFICULTIES) {
        range = g_iSkillLevel >= SKILL_HARD ? value.hard :
            (g_iSkillLevel <= SKILL_EASY ? value.easy : value.medium);
    }
    return range.max > 0.0f ? (range.min + range.max) * 0.5f : 0.0f;
}

float WeaponAccuracyEstimate(const WeaponParameters::Fire& fire, bool altMode) {
    const WeaponSpread& spread = fire.spread;
    const WeaponSpread::RuleList& rules = spread.GetRuleList(altMode);
    if (rules.empty())
        return 0.02f;

    const WeaponSpreadRule& rule = rules[0];
    const Vector cone = spread.UsesDynamicInaccuracy(altMode)
        ? rule.GetDynamicSpread(spread.GetDefaultInaccuracy(altMode))
        : rule.GetStaticSpread();
    return std::max(0.0005f, (std::fabs(cone.x) + std::fabs(cone.y)) * 0.5f);
}

float EvaluateFireMode(const WeaponParameters& params, bool altMode) {
    const WeaponParameters::Fire& fire = params.fire;
    const float damage = WeaponDamageEstimate(params, altMode);
    const float accuracy = WeaponAccuracyEstimate(fire, altMode);
    const float cycle = std::max(0.04f, fire.cycleTime.Get(altMode));
    const float bullets = std::max(1, static_cast<int>(fire.bulletCount.Get(altMode)));
    const float range = std::max(256.0f, static_cast<float>(fire.bulletDistance.Get(altMode)));
    const float rangeFactor = std::min(1.5f, range / 2048.0f);
    const float configuredDamage = damage > 0.0f ? damage : 1.0f;
    const float precisionFactor = 1.0f / (1.0f + accuracy * 36.0f);
    return configuredDamage * bullets * precisionFactor * rangeFactor / cycle;
}

float WeaponPickupTier(const char* classname) {
    if (!classname)
        return 1.0f;
    if (!std::strcmp(classname, "weapon_gravgun") ||
        !std::strcmp(classname, "weapon_portalgun"))
        return 0.0f;
    if (!std::strcmp(classname, "weapon_ar2"))
        return 1.55f;
    if (!std::strcmp(classname, "weapon_gauss") ||
        !std::strcmp(classname, "weapon_rpg") ||
        !std::strcmp(classname, "weapon_egon") ||
        !std::strcmp(classname, "weapon_displacer"))
        return 1.35f;
    if (!std::strcmp(classname, "weapon_crossbow") ||
        !std::strcmp(classname, "weapon_big_cock"))
        return 1.20f;
    return 1.0f;
}

float EvaluateWeapon(const CBasePlayerWeapon* weapon, const CombatSituation& situation) {
    if (!weapon)
        return -1.0f;

    const WeaponParameters& params = weapon->MyParameters();
    const float priorityFactor = 1.0f + std::max(0, params.priority) * 0.015f;
    const float primaryScore = EvaluateFireMode(params, false);
    const float secondaryScore = EvaluateFireMode(params, true);
    float score = std::max(primaryScore, secondaryScore * 0.92f);

    const char* classname = weapon->pev && weapon->pev->classname
        ? STRING(weapon->pev->classname) : "";
    // CBot has no reliable tactical controller for these utility weapons.
    if (!std::strcmp(classname, "weapon_gravgun") ||
        !std::strcmp(classname, "weapon_portalgun"))
        return -1.0f;
    // Keep the crowbar as a last-resort melee weapon, not a default choice.
    if (!std::strcmp(classname, "weapon_crowbar"))
        return 0.18f;
    // These native weapons calculate their actual damage in weapon code,
    // outside WeaponParameters. Use the same skill variables as those classes
    // when no JSON damage override is exposed.
    if (!std::strcmp(classname, "weapon_rpg") &&
        WeaponDamageEstimate(params, false) <= 0.0f)
        score = std::max(score, GetSkillValue("plr_rpg") / 1.1f);
    if (!std::strcmp(classname, "weapon_gauss") &&
        WeaponDamageEstimate(params, true) <= 0.0f)
        score = std::max(score, GetSkillValue("plr_gauss_maxspin") / 1.5f);
    const bool clustered = situation.clusteredCount >= 3;
    const bool singleTarget = situation.enemyCount == 1;

    // Weapon-role modifiers are contextual, not fixed rankings. The base
    // damage/accuracy/cycle values still come from the live Featureful params.
    if (!std::strcmp(classname, "weapon_rpg")) {
        if (clustered)
            score *= 2.65f + std::min(1.0f, (situation.clusteredCount - 3) * 0.18f);
        else
            score *= 0.72f;
        if (situation.fastestEnemy > 260.0f)
            score *= 1.22f;
        if (situation.friendlyNearTarget)
            score *= 0.38f;
    } else if (!std::strcmp(classname, "weapon_gauss")) {
        if (singleTarget)
            score *= 2.35f;
        else if (situation.enemyCount > 1)
            score *= 0.68f;
        if (situation.targetDistance > 450.0f && situation.targetDistance < 1900.0f)
            score *= 1.18f;
        const float chargeTime = params.fire.chargeTime.Get(true);
        const float chargedFactor = params.fire.damageChargedFactor.Get(true).max;
        if (chargeTime > 0.0f && chargedFactor > 1.0f && singleTarget)
            score *= 1.35f;
    } else if (!std::strcmp(classname, "weapon_shotgun")) {
        if (situation.nearestDistance < 360.0f)
            score *= 1.65f;
        else if (situation.nearestDistance > 900.0f)
            score *= 0.72f;
    } else if (!std::strcmp(classname, "weapon_crossbow")) {
        if (singleTarget && situation.targetDistance > 500.0f)
            score *= 1.35f;
    } else if (!std::strcmp(classname, "weapon_portalgun")) {
        // Only portal specialists should value it as a combat mobility tool.
        // Non-specialists keep selecting conventional damage weapons.
        score = 0.35f;
    } else if (!std::strcmp(classname, "weapon_gateofbabylon")) {
        // Keep its ordinary score modest, but account for its native bolt
        // damage being implemented outside the generic weapon parameter table.
        score = std::max(score, 16.0f) * 0.55f;
    }

    // JSON-backed priority and fire parameters are sampled on every pass,
    // so changing a weapon template changes its next contextual score.
    return score * priorityFactor;
}

// Defined with the explicit runtime-mode policy below.
bool IsSinglePlayerServerOwnedNpcBot(const edict_t* bot);

void SelectBotWeapon(CBasePlayer* player, BotState& state, float now) {
    if (!player || now < state.nextWeaponEvaluation)
        return;
    state.nextWeaponEvaluation = now + 1.0f;

    // Single-player NPC companions intentionally have a one-weapon inventory.
    // Once they have collected a weapon, leave all other world weapons alone.
    if (IsSinglePlayerServerOwnedNpcBot(state.entity)) {
        for (int i = 0; i < MAX_WEAPONS; ++i) {
            if (player->m_rgpPlayerWeapons[i]) {
                state.pickupTarget = nullptr;
                return;
            }
        }
    }

    const CombatSituation situation = AnalyzeCombatSituation(state.entity, state.enemy);
    CBasePlayerWeapon* best = nullptr;
    float bestScore = -1.0f;
    const char* activeClass = player->m_pActiveItem && player->m_pActiveItem->pev &&
        player->m_pActiveItem->pev->classname
        ? STRING(player->m_pActiveItem->pev->classname) : "";
    const bool activeForbidden = !std::strcmp(activeClass, "weapon_gravgun") ||
        !std::strcmp(activeClass, "weapon_portalgun");
    float activeScore = player->m_pActiveItem && !activeForbidden
        ? EvaluateWeapon(player->m_pActiveItem, situation) *
            ((!state.superMode && IsPreferredWeapon(state, player->m_pActiveItem))
                ? (1.45f * state.hobbySkill) : 1.0f)
        : -1.0f;
    if (player->m_pActiveItem && player->m_pActiveItem->pev &&
        FClassnameIs(player->m_pActiveItem->pev, "weapon_gateofbabylon"))
        activeScore = !state.superMode &&
            state.hobbyWeapon == BOT_HOBBY_GATEOFBABYLON &&
            situation.targetDistance > 220.0f &&
            situation.targetDistance < 1800.0f ? 32.0f : activeScore;

    for (int i = 0; i < MAX_WEAPONS; ++i) {
        CBasePlayerWeapon* candidate = player->m_rgpPlayerWeapons[i];
        if (!candidate || !candidate->CanDeploy() || !candidate->IsUseable())
            continue;
        if (candidate->IsOutOfAmmo())
            continue;
        const char* candidateClass = candidate->pev && candidate->pev->classname
            ? STRING(candidate->pev->classname) : "";
        if (!std::strcmp(candidateClass, "weapon_gravgun") ||
            !std::strcmp(candidateClass, "weapon_portalgun"))
            continue;
        float score = EvaluateWeapon(candidate, situation) *
            ((!state.superMode && IsPreferredWeapon(state, candidate))
                ? (1.45f * state.hobbySkill) : 1.0f);
        // Controlled randomness gives bots different loadout preferences
        // without making weapon switching completely erratic.
        score *= g_engfuncs.pfnRandomFloat(0.82f, 1.18f);
        if (candidate->pev && FClassnameIs(candidate->pev, "weapon_gateofbabylon") &&
            !state.superMode && state.hobbyWeapon == BOT_HOBBY_GATEOFBABYLON &&
            situation.targetDistance > 220.0f &&
            situation.targetDistance < 1800.0f)
            score = 32.0f;
        if (score > bestScore) {
            bestScore = score;
            best = candidate;
        }
    }

    // Prefer a genuinely present world weapon over an inventory-only
    // upgrade. DefaultTouch is the engine's normal weapon pickup path.
    state.pickupTarget = nullptr;
    float bestPickupScore = activeScore * 1.45f;
    CBaseEntity* worldEntity = nullptr;
    while ((worldEntity = UTIL_FindEntityInSphere(worldEntity, state.entity->v.origin, 1200.0f)) != nullptr) {
        if (!worldEntity->pev || !worldEntity->pev->classname ||
            std::strncmp(STRING(worldEntity->pev->classname), "weapon_", 7) != 0)
            continue;
        CBasePlayerWeapon* worldWeapon = worldEntity->MyWeaponPointer();
        if (!worldWeapon || worldWeapon->m_pPlayer || !worldWeapon->CanShowObjectHint() ||
            worldWeapon->IsLockedByMaster())
            continue;
        const char* worldClass = STRING(worldWeapon->pev->classname);
        if (!std::strcmp(worldClass, "weapon_gravgun") ||
            !std::strcmp(worldClass, "weapon_portalgun"))
            continue;
        // Every bot may collect useful weapons. A matching specialty only
        // adds a preference bonus; it never blocks other weapon pickups.
        const float distance = std::sqrt(DistanceSquared(state.entity->v.origin, worldEntity->pev->origin));
        const float hobbyFactor = (!state.superMode && IsPreferredWeapon(state, worldWeapon))
            ? (2.05f * state.hobbySkill) : 1.0f;
        const float score = EvaluateWeapon(worldWeapon, situation) *
            WeaponPickupTier(worldClass) * hobbyFactor / (1.0f + distance / 900.0f);
        if (score > bestPickupScore) {
            bestPickupScore = score;
            state.pickupTarget = worldEntity->edict();
        }
    }

    // Require a meaningful advantage before switching to prevent weapon
    // oscillation when two JSON-configured weapons have similar scores.
    const float switchMargin = state.superMode ? 1.12f : 1.08f;
    if (best && best != player->m_pActiveItem &&
        bestScore > std::max(0.0f, activeScore) * switchMargin) {
        player->SwitchWeapon(best);
    }
}

bool UpdatePickupMovement(BotState& state, CBasePlayer* player, float now,
                          float& forwardMove, float& sideMove,
                          unsigned short& buttons, Vector& viewAngles) {
    edict_t* target = state.pickupTarget;
    if (!target || target->free || !target->pvPrivateData || !target->v.classname)
        return false;
    CBaseEntity* pickupEntity = CBaseEntity::Instance(&target->v);
    CBasePlayerWeapon* weapon = pickupEntity ? pickupEntity->MyWeaponPointer() : nullptr;
    if (!weapon || weapon->m_pPlayer || !weapon->CanShowObjectHint() || weapon->IsLockedByMaster()) {
        state.pickupTarget = nullptr;
        return false;
    }

    const Vector delta = target->v.origin - state.entity->v.origin;
    const float distance = delta.Length();
    if (distance <= 56.0f) {
        weapon->DefaultTouch(player);
        state.pickupTarget = nullptr;
        state.nextWeaponEvaluation = now;
        return false;
    }

    TraceResult visibility;
    const Vector start = state.entity->v.origin + state.entity->v.view_ofs;
    const Vector end = target->v.origin;
    g_engfuncs.pfnTraceLine(&start.x, &end.x, dont_ignore_monsters, state.entity, &visibility);
    if (visibility.flFraction < 0.90f && visibility.pHit != target) {
        state.pickupTarget = nullptr;
        return false;
    }

    Vector desiredAngles;
    g_engfuncs.pfnVecToAngles(&delta.x, &desiredAngles.x);
    desiredAngles.x = -desiredAngles.x;
    desiredAngles.z = 0.0f;
    viewAngles.x = desiredAngles.x;
    viewAngles.y = desiredAngles.y;
    viewAngles.z = 0.0f;
    state.yaw = desiredAngles.y;

    bool blocked = false;
    bool safeFloor = false;
    TraceForwardAndFloor(state.entity, viewAngles.y, blocked, safeFloor);
    if (blocked || !safeFloor) {
        state.pickupTarget = nullptr;
        return false;
    }
    forwardMove = std::min(BOT_MOVE_SPEED * 0.78f, distance * 0.7f);
    sideMove = 0.0f;
    buttons = 0;
    return true;
}


CBasePlayerWeapon* FindBotWeapon(CBasePlayer* player, const char* classname)
{
    if (!player || !classname)
        return nullptr;
    for (int i = 0; i < MAX_WEAPONS; ++i)
    {
        CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
        if (weapon && weapon->pev && weapon->pev->classname &&
            !std::strcmp(STRING(weapon->pev->classname), classname))
            return weapon;
    }
    return nullptr;
}

bool FindPortalWall(edict_t* bot, edict_t* enemy, bool bluePortal,
                     Vector& aimAngles, Vector& hitPoint)
{
    if (!bot || !enemy)
        return false;
    const Vector start = bot->v.origin + bot->v.view_ofs;
    const Vector target = enemy->v.origin + enemy->v.view_ofs * 0.55f;

    // Orange is the entrance: place it on the floor immediately beside the
    // bot. A slightly forward-tilted shot keeps the floor portal's local up
    // aligned with the direction in which the bot will run into it.
    if (!bluePortal)
    {
        if (!(bot->v.flags & FL_ONGROUND))
            return false;
        const Vector toEnemy = target - start;
        const float yaw = std::atan2(toEnemy.y, toEnemy.x) * 57.2957795f;
        aimAngles = Vector(72.0f, yaw, 0.0f);
        const float pitchRad = 72.0f * 0.01745329252f;
        const float yawRad = yaw * 0.01745329252f;
        const Vector direction(
            std::cos(pitchRad) * std::cos(yawRad),
            std::cos(pitchRad) * std::sin(yawRad),
            -std::sin(pitchRad));
        TraceResult floor;
        UTIL_TraceLine(start, start + direction * 160.0f,
            dont_ignore_monsters, bot, &floor);
        if (floor.fStartSolid || floor.flFraction >= 0.995f ||
            !floor.pHit || floor.pHit->v.solid != SOLID_BSP ||
            floor.vecPlaneNormal.z < 0.65f)
            return false;
        const float horizontalOffset = std::sqrt(
            (floor.vecEndPos.x - bot->v.origin.x) * (floor.vecEndPos.x - bot->v.origin.x) +
            (floor.vecEndPos.y - bot->v.origin.y) * (floor.vecEndPos.y - bot->v.origin.y));
        const float floorHeight = bot->v.origin.z - floor.vecEndPos.z;
        if (horizontalOffset > 72.0f || floorHeight < -12.0f || floorHeight > 64.0f)
            return false;
        hitPoint = floor.vecEndPos;
        return true;
    }

    // Blue is the destination portal: find a vertical wall beside the enemy
    // and place its center approximately 200 units above the foot of that wall.
    Vector toEnemy = target - start;
    const float targetDistance = std::sqrt(toEnemy.x * toEnemy.x + toEnemy.y * toEnemy.y);
    if (targetDistance < 1.0f)
        return false;
    const float baseYaw = std::atan2(toEnemy.y, toEnemy.x);
    static const float yawOffsets[] = {
        0.0f, -18.0f, 18.0f, -36.0f, 36.0f, -58.0f, 58.0f,
        -82.0f, 82.0f, -112.0f, 112.0f, 150.0f, -150.0f
    };
    static const float pitchOffsets[] = {
        -42.0f, -30.0f, -18.0f, -8.0f, 0.0f, 8.0f, 18.0f, 30.0f, 42.0f
    };

    float bestScore = 1.0e30f;
    bool found = false;
    for (unsigned int yi = 0; yi < sizeof(yawOffsets) / sizeof(yawOffsets[0]); ++yi)
    {
        for (unsigned int pi = 0; pi < sizeof(pitchOffsets) / sizeof(pitchOffsets[0]); ++pi)
        {
            const float yaw = baseYaw + yawOffsets[yi] * 0.01745329252f;
            const float pitch = pitchOffsets[pi] * 0.01745329252f;
            const float cp = std::cos(pitch);
            const Vector direction(cp * std::cos(yaw), cp * std::sin(yaw), -std::sin(pitch));
            TraceResult trace;
            UTIL_TraceLine(start, start + direction * 1800.0f,
                dont_ignore_monsters, bot, &trace);
            if (trace.fStartSolid || trace.flFraction >= 0.995f || !trace.pHit ||
                trace.pHit->v.solid != SOLID_BSP)
                continue;

            const float normalVertical = std::fabs(trace.vecPlaneNormal.z);
            if (normalVertical > 0.42f)
                continue;
            const Vector fromEnemy = trace.vecEndPos - enemy->v.origin;
            const float enemyDistance = fromEnemy.Length();
            const float horizontalDistance = std::sqrt(
                fromEnemy.x * fromEnemy.x + fromEnemy.y * fromEnemy.y);
            if (enemyDistance < 72.0f || enemyDistance > 460.0f ||
                horizontalDistance > 420.0f)
                continue;

            TraceResult wallFoot;
            const Vector footStart = trace.vecEndPos + Vector(0, 0, 8);
            const Vector footEnd = trace.vecEndPos - Vector(0, 0, 640);
            UTIL_TraceLine(footStart, footEnd, ignore_monsters, bot, &wallFoot);
            if (wallFoot.fStartSolid || wallFoot.flFraction >= 0.995f ||
                !wallFoot.pHit || wallFoot.pHit->v.solid != SOLID_BSP ||
                wallFoot.vecPlaneNormal.z < 0.65f)
                continue;
            const float heightFromFoot = trace.vecEndPos.z - wallFoot.vecEndPos.z;
            if (heightFromFoot < 145.0f || heightFromFoot > 255.0f)
                continue;

            Vector targetDirection = target - trace.vecEndPos;
            const float targetLength = targetDirection.Length();
            if (targetLength < 1.0f)
                continue;
            targetDirection = targetDirection / targetLength;
            const float facing = Dot(trace.vecPlaneNormal, targetDirection);
            if (facing < 0.10f)
                continue;

            TraceResult targetSight;
            const Vector exitSide = trace.vecEndPos + trace.vecPlaneNormal * 48.0f;
            UTIL_TraceLine(exitSide, target, dont_ignore_monsters, bot, &targetSight);
            if (targetSight.flFraction < 0.98f && targetSight.pHit != enemy)
                continue;

            const float score = horizontalDistance * 1.2f +
                std::fabs(heightFromFoot - 200.0f) * 2.4f +
                std::fabs(yawOffsets[yi]) * 1.5f +
                std::fabs(pitchOffsets[pi]) * 0.8f -
                facing * 90.0f;
            if (!found || score < bestScore)
            {
                found = true;
                bestScore = score;
                hitPoint = trace.vecEndPos;
                Vector directionToHit = trace.vecEndPos - start;
                g_engfuncs.pfnVecToAngles(&directionToHit.x, &aimAngles.x);
                aimAngles.x = -aimAngles.x;
                aimAngles.z = 0.0f;
            }
        }
    }
    return found;
}

bool PredictPortalPlaneCrossing(edict_t* bot, const Vector& portalOrigin,
                                const Vector& portalNormal, Vector& crossingPoint,
                                Vector& crossingVelocity, float& crossingTime)
{
    if (!bot)
        return false;
    float gravity = CVAR_GET_FLOAT("sv_gravity");
    if (gravity < 1.0f)
        gravity = 800.0f;
    gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;

    const Vector hullCenterOffset = (bot->v.mins + bot->v.maxs) * 0.5f;
    const Vector center = bot->v.origin + hullCenterOffset;
    Vector previous = center;
    float previousDistance = Dot(previous - portalOrigin, portalNormal);
    if (previousDistance < 12.0f)
        return false;

    for (float t = 0.06f; t <= 1.35f; t += 0.06f)
    {
        Vector point = center + bot->v.velocity * t;
        point.z -= 0.5f * gravity * t * t;
        const float distance = Dot(point - portalOrigin, portalNormal);
        if (previousDistance > 0.0f && distance <= 0.0f)
        {
            const float denominator = previousDistance - distance;
            const float fraction = denominator > 0.001f
                ? previousDistance / denominator : 0.0f;
            crossingPoint = previous + (point - previous) * fraction;
            crossingTime = t - 0.06f + 0.06f * fraction;
            crossingVelocity = bot->v.velocity;
            crossingVelocity.z -= gravity * crossingTime;

            // Approximate the portal aperture conservatively. Exact hull
            // clearance and orientation are checked again by the portal code.
            const Vector relative = crossingPoint - portalOrigin;
            const Vector tangent = relative - portalNormal * Dot(relative, portalNormal);
            if (tangent.Length() > 48.0f || Dot(crossingVelocity, portalNormal) >= -20.0f)
                return false;
            return true;
        }
        previous = point;
        previousDistance = distance;
    }
    return false;
}

bool PredictPortalLanding(edict_t* bot, const Vector& origin,
                          const Vector& velocity, Vector& landing)
{
    if (!bot)
        return false;
    float gravity = CVAR_GET_FLOAT("sv_gravity");
    if (gravity < 1.0f)
        gravity = 800.0f;
    gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;

    Vector previous = origin;
    for (float t = 0.10f; t <= 1.30f; t += 0.10f)
    {
        Vector point = origin + velocity * t;
        point.z -= 0.5f * gravity * t * t;
        TraceResult path;
        UTIL_TraceHull(previous, point, ignore_monsters, 1, bot, &path);
        if (path.fStartSolid || path.fAllSolid)
            return false;
        if (path.flFraction < 0.995f)
        {
            if (path.vecPlaneNormal[2] < 0.58f)
                return false;
            landing = path.vecEndPos;
            return true;
        }

        const Vector floorStart = point + Vector(0, 0, 28);
        const Vector floorEnd = point - Vector(0, 0, 190);
        TraceResult floor;
        UTIL_TraceLine(floorStart, floorEnd, dont_ignore_monsters, bot, &floor);
        if (floor.flFraction < 0.98f && floor.vecPlaneNormal[2] >= 0.58f)
        {
            const float drop = point.z - floor.vecEndPos.z;
            if (drop >= -12.0f && drop <= MaxSafeFallDrop(bot, velocity.z))
            {
                landing = floor.vecEndPos;
                return true;
            }
        }
        previous = point;
    }
    return false;
}

void ResetPortalAssault(BotState& state)
{
    if (state.entity && !state.entity->free && state.entity->pvPrivateData) {
        CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&state.entity->v);
        if (player)
            GunmodPortalGun_ClearBotPortals(player);
    }
    state.portalStage = 0;
    state.portalCrowbarThrows = 0;
    state.portalTeleportSerial = 0;
    state.portalPreviousBlueSerial = 0;
    state.portalPreviousOrangeSerial = 0;
    state.portalDeadline = 0.0f;
    state.portalRetryAfter = gpGlobals ? gpGlobals->time + 2.4f : 0.0f;
    state.portalCrowbarNextThrow = 0.0f;
    state.portalTarget = nullptr;
}

bool TryRecoverThrownCrowbar(CBasePlayer* player, edict_t* bot)
{
    if (!player || !bot)
        return false;

    // A thrown crowbar becomes a world pickup when it hits something.
    // Do not call DefaultTouch merely because the pickup is somewhere within
    // the old 900-unit search radius: DefaultTouch bypasses normal touch
    // distance checks and instantly puts the weapon back in the bot's
    // inventory, making it look as though the bot never threw it.
    const float pickupReach = 48.0f;
    const float pickupReachSquared = pickupReach * pickupReach;
    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityInSphere(entity, bot->v.origin, 900.0f)) != nullptr)
    {
        if (!entity->pev || !entity->pev->classname ||
            std::strcmp(STRING(entity->pev->classname), "weapon_crowbar") != 0)
            continue;

        if (DistanceSquared(entity->pev->origin, bot->v.origin) > pickupReachSquared)
            continue;

        CBasePlayerWeapon* weapon = entity->MyWeaponPointer();
        if (!weapon || weapon->m_pPlayer || !weapon->CanShowObjectHint())
            continue;

        weapon->DefaultTouch(player);
        return FindBotWeapon(player, "weapon_crowbar") != nullptr;
    }
    return false;
}

// A portal assault is a real weapon-driven maneuver: the bot fires both
// portals at BSP surfaces, predicts the transformed exit trajectory, walks
// into the entry portal, then transitions into a crowbar execution routine.
bool UpdateCrowbarCombat(BotState& state, CBasePlayer* player, float now,
                         float& forwardMove, float& sideMove,
                         unsigned short& buttons, Vector& viewAngles)
{
    if (!player || !state.enemy || state.enemy->free ||
        (state.enemy->v.flags & FL_NOTARGET) ||
        state.enemy->v.deadflag != DEAD_NO || state.enemy->v.health <= 0.0f)
        return false;

    // Human survivors should not switch to melee and charge an infected player.
    if (GunmodZombie_IsActive() && !GunmodZombie_IsPlayerZombie(player) &&
        (state.enemy->v.flags & (FL_CLIENT | FL_FAKECLIENT)))
    {
        CBasePlayer* enemyPlayer =
            (CBasePlayer*)CBasePlayer::Instance(&state.enemy->v);
        if (enemyPlayer && GunmodZombie_IsPlayerZombie(enemyPlayer))
            return false;
    }

    CBasePlayerWeapon* crowbar = FindBotWeapon(player, "weapon_crowbar");
    // Do not switch to the crowbar merely because an enemy is nearby when
    // any usable firearm or other combat weapon is available.
    for (int i = 0; i < MAX_WEAPONS; ++i) {
        CBasePlayerWeapon* alternative = player->m_rgpPlayerWeapons[i];
        if (!alternative || alternative == crowbar || !alternative->CanDeploy() ||
            !alternative->IsUseable() || alternative->IsOutOfAmmo() ||
            !alternative->pev || !alternative->pev->classname)
            continue;
        const char* alternativeClass = STRING(alternative->pev->classname);
        if (std::strcmp(alternativeClass, "weapon_gravgun") != 0 &&
            std::strcmp(alternativeClass, "weapon_portalgun") != 0)
            return false;
    }
    CBaseEntity* projectile = nullptr;
    bool crowbarInFlight = false;
    while ((projectile = UTIL_FindEntityInSphere(projectile, state.entity->v.origin, 900.0f)) != nullptr) {
        if (projectile->pev && projectile->pev->classname &&
            !std::strcmp(STRING(projectile->pev->classname), "flying_crowbar") &&
            projectile->pev->owner == state.entity) {
            crowbarInFlight = true;
            break;
        }
    }

    const float distance = std::sqrt(
        DistanceSquared(state.entity->v.origin, state.enemy->v.origin));

    // Infection-role movement is handled by the final role-aware controller:
    // infected Bots close continuously for a claw hit, while survivors keep
    // their firearm spacing and retreat. Do not start a crowbar throw here.
    if (GunmodZombie_IsActive() && GunmodZombie_IsPlayerZombie(player))
    {
        buttons = 0;
        sideMove = 0.0f;
        forwardMove = distance > 80.0f ? BOT_ZOMBIE_SPRINT_SPEED : 0.0f;
        if (distance <= 80.0f)
            buttons |= IN_ATTACK;
        return true;
    }

    // Crowbar is a last-resort melee switch, not a general pursuit weapon.
    // Ranged weapons remain in control beyond immediate melee reach.
    if (distance > 96.0f) {
        if (player->m_pActiveItem == crowbar) {
            player->SwitchToBestWeapon();
            if (player->m_pActiveItem != crowbar) {
                buttons = 0;
                return true;
            }
            // Preserve legacy non-Infection crowbar behavior. Infection-role
            // pursuit is handled by the guarded branch above.
            buttons = 0;
            return true;
        }
        return false;
    }

    const Vector target = state.enemy->v.origin + state.enemy->v.view_ofs * 0.72f;
    const Vector delta = target - (state.entity->v.origin + state.entity->v.view_ofs);
    Vector aim;
    g_engfuncs.pfnVecToAngles(&delta.x, &aim.x);
    aim.x = -aim.x;
    aim.z = 0.0f;
    viewAngles = aim;
    state.yaw = aim.y;
    sideMove = 0.0f;

    if (!crowbar) {
        // Throwing removes the inventory weapon. Wait for its flying entity
        // to hit something and create the recoverable weapon_crowbar pickup.
        TryRecoverThrownCrowbar(player, state.entity);
        if (FindBotWeapon(player, "weapon_crowbar"))
            return true;
        if (crowbarInFlight) {
            forwardMove = distance > 115.0f ? BOT_MOVE_SPEED * 0.72f : 0.0f;
            buttons = 0;
            return true;
        }
        return false;
    }

    if (player->m_pActiveItem != crowbar) {
        player->SwitchWeapon(crowbar);
        forwardMove = 0.0f;
        buttons = 0;
        return true;
    }

    // Do not inherit the generic gun's retreat band: the crowbar is a
    // committed close-range weapon and must close distance continuously.
    if (distance > 100.0f) {
        // Throw at useful midrange instead of requiring near-melee distance.
        forwardMove = distance > 260.0f ? 145.0f : 55.0f;
        buttons = 0;
        if (now >= state.portalCrowbarNextThrow) {
            GunmodCrowbarSecondaryAttack(player, crowbar);
            state.portalCrowbarNextThrow = now + g_engfuncs.pfnRandomFloat(1.05f, 1.55f);
        }
    } else if (distance > 76.0f) {
        forwardMove = 48.0f;
        buttons = 0;
    } else {
        forwardMove = 0.0f;
        buttons = IN_ATTACK; // ordinary melee only at actual melee range
    }
    return true;
}

bool UpdateHazardResponse(BotState& state, CBasePlayer* player, float now,
                          float& forwardMove, float& sideMove,
                          unsigned short& buttons, Vector& viewAngles)
{
    if (!player || !state.entity)
        return false;

    CBaseEntity* threat = nullptr;
    edict_t* bestHazard = nullptr;
    float bestThreat = 1.0e30f;
    const Vector botCenter = state.entity->v.origin + Vector(0, 0, 28);
    while ((threat = UTIL_FindEntityInSphere(threat, state.entity->v.origin, 850.0f)) != nullptr) {
        if (!threat->pev || !threat->pev->classname || threat->edict() == state.entity)
            continue;
        const char* classname = STRING(threat->pev->classname);
        const bool rocket = !std::strcmp(classname, "rpg_rocket");
        const bool propBarrel = !std::strcmp(classname, "prop");
        if (!rocket && !propBarrel)
            continue;

        const Vector relative = botCenter - threat->pev->origin;
        const float distance = relative.Length();
        const float speed = threat->pev->velocity.Length();
        if (distance < 1.0f || speed < (rocket ? 80.0f : 190.0f))
            continue;
        const Vector direction = threat->pev->velocity / speed;
        const float closing = Dot(direction, relative / distance);
        if (closing < (rocket ? 0.12f : 0.35f))
            continue;
        const float timeToClosest = ClampFloat(Dot(relative, threat->pev->velocity) /
            (speed * speed), 0.0f, 1.15f);
        const Vector closest = threat->pev->origin + threat->pev->velocity * timeToClosest;
        const float missDistance = (botCenter - closest).Length();
        const float dangerRadius = rocket ? 125.0f : 92.0f;
        if (missDistance > dangerRadius)
            continue;
        const float score = timeToClosest * 500.0f + missDistance + distance * 0.08f;
        if (score < bestThreat) {
            bestThreat = score;
            // Keep the edict with the best projected collision course.
            bestHazard = threat->edict();
        }
    }

    edict_t* hazard = bestHazard;
    if (!hazard || hazard->free || !hazard->v.classname)
        return false;
    const char* hazardClass = STRING(hazard->v.classname);
    if (std::strcmp(hazardClass, "rpg_rocket") != 0 &&
        std::strcmp(hazardClass, "prop") != 0)
        return false;
    const Vector relative = botCenter - hazard->v.origin;
    const float distance = relative.Length();
    const Vector velocity = hazard->v.velocity;
    const float speed = velocity.Length();
    if (speed < 1.0f || Dot(velocity / speed, relative / std::max(1.0f, distance)) < 0.1f) {
        return false;
    }

    // CBot deliberately does not operate the Gravity Gun. Evade the
    // incoming threat with movement instead of switching to a utility weapon.
    // Make an immediate lateral escape, biased away
    // from the incoming trajectory rather than continuing the current duel.
    Vector escape(-velocity.y, velocity.x, 0.0f);
    if (escape.Length() < 1.0f)
        escape = Vector(-relative.x, -relative.y, 0.0f);
    escape = escape.Normalize();
    const Vector away = Vector(state.entity->v.origin.x - hazard->v.origin.x,
        state.entity->v.origin.y - hazard->v.origin.y, 0.0f);
    if (Dot(escape, away) < 0.0f)
        escape = escape * -1.0f;
    const float escapeYaw = std::atan2(escape.y, escape.x) * 57.2957795f;
    bool blocked = false, safeFloor = false;
    TraceForwardAndFloor(state.entity, escapeYaw, blocked, safeFloor);
    if (blocked || !safeFloor) {
        escape = escape * -1.0f;
        const float alternateYaw = std::atan2(escape.y, escape.x) * 57.2957795f;
        TraceForwardAndFloor(state.entity, alternateYaw, blocked, safeFloor);
        if (blocked || !safeFloor) {
            escape = away.Normalize();
        }
    }
    viewAngles.y = std::atan2(escape.y, escape.x) * 57.2957795f;
    viewAngles.x = 0.0f;
    viewAngles.z = 0.0f;
    state.yaw = viewAngles.y;
    forwardMove = BOT_MOVE_SPEED;
    sideMove = 0.0f;
    buttons = (state.entity->v.flags & FL_ONGROUND) ? IN_JUMP : 0;
    return true;
}

bool UpdatePortalAssault(BotState& state, CBasePlayer* player, float now,
                         float& forwardMove, float& sideMove,
                         unsigned short& buttons, Vector& viewAngles)
{
    // Portal assault is intentionally unavailable to Co-op Bots, even if a
    // stale inventory or state snapshot still contains a portal specialist.
    if (IsCoopModeActive()) {
        if (state.portalStage)
            ResetPortalAssault(state);
        return false;
    }

    edict_t* bot = state.entity;
    edict_t* enemy = state.enemy;
    if (!bot || !player || !enemy || enemy->free ||
        (enemy->v.flags & FL_NOTARGET) ||
        enemy->v.deadflag != DEAD_NO || enemy->v.health <= 0.0f)
    {
        if (state.portalStage)
            ResetPortalAssault(state);
        return false;
    }

    if (state.portalTarget != enemy)
    {
        ResetPortalAssault(state);
        state.portalTarget = enemy;
    }

    const float enemyDistance = std::sqrt(DistanceSquared(bot->v.origin, enemy->v.origin));
    CBasePlayerWeapon* portalWeapon = FindBotWeapon(player, "weapon_portalgun");
    if (!portalWeapon)
    {
        ResetPortalAssault(state);
        return false;
    }

    // Keep the portal gun equipped throughout portal placement and traversal.
    // Hazard responses may temporarily switch to the Gravity Gun; restore the
    // portal weapon before issuing another portal attack or entry command.
    if (state.portalStage > 0 && state.portalStage < 6 &&
        player->m_pActiveItem != portalWeapon) {
        player->SwitchWeapon(portalWeapon);
        forwardMove = 0.0f;
        sideMove = 0.0f;
        buttons = 0;
        return true;
    }

    if (state.portalStage == 0)
    {
        if (state.hobbyWeapon != BOT_HOBBY_PORTALGUN ||
            now < state.portalRetryAfter || enemyDistance < 520.0f)
            return false;
        state.portalStage = 1;
        state.portalDeadline = now + 1.8f;
    }

    Vector blueOrigin, blueNormal, orangeOrigin, orangeNormal;
    bool bluePlaced = false;
    bool orangePlaced = false;
    if (!GunmodPortalGun_GetBotPortalState(player, blueOrigin, blueNormal, bluePlaced,
            orangeOrigin, orangeNormal, orangePlaced))
    {
        ResetPortalAssault(state);
        return false;
    }

    if (state.portalStage == 1 || state.portalStage == 2)
    {
        if (now > state.portalDeadline)
        {
            ResetPortalAssault(state);
            return false;
        }
        if (player->m_pActiveItem != portalWeapon)
        {
            player->SwitchWeapon(portalWeapon);
            forwardMove = 0.0f;
            sideMove = 0.0f;
            buttons = 0;
            return true;
        }
        Vector shotAngles;
        Vector wallPoint;
        const bool blueShot = state.portalStage == 1;
        if (!FindPortalWall(bot, enemy, blueShot, shotAngles, wallPoint))
        {
            ResetPortalAssault(state);
            return false;
        }
        viewAngles = shotAngles;
        // Record the weapon's fire generation before issuing input. This
        // distinguishes a newly fired portal from an old portal that happens
        // to remain mounted at the same coordinates.
        if (blueShot) {
            state.portalPreviousBlueSerial = GunmodPortalGun_GetBotPortalFireSerial(player, 0);
        } else {
            state.portalPreviousOrangeSerial = GunmodPortalGun_GetBotPortalFireSerial(player, 1);
            // From this point onward, any serial increment is proof that the
            // bot has actually crossed its newly fired orange entrance.
            state.portalTeleportSerial = GunmodPortalGun_GetBotTeleportSerial(player);
        }
        buttons = blueShot ? IN_ATTACK : IN_ATTACK2;
        state.portalDeadline = now + 1.8f;
        state.portalStage = blueShot ? 11 : 21;
        return true;
    }

    if (state.portalStage == 11)
    {
        // Wait for the projectile to mount without inheriting combat fire input.
        buttons = 0;
        forwardMove = 0.0f;
        sideMove = 0.0f;
        const unsigned int blueFireSerial =
            GunmodPortalGun_GetBotPortalFireSerial(player, 0);
        if (blueFireSerial != state.portalPreviousBlueSerial) {
            if (bluePlaced)
                state.portalStage = 2;
            else if (now > state.portalDeadline) {
                ResetPortalAssault(state);
                return false;
            } else {
                return true; // The new projectile is still travelling.
            }
        } else if (now > state.portalDeadline) {
            ResetPortalAssault(state);
            return false;
        } else {
            // The weapon may have rejected the first input because its attack
            // cooldown had not elapsed. Retry until a projectile is actually fired.
            Vector retryAngles, retryPoint;
            if (FindPortalWall(bot, enemy, true, retryAngles, retryPoint)) {
                viewAngles = retryAngles;
                buttons = IN_ATTACK;
            }
            return true;
        }
    }
    if (state.portalStage == 21)
    {
        // Same guard while the orange projectile is mounting.
        buttons = 0;
        forwardMove = 0.0f;
        sideMove = 0.0f;
        const unsigned int orangeFireSerial =
            GunmodPortalGun_GetBotPortalFireSerial(player, 1);
        if (orangeFireSerial != state.portalPreviousOrangeSerial) {
            if (orangePlaced)
                state.portalStage = 3;
            else if (now > state.portalDeadline) {
                ResetPortalAssault(state);
                return false;
            } else {
                return true; // The new projectile is still travelling.
            }
        } else if (now > state.portalDeadline) {
            ResetPortalAssault(state);
            return false;
        } else {
            Vector retryAngles, retryPoint;
            if (FindPortalWall(bot, enemy, false, retryAngles, retryPoint)) {
                viewAngles = retryAngles;
                buttons = IN_ATTACK2;
            }
            return true;
        }
    }

    if (state.portalStage == 3)
    {
        if (GunmodPortalGun_GetBotTeleportSerial(player) != state.portalTeleportSerial) {
            // The bot can fall through the newly mounted floor portal while
            // the AI is waiting for placement confirmation.
            GunmodPortalGun_ClearBotPortals(player);
            state.portalStage = 6;
        } else {
        Vector entryForward;
        Vector entryVelocity;
        if (!(bot->v.flags & FL_ONGROUND))
        {
            Vector crossingPoint;
            float crossingTime = 0.0f;
            if (!PredictPortalPlaneCrossing(bot, orangeOrigin, orangeNormal,
                    crossingPoint, entryVelocity, crossingTime))
            {
                ResetPortalAssault(state);
                return false;
            }
            entryForward = entryVelocity;
            if (entryForward.Length() < 1.0f)
            {
                ResetPortalAssault(state);
                return false;
            }
            entryForward = entryForward.Normalize();
        }
        else
        {
            UTIL_MakeVectors(Vector(0.0f, bot->v.v_angle.y, 0.0f));
            entryForward = gpGlobals->v_forward;
            entryForward.z = 0.0f;
            if (entryForward.Length() < 1.0f)
                entryForward = Vector(1.0f, 0.0f, 0.0f);
            entryForward = entryForward.Normalize();
            entryVelocity = entryForward * 110.0f;
        }

        Vector exitVelocity;
        Vector exitForward;
        Vector predictedExit;
        Vector predictedLanding;
        if (!GunmodPortalGun_PredictBotExit(player, entryVelocity, entryForward,
                predictedExit, exitVelocity, exitForward) ||
            DistanceSquared(predictedExit, enemy->v.origin) > 1150.0f * 1150.0f ||
            !PredictPortalLanding(bot, predictedExit, exitVelocity,
                predictedLanding) ||
            DistanceSquared(predictedLanding, enemy->v.origin) > 1250.0f * 1250.0f)
        {
            ResetPortalAssault(state);
            return false;
        }

        // Do not commit to a portal route if its predicted exit has no clear
        // sightline to the target; the bot would emerge facing a dead end.
        TraceResult exitSight;
        UTIL_TraceLine(predictedExit + Vector(0, 0, 30),
            enemy->v.origin + enemy->v.view_ofs * 0.55f,
            dont_ignore_monsters, bot, &exitSight);
        if (exitSight.flFraction < 0.98f && exitSight.pHit != enemy)
        {
            ResetPortalAssault(state);
            return false;
        }
        state.portalEntryOrigin = orangeOrigin;
        state.portalStage = 4;
        state.portalDeadline = now + 5.0f;
        }
    }

    if (state.portalStage == 4)
    {
        if (GunmodPortalGun_GetBotTeleportSerial(player) != state.portalTeleportSerial) {
            GunmodPortalGun_ClearBotPortals(player);
            state.portalStage = 6;
        }
        else if (DistanceSquared(bot->v.origin, state.portalEntryOrigin) < 105.0f * 105.0f)
        {
            state.portalStage = 5;
            state.portalDeadline = now + 3.0f;
        }
        else if (now > state.portalDeadline)
        {
            ResetPortalAssault(state);
            return false;
        }
        else if (!(bot->v.flags & FL_ONGROUND))
        {
            // Keep the existing ballistic trajectory. Steering toward a wall
            // while airborne would invalidate the crossing prediction.
            buttons = 0;
            forwardMove = 0.0f;
            sideMove = 0.0f;
            return true;
        }
        else
        {
            Vector toPortal = state.portalEntryOrigin - bot->v.origin;
            toPortal.z = 0.0f;
            const float distance = toPortal.Length();
            if (distance < 1.0f)
                return false;
            const Vector direction = toPortal / distance;
            viewAngles.y = std::atan2(direction.y, direction.x) * 57.2957795f;
            viewAngles.x = 0.0f;
            viewAngles.z = 0.0f;
            state.yaw = viewAngles.y;
            // Move onto the orange floor portal. The actual entry is triggered
            // by the downward-facing IN_FORWARD command in the next stage.
            forwardMove = distance > 90.0f ? BOT_MOVE_SPEED : BOT_MOVE_SPEED * 0.72f;
            sideMove = 0.0f;
            buttons = 0;
            return true;
        }
    }

    if (state.portalStage == 5)
    {
        // Stand on the orange floor portal, look down through its opening and
        // press forward. The server portal trigger accepts this intentional
        // entry input even though the player's feet cannot pass below the floor.
        // Only the portal collision handler can confirm a completed traversal.
        const unsigned int teleportSerial = GunmodPortalGun_GetBotTeleportSerial(player);
        if (teleportSerial != state.portalTeleportSerial) {
            state.portalTeleportSerial = teleportSerial;
            GunmodPortalGun_ClearBotPortals(player);
            state.portalStage = 6;
        }
        else if (now > state.portalDeadline)
        {
            ResetPortalAssault(state);
            return false;
        }
        else
        {
            const Vector toEnemy = enemy->v.origin - bot->v.origin;
            viewAngles.x = 76.0f;
            viewAngles.y = std::atan2(toEnemy.y, toEnemy.x) * 57.2957795f;
            viewAngles.z = 0.0f;
            state.yaw = viewAngles.y;
            forwardMove = 110.0f;
            sideMove = 0.0f;
            buttons = IN_FORWARD;
            return true;
        }
    }

    if (state.portalStage == 6)
    {
        // High-skill portal specialists chain another raised entry/target exit
        // while still airborne. Every hop is ballistic: the next entry portal
        // must intersect the current arc, and the transformed exit must have a
        // clear, safe predicted landing near the opponent.
        if (enemy->v.deadflag != DEAD_NO || enemy->v.health <= 0.0f)
        {
            ResetPortalAssault(state);
            return false;
        }

        const Vector eye = bot->v.origin + bot->v.view_ofs;
        const Vector target = enemy->v.origin + enemy->v.view_ofs * 0.72f;
        const Vector delta = target - eye;
        g_engfuncs.pfnVecToAngles(&delta.x, &viewAngles.x);
        viewAngles.x = -viewAngles.x;
        viewAngles.z = 0.0f;
        state.yaw = viewAngles.y;
        const float distance = std::sqrt(DistanceSquared(bot->v.origin, enemy->v.origin));

        CBasePlayerWeapon* crowbar = FindBotWeapon(player, "weapon_crowbar");
        if (!crowbar)
            TryRecoverThrownCrowbar(player, bot);
        crowbar = FindBotWeapon(player, "weapon_crowbar");

        if (distance > 104.0f)
        {
            forwardMove = ClampFloat((distance - 76.0f) * 1.25f, 110.0f, BOT_MOVE_SPEED);
            sideMove = 0.0f;
            buttons = 0;
            if (crowbar && player->m_pActiveItem != crowbar)
                player->SwitchWeapon(crowbar);
            return true;
        }

        forwardMove = 0.0f;
        sideMove = 0.0f;
        if (crowbar)
        {
            if (player->m_pActiveItem != crowbar) {
                player->SwitchWeapon(crowbar);
                buttons = 0;
                return true;
            }

            // The thrown crowbar deals a high, variable hit and its collision
            // path creates a recoverable weapon pickup. Throw twice at most;
            // if the target survives, finish with the ordinary melee swing.
            if (state.portalCrowbarThrows < 2 && now >= state.portalCrowbarNextThrow)
            {
                buttons = IN_ATTACK2;
                ++state.portalCrowbarThrows;
                state.portalCrowbarNextThrow = now + 0.72f;
            }
            else
            {
                buttons = IN_ATTACK;
            }
        }
        else
        {
            // If the thrown weapon is still travelling, let its pickup return.
            // Fall back to the currently equipped weapon after a bounded wait.
            if (now < state.portalCrowbarNextThrow + 1.6f &&
                state.portalCrowbarThrows > 0)
            {
                buttons = 0;
                TryRecoverThrownCrowbar(player, bot);
                return true;
            }
            // No recoverable crowbar remains. Leave this state machine and
            // let normal weapon selection choose a usable combat weapon.
            // IN_ATTACK here would otherwise fire the still-equipped portal gun.
            ResetPortalAssault(state);
            return false;
        }
        return true;
    }

    return false;
}

bool UpdateGaussJump(BotState& state, CBasePlayer* player, float now,
                     unsigned short& buttons, Vector& viewAngles,
                     float& forwardMove, float& sideMove) {
    if (!state.superMode || !player)
        return false;

    if (state.gaussJumpStage == 1) {
        CBasePlayerWeapon* chargingWeapon = player->m_pActiveItem;
        if (!chargingWeapon || !chargingWeapon->pev || !chargingWeapon->pev->classname ||
            std::strcmp(STRING(chargingWeapon->pev->classname), "weapon_gauss") != 0 ||
            chargingWeapon->IsOutOfAmmo()) {
            state.gaussJumpStage = 0;
            state.gaussChargeStart = 0.0f;
            return false;
        }
        viewAngles.x = 76.0f;
        forwardMove = 0.0f;
        sideMove = 0.0f;
        if (now - state.gaussJumpStart < 1.54f) {
            buttons = IN_ATTACK2;
            return true;
        }
        // Featureful's native multiplayer Gauss full-charge interval is 1.5s.
        // Releasing after a small margin triggers StartFire without approaching
        // its ten-second overcharge self-damage path.
        state.gaussJumpStage = 2;
        state.gaussJumpCooldown = now + 4.0f;
        buttons = 0;
        return true;
    }
    if (state.gaussJumpStage == 2) {
        state.gaussJumpStage = 0;
        return false;
    }
    if (now < state.gaussJumpCooldown ||
        !(state.entity->v.flags & FL_ONGROUND) ||
        state.entity->v.waterlevel >= WL_Eyes ||
        player->pev->health < 70.0f)
        return false;

    CBasePlayerWeapon* active = player->m_pActiveItem;
    if (!active || !active->pev || !active->pev->classname ||
        std::strcmp(STRING(active->pev->classname), "weapon_gauss") != 0) {
        // Equip the Gauss first if this obstacle cannot be cleared by a normal
        // KZ hop. The actual charge begins on the next bot think after deploy.
        for (int i = 0; i < MAX_WEAPONS; ++i) {
            CBasePlayerWeapon* candidate = player->m_rgpPlayerWeapons[i];
            if (!candidate || !candidate->pev || !candidate->pev->classname ||
                std::strcmp(STRING(candidate->pev->classname), "weapon_gauss") != 0 ||
                !candidate->CanDeploy() || !candidate->IsUseable() || candidate->IsOutOfAmmo())
                continue;
            player->SwitchWeapon(candidate);
            forwardMove = 0.0f;
            sideMove = 0.0f;
            buttons = 0;
            return true;
        }
        return false;
    }
    if (active->IsOutOfAmmo())
        return false;

    if (state.enemy && !state.enemy->free &&
        DistanceSquared(state.entity->v.origin, state.enemy->v.origin) < 700.0f * 700.0f)
        return false;

    bool blocked = false;
    bool safeFloor = false;
    TraceForwardAndFloor(state.entity, viewAngles.y, blocked, safeFloor);
    if (!blocked || !safeFloor || CanKZJump(state.entity, viewAngles.y))
        return false;

    // Leave enough vertical clearance for the recoil-assisted ascent.
    TraceResult ceiling;
    const Vector ceilingStart = state.entity->v.origin + Vector(0, 0, 36);
    const Vector ceilingEnd = state.entity->v.origin + Vector(0, 0, 190);
    UTIL_TraceHull(ceilingStart, ceilingEnd, dont_ignore_monsters, 1, state.entity, &ceiling);
    if (ceiling.fStartSolid || ceiling.flFraction < 0.98f)
        return false;

    state.gaussJumpStage = 1;
    state.gaussJumpStart = now;
    viewAngles.x = 76.0f;
    forwardMove = 0.0f;
    sideMove = 0.0f;
    buttons = IN_ATTACK2;
    return true;
}

bool IsElevatorMover(CBaseEntity* entity, const edict_t* bot, const edict_t* enemy)
{
    if (!entity || !entity->pev || !entity->pev->classname || !bot || !enemy)
        return false;
    const char* classname = STRING(entity->pev->classname);
    const bool platform = !std::strcmp(classname, "func_plat") ||
        !std::strcmp(classname, "func_platrot");
    const bool risingDoor = (!std::strcmp(classname, "func_door") ||
        !std::strcmp(classname, "func_door_rotating")) &&
        entity->pev->movedir.z > 0.35f;
    if (platform) {
        // A lift may already be waiting at the bot's floor. It is still a
        // valid route to an elevated Co-op leader even when its origin is not
        // currently above the bot.
        const float platformZ = entity->pev->origin.z;
        return platformZ >= bot->v.origin.z - 64.0f &&
            platformZ <= enemy->v.origin.z + 64.0f;
    }
    if (risingDoor)
        return enemy->v.origin.z > bot->v.origin.z + 96.0f;
    if (!std::strcmp(classname, "func_train") && !FStringNull(entity->pev->target)) {
        const char* nextCorner = STRING(entity->pev->target);
        CBaseEntity* corner = nullptr;
        while ((corner = UTIL_FindEntityByClassname(corner, "path_corner")) != nullptr) {
            if (corner->pev && !FStringNull(corner->pev->targetname) &&
                std::strcmp(STRING(corner->pev->targetname), nextCorner) == 0 &&
                corner->pev->origin.z > bot->v.origin.z + 32.0f)
                return true;
        }
    }
    return false;
}

bool UpdateElevatorButton(BotState& state, CBasePlayer* player, float now,
                          float& forwardMove, float& sideMove,
                          unsigned short& buttons, Vector& viewAngles)
{
    edict_t* bot = state.entity;
    edict_t* enemy = state.enemy;
    if (!bot || !player)
        return false;

    // Follow the lift entity after pressing its control. The previous code
    // stored elevatorPlatform but never consumed it, so bots waited in place
    // and then resumed navigation without ever boarding the platform.
    if (state.elevatorPlatform) {
        edict_t* platform = state.elevatorPlatform;
        if (platform->free || !platform->pvPrivateData || !platform->v.classname) {
            state.elevatorPlatform = nullptr;
            state.elevatorWaitUntil = 0.0f;
            state.nextElevatorScan = now + 2.0f;
            return false;
        } else {
            const char* platformClass = STRING(platform->v.classname);
            const bool rideablePlatform =
                !std::strcmp(platformClass, "func_plat") ||
                !std::strcmp(platformClass, "func_platrot") ||
                !std::strcmp(platformClass, "func_train");

            if (rideablePlatform) {
                edict_t* destination = state.enemy;
                if (UsesAllyCombatBehavior()) {
                    edict_t* leader = FindCoopLeader(state, now);
                    if (leader && leader->v.origin.z > bot->v.origin.z + 96.0f)
                        destination = leader;
                }
                const bool aboard = bot->v.groundentity == platform;
                const bool arrived = destination && !destination->free &&
                    std::fabs(bot->v.origin.z - destination->v.origin.z) < 96.0f;
                const bool platformStopped = platform->v.velocity.Length() < 5.0f;

                if (aboard) {
                    if ((arrived && platformStopped) ||
                        now > state.elevatorWaitUntil + 12.0f) {
                        state.elevatorPlatform = nullptr;
                        state.elevatorWaitUntil = 0.0f;
                        return false;
                    }
                    // Let the engine carry the bot. Do not feed forward input
                    // while the platform is moving or waiting at a stop.
                    forwardMove = 0.0f;
                    sideMove = 0.0f;
                    buttons = 0;
                    return true;
                }

                // Give the activated lift time to reach this floor before
                // trying to board it. A moving platform is not a walk target.
                if (now < state.elevatorWaitUntil) {
                    forwardMove = 0.0f;
                    sideMove = 0.0f;
                    buttons = 0;
                    return true;
                }

                const float platformTop = platform->v.origin.z + platform->v.maxs.z;
                if (std::fabs(platformTop - bot->v.origin.z) <= 48.0f) {
                    const Vector center = platform->v.origin +
                        (platform->v.mins + platform->v.maxs) * 0.5f;
                    Vector route = center - bot->v.origin;
                    route.z = 0.0f;
                    const float distance = route.Length();
                    if (distance <= 20.0f) {
                        forwardMove = 0.0f;
                        sideMove = 0.0f;
                        buttons = 0;
                        return true;
                    }

                    const float desiredYaw = std::atan2(route.y, route.x) *
                        57.29577951f;
                    viewAngles.x = 0.0f;
                    viewAngles.y = desiredYaw;
                    viewAngles.z = 0.0f;
                    state.yaw = desiredYaw;
                    bool blocked = false;
                    bool safeFloor = false;
                    // Probe the approach while still some distance away. Once
                    // close, do not treat the platform's own side as a wall:
                    // the bot must be allowed to step onto its surface.
                    if (distance > 120.0f)
                        TraceForwardAndFloor(bot, desiredYaw, blocked, safeFloor);
                    if (blocked || (distance > 120.0f && !safeFloor)) {
                        forwardMove = 0.0f;
                        sideMove = 0.0f;
                    } else {
                        forwardMove = ClampFloat(distance * 0.72f, 70.0f, 180.0f);
                        sideMove = 0.0f;
                    }
                    buttons = 0;
                    return true;
                }

                if (now <= state.elevatorWaitUntil + 8.0f) {
                    forwardMove = 0.0f;
                    sideMove = 0.0f;
                    buttons = 0;
                    return true;
                }
                state.elevatorPlatform = nullptr;
                state.elevatorWaitUntil = 0.0f;
                state.nextElevatorScan = now + 2.0f;
                return false;
            } else if (now < state.elevatorWaitUntil) {
                // A vertical door is not a rideable platform; wait for it to
                // open, then let normal navigation continue through it.
                forwardMove = 0.0f;
                sideMove = 0.0f;
                buttons = 0;
                return true;
            } else {
                state.elevatorPlatform = nullptr;
                state.elevatorWaitUntil = 0.0f;
                state.nextElevatorScan = now + 2.0f;
                return false;
            }
        }
    }

    // Once a lift control has been pressed, remain nearby long enough for the
    // platform to arrive even if the upstairs target is temporarily occluded.
    if (now < state.elevatorWaitUntil) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        buttons = 0;
        return true;
    }

    // Find a hostile on a higher level even when walls or the lift shaft hide
    // it from ordinary combat visibility checks.
    edict_t* destinationEnemy = state.enemy;
    if (UsesAllyCombatBehavior()) {
        edict_t* leader = FindCoopLeader(state, now);
        if (leader && leader->v.origin.z >= bot->v.origin.z + 96.0f)
            destinationEnemy = leader;
    }
    if (!destinationEnemy || destinationEnemy->free ||
        destinationEnemy->v.origin.z < bot->v.origin.z + 96.0f) {
        destinationEnemy = nullptr;
        float nearestHigher = 2048.0f * 2048.0f;
        CBasePlayer* botPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
        if (UsesAllyCombatBehavior() && botPlayer) {
            // In Co-op, vertical traversal should serve the human-follow goal
            // first. Treat the followed player as the destination so the
            // existing lift/button resolver can carry the bot to that player.
            CBaseEntity* candidate = nullptr;
            while (!destinationEnemy &&
                   (candidate = UTIL_FindEntityInSphere(candidate, bot->v.origin, 2048.0f)) != nullptr) {
                if (candidate == botPlayer || !candidate->pev || candidate->IsPlayer() ||
                    candidate->Classify() == CLASS_NONE || !candidate->IsFullyAlive() ||
                    (candidate->pev->flags & FL_NOTARGET) ||
                    candidate->pev->origin.z < bot->v.origin.z + 96.0f ||
                    botPlayer->IRelationship(candidate) < R_DL)
                    continue;
                const float distance = DistanceSquared(bot->v.origin, candidate->pev->origin);
                if (distance < nearestHigher) {
                    nearestHigher = distance;
                    destinationEnemy = candidate->edict();
                }
            }
        } else if (g_pGameRules && botPlayer) {
            for (int i = 1; i <= gpGlobals->maxClients; ++i) {
                edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
                if (!candidate || candidate == bot || !IsValidPlayer(candidate) ||
                    (candidate->v.flags & FL_NOTARGET) ||
                    candidate->v.origin.z < bot->v.origin.z + 96.0f)
                    continue;
                CBasePlayer* candidatePlayer = (CBasePlayer*)CBasePlayer::Instance(&candidate->v);
                if (!candidatePlayer || !IsHostilePlayer(botPlayer, candidatePlayer))
                    continue;
                const float distance = DistanceSquared(bot->v.origin, candidate->v.origin);
                if (distance < nearestHigher) {
                    nearestHigher = distance;
                    destinationEnemy = candidate;
                }
            }
        }
    }
    const bool transitionDestination = IsCoopTransitionTarget(destinationEnemy);
    if (!destinationEnemy || destinationEnemy->free || !destinationEnemy->pvPrivateData ||
        (!transitionDestination && (destinationEnemy->v.flags & FL_NOTARGET)) ||
        (!transitionDestination && (destinationEnemy->v.deadflag != DEAD_NO ||
            destinationEnemy->v.health <= 0.0f)) ||
        destinationEnemy->v.origin.z < bot->v.origin.z + 96.0f ||
        now < state.nextElevatorScan)
        return false;
    state.nextElevatorScan = now + 0.55f;

    CBaseEntity* selectedButton = nullptr;
    CBaseEntity* selectedPlatform = nullptr;
    float bestScore = 1.0e30f;
    const char* buttonClasses[] = {"func_button", "func_rot_button"};
    const char* moverClasses[] = {
        "func_plat", "func_platrot", "func_door", "func_door_rotating", "func_train"
    };

    for (unsigned int bi = 0; bi < sizeof(buttonClasses) / sizeof(buttonClasses[0]); ++bi) {
        CBaseEntity* button = nullptr;
        while ((button = UTIL_FindEntityByClassname(button, buttonClasses[bi])) != nullptr) {
            if (!button->pev || FStringNull(button->pev->target))
                continue;
            const float buttonDistance = std::sqrt(
                DistanceSquared(bot->v.origin, button->pev->origin));
            if (buttonDistance > 1100.0f)
                continue;

            const char* targetName = STRING(button->pev->target);
            for (unsigned int mi = 0; mi < sizeof(moverClasses) / sizeof(moverClasses[0]); ++mi) {
                CBaseEntity* mover = nullptr;
                while ((mover = UTIL_FindEntityByClassname(mover, moverClasses[mi])) != nullptr) {
                    if (!mover->pev || FStringNull(mover->pev->targetname) ||
                        std::strcmp(STRING(mover->pev->targetname), targetName) != 0 ||
                        !IsElevatorMover(mover, bot, destinationEnemy))
                        continue;
                    const float score = buttonDistance +
                        std::fabs(mover->pev->origin.z - destinationEnemy->v.origin.z) * 0.18f;
                    if (score < bestScore) {
                        bestScore = score;
                        selectedButton = button;
                        selectedPlatform = mover;
                    }
                }
            }
        }
    }

    if (!selectedButton || !selectedPlatform || !selectedButton->pev)
        return false;

    const Vector buttonCenter = selectedButton->pev->origin +
        (selectedButton->pev->mins + selectedButton->pev->maxs) * 0.5f;
    const Vector delta = buttonCenter - (bot->v.origin + bot->v.view_ofs);
    const float distance = delta.Length();
    Vector desiredAngles;
    g_engfuncs.pfnVecToAngles(&delta.x, &desiredAngles.x);
    desiredAngles.x = -desiredAngles.x;
    desiredAngles.z = 0.0f;
    viewAngles.x = desiredAngles.x;
    viewAngles.y = desiredAngles.y;
    viewAngles.z = 0.0f;
    state.yaw = desiredAngles.y;

    TraceResult visibility;
    const Vector eye = bot->v.origin + bot->v.view_ofs;
    g_engfuncs.pfnTraceLine(&eye.x, &buttonCenter.x, dont_ignore_monsters, bot, &visibility);
    const bool visible = visibility.flFraction >= 0.97f ||
        visibility.pHit == selectedButton->edict();
    if (!visible)
        return false;

    if (distance <= 76.0f) {
        selectedButton->Use(player, player, USE_TOGGLE, 0.0f);
        state.elevatorPlatform = selectedPlatform->edict();
        state.elevatorWaitUntil = now + 3.5f;
        state.nextElevatorScan = state.elevatorWaitUntil;
        forwardMove = 0.0f;
        sideMove = 0.0f;
        buttons = IN_USE;
        return true;
    }

    bool blocked = false;
    bool safeFloor = false;
    TraceForwardAndFloor(bot, desiredAngles.y, blocked, safeFloor);
    if (blocked || !safeFloor)
        return false;
    forwardMove = ClampFloat(distance * 0.72f, 70.0f, 190.0f);
    sideMove = 0.0f;
    buttons = 0;
    return true;
}


#ifndef CONTENTS_LADDER
#define CONTENTS_LADDER -16
#endif

// Sample the GoldSrc ladder contents around a bot. Classic HL maps usually
// encode ladders as world-brush contents rather than func_ladder entities.
bool FindNearbyWorldLadder(edict_t* bot, Vector& approach, float& ladderMidZ) {
    if (!bot)
        return false;

    static const float radii[] = {28.0f, 48.0f, 68.0f, 88.0f, 100.0f};
    float bestDistance = 1.0e30f;
    bool found = false;
    Vector bestSample(0, 0, 0);
    Vector bestOutward(0, 0, 0);

    for (int angleStep = 0; angleStep < 32; ++angleStep) {
        const float angle = static_cast<float>(angleStep) * 11.25f *
            0.01745329252f;
        const Vector outward(std::cos(angle), std::sin(angle), 0.0f);
        for (unsigned int ri = 0; ri < sizeof(radii) / sizeof(radii[0]); ++ri) {
            const Vector sample = bot->v.origin + outward * radii[ri] +
                Vector(0, 0, 36.0f);
            if (UTIL_PointContents(sample) != CONTENTS_LADDER)
                continue;
            const float distance = radii[ri];
            if (distance < bestDistance) {
                bestDistance = distance;
                bestSample = sample;
                bestOutward = outward;
                found = true;
            }
        }
    }

    if (!found)
        return false;

    // Recover the ladder's vertical span at the sampled horizontal column so
    // the direction decision is based on the ladder midpoint, not bot height.
    float lowZ = bot->v.origin.z;
    float highZ = bot->v.origin.z;
    bool sawLadder = false;
    for (float z = bot->v.origin.z - 512.0f;
         z <= bot->v.origin.z + 512.0f; z += 16.0f) {
        const Vector probe(bestSample.x, bestSample.y, z);
        if (UTIL_PointContents(probe) == CONTENTS_LADDER) {
            if (!sawLadder) {
                lowZ = highZ = z;
                sawLadder = true;
            } else {
                lowZ = std::min(lowZ, z);
                highZ = std::max(highZ, z);
            }
        }
    }
    if (!sawLadder)
        return false;

    ladderMidZ = (lowZ + highZ) * 0.5f;
    // Stop just outside the ladder volume, facing into it.
    approach = Vector(bestSample.x, bestSample.y, bot->v.origin.z) -
        bestOutward * 24.0f;
    return true;
}

bool UpdateNearbyLadderTraversal(BotState& state, float now,
    float& forwardMove, float& sideMove, unsigned short& buttons,
    Vector& viewAngles) {
    edict_t* bot = state.entity;
    if (!bot)
        return false;

    // Once attached, keep the selected direction until the engine detaches
    // the player at the top or bottom of the ladder.
    if (bot->v.movetype == MOVETYPE_FLY) {
        if (!state.ladderSelected)
            state.ladderDirection = bot->v.velocity.z < -35.0f ? -1 : 1;
        state.ladderSelected = true;
        state.ladderDecisionUntil = now + 2.0f;
        viewAngles.x = state.ladderDirection > 0 ? -45.0f : 45.0f;
        viewAngles.y = state.yaw;
        viewAngles.z = 0.0f;
        forwardMove = state.ladderDirection > 0
            ? BOT_MOVE_SPEED * 0.72f : -BOT_MOVE_SPEED * 0.72f;
        sideMove = 0.0f;
        buttons &= static_cast<unsigned short>(~(IN_BACK |
            IN_MOVELEFT | IN_MOVERIGHT | IN_JUMP));
        return true;
    }

    if (state.ladderSelected) {
        if (now <= state.ladderDecisionUntil) {
            Vector route = state.ladderApproach - bot->v.origin;
            route.z = 0.0f;
            const float distance = route.Length();
            if (distance > 22.0f) {
                const float yaw = std::atan2(route.y, route.x) * 57.29577951f;
                state.yaw = NormalizeAngle(state.yaw +
                    ClampFloat(NormalizeAngle(yaw - state.yaw), -24.0f, 24.0f));
                viewAngles.x = 0.0f;
                viewAngles.y = state.yaw;
                viewAngles.z = 0.0f;
                forwardMove = BOT_MOVE_SPEED * 0.62f;
                sideMove = 0.0f;
                return true;
            }
            // At the ladder foot/face: look along the ladder and try to attach.
            viewAngles.x = state.ladderDirection > 0 ? -45.0f : 45.0f;
            viewAngles.y = state.yaw;
            viewAngles.z = 0.0f;
            forwardMove = state.ladderDirection > 0
                ? BOT_MOVE_SPEED * 0.62f : -BOT_MOVE_SPEED * 0.62f;
            sideMove = 0.0f;
            return true;
        }
        state.ladderSelected = false;
        state.ladderDirection = 0;
    }

    if (now < state.nextLadderScan || !(bot->v.flags & FL_ONGROUND))
        return false;
    state.nextLadderScan = now + 0.65f;

    Vector approach;
    float ladderMidZ = 0.0f;
    if (!FindNearbyWorldLadder(bot, approach, ladderMidZ))
        return false;

    // A ladder is an optional exploration route, not a mandatory detour.
    if (g_engfuncs.pfnRandomLong(0, 1) == 0) {
        state.nextLadderScan = now + 6.0f;
        return false;
    }

    state.ladderSelected = true;
    state.ladderDirection = bot->v.origin.z < ladderMidZ ? 1 : -1;
    state.ladderApproach = approach;
    state.ladderDecisionUntil = now + 7.0f;
    return true;
}

bool IsCoopModeActiveImpl() {
    // IsCoOp() alone reads the coop cvar. Deathmatch must win if both flags
    // are set, so every Coop-only Bot path goes through this mode predicate.
    return gpGlobals && !gpGlobals->deathmatch &&
        g_pGameRules && g_pGameRules->IsCoOp();
}

BotRuntimeMode GetBotRuntimeMode() {
    if (!g_pGameRules)
        return BotRuntimeMode::Multiplayer;
    if (!g_pGameRules->IsMultiplayer())
        return BotRuntimeMode::SinglePlayer;
    if (gpGlobals && gpGlobals->deathmatch)
        return BotRuntimeMode::Multiplayer;
    return IsCoopModeActive()
        ? BotRuntimeMode::Coop : BotRuntimeMode::Multiplayer;
}

bool UsesAllyCombatBehavior() {
    // Shared tactical policy only; all Coop-only paths use IsCoopModeActive(),
    // while Deathmatch and single-player lifecycle handling remain separate.
    return GetBotRuntimeMode() == BotRuntimeMode::Coop ||
        GetBotRuntimeMode() == BotRuntimeMode::SinglePlayer;
}

bool IsServerOwnedNpcBot(const edict_t* bot) {
    // This predicate is intentionally specific to Gunmod's single-player NPC
    // entity. Being "not a FakeClient" is not sufficient: ordinary map
    // entities and unrelated server-owned entities must never enter Bot code.
    if (!bot || bot->free ||
        GetBotRuntimeMode() != BotRuntimeMode::SinglePlayer ||
        (bot->v.flags & (FL_CLIENT | FL_FAKECLIENT)) != 0 ||
        !(bot->v.flags & FL_MONSTER) ||
        !bot->v.classname ||
        std::strcmp(STRING(bot->v.classname), "gunmod_bot") != 0 ||
        !IsLiveBotEntity(bot))
        return false;
    return true;
}

bool IsSinglePlayerServerOwnedNpcBot(const edict_t* bot) {
    return IsServerOwnedNpcBot(bot);
}

// Multiplayer keeps the engine's complete FakeClient command pipeline.
// Do not emulate this path with WalkMove: weapon input, movement prediction,
// animation and player physics depend on RunPlayerMove's normal lifecycle.
void RunFakeClientBotFrame(edict_t* bot, const float angles[3],
    float forwardMove, float sideMove, unsigned short buttons,
    unsigned char moveMsec) {
    if (!bot || !g_engfuncs.pfnRunPlayerMove)
        return;
    g_engfuncs.pfnRunPlayerMove(bot, angles, forwardMove,
        sideMove, 0.0f, buttons, 0, moveMsec);
}

// Shared server-owned Bot frame. This preserves the original multiplayer
// server-owned movement lifecycle; single-player companions reuse the same
// engine-side player frame without allocating a client slot.
void RunServerOwnedBotFrame(edict_t* bot, CBasePlayer* player,
    const Vector& viewAngles, float forwardMove, float sideMove,
    unsigned short buttons, unsigned char moveMsec) {
    if (!bot || !player)
        return;

    // PostThink chooses locomotion sequences and updates button history.
    // Preserve the rising edge so server-owned NPC weapon attacks also animate.
    const unsigned short attackMask = IN_ATTACK | IN_ATTACK2;
    const bool attackPressed = (buttons & attackMask) != 0 &&
        (bot->v.button & attackMask) == 0;

    bot->v.v_angle = viewAngles;
    bot->v.angles.x = 0.0f;
    bot->v.angles.y = viewAngles.y;
    bot->v.angles.z = 0.0f;
    bot->v.button = buttons;
    player->PreThink();

    if ((buttons & IN_JUMP) && (bot->v.flags & FL_ONGROUND) &&
        !(bot->v.flags & FL_DUCKING)) {
        bot->v.velocity.z = 270.0f;
        bot->v.flags &= ~FL_ONGROUND;
    }

    const float yawRadians = viewAngles.y * 0.017453292519943295f;
    const float forwardX = std::cos(yawRadians);
    const float forwardY = std::sin(yawRadians);
    const float moveX = forwardX * forwardMove - forwardY * sideMove;
    const float moveY = forwardY * forwardMove + forwardX * sideMove;
    const float moveDistance = std::sqrt(moveX * moveX + moveY * moveY) *
        (static_cast<float>(moveMsec) * 0.001f);
    if (moveDistance > 0.01f && g_engfuncs.pfnWalkMove) {
        const float moveYaw = std::atan2(moveY, moveX) * 57.29577951308232f;
        g_engfuncs.pfnWalkMove(bot, moveYaw, moveDistance, WALKMOVE_NORMAL);
    }
    player->PostThink();
}

void ThinkBot(BotState& state, float now) {
    edict_t* bot = state.entity;
    if (!IsLiveBotEntity(bot)) {
        // Do not run AI on an entity no longer owned by this Bot slot.
        state = BotState();
        return;
    }
    if (!bot->pvPrivateData) {
        // Keep the BotState attached while Featureful completes a FakeClient respawn.
        state.nextThink = now + BOT_THINK_INTERVAL;
        return;
    }
    CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    if (!player)
        return;

    // Co-op transition spectators must stop receiving Bot AI movement and
    // combat input while their camera follows the remaining teammates.
    if (player->IsObserver()) {
        bot->v.button = 0;
        bot->v.impulse = 0;
        bot->v.velocity = g_vecZero;
        state.lastThinkTime = now;
        state.nextThink = now + BOT_THINK_INTERVAL;
        return;
    }

    // Fake clients advance their native player animation state through
    // RunPlayerMove. A 10 Hz command cadence makes locomotion and action
    // sequences visibly stutter, so drive movement at 20 Hz with matching
    // command time steps.
    const float elapsed = state.lastThinkTime >= 0.0f
        ? ClampFloat(now - state.lastThinkTime, 0.001f, 0.050f) : BOT_THINK_INTERVAL;
    const unsigned char moveMsec = static_cast<unsigned char>(
        ClampInt(static_cast<int>(elapsed * 1000.0f + 0.5f), 1, 50));
    state.lastThinkTime = now;

    if (!player->IsFullyAlive()) {
        UpdateZombieSprintOverride(state, player, false);
        const bool diedDuringDrop = state.dropTracking;
        if (state.dropTracking)
            RecordBotDrop(state, nullptr, false);
        if (!state.deathChatSent) {
            PanicFallContext deathContext = {};
            deathContext.enabled = true;
            deathContext.deathConfirmed = true;
            deathContext.language = CurrentBotLanguage();
            deathContext.cooldownReady = true;
            const PanicFallPlan deathPlan = ChoosePanicFallAction(deathContext,
                static_cast<unsigned int>(g_engfuncs.pfnRandomLong(1, 0x7fffffff)));
            if (diedDuringDrop)
                QueueBotPanicLine(bot, deathPlan.message, now);
            else
                QueueBotChatLine(bot, BotChatCategory::Death, now);
            state.deathChatSent = true;
        }
        // A single-player NPC companion is permanently dead. Do not send
        // respawn input and do not enter PlayerDeathThink, which would affect
        // the real local player's save/death lifecycle.
        if (GetBotRuntimeMode() == BotRuntimeMode::SinglePlayer &&
            IsServerOwnedNpcBot(bot)) {
            bot->v.button = 0;
            bot->v.impulse = 0;
            state.enemy = nullptr;
            state.pickupTarget = nullptr;
            state.nextThink = now + BOT_THINK_INTERVAL;
            return;
        }

        // GoldSrc multiplayer respawn is edge-triggered: holding IN_ATTACK
        // continuously does not generate another button-pressed event after
        // the bot dies while already firing. Release the input between short
        // pulses, and wait past the normal multiplayer respawn delay.
        if (!state.respawnPending) {
            state.respawnPending = true;
            state.nextRespawnPulse = now + 5.2f;
        }
        unsigned short respawnButtons = 0;
        if (now >= state.nextRespawnPulse) {
            respawnButtons = IN_ATTACK;
            state.nextRespawnPulse = now + 0.65f;
        }

        // Discard combat actions that cannot survive a death/respawn boundary.
        if (state.portalStage)
            ResetPortalAssault(state);
        state.pickupTarget = nullptr;
        state.elevatorPlatform = nullptr;
        state.elevatorWaitUntil = 0.0f;
        state.gaussChargeStart = 0.0f;        state.gaussJumpStage = 0;
        state.weaponTacticGrenadeCooking = false;
        state.weaponTacticReleaseAt = 0.0f;
        state.weaponTacticSatchelPlaced = false;        state.weaponTacticClass = nullptr;
        // Multiplayer and Co-op FakeClients retain the engine's normal
        // edge-triggered respawn input path.
        const float angles[3] = {bot->v.v_angle.x, bot->v.v_angle.y, bot->v.v_angle.z};
        if (g_engfuncs.pfnRunPlayerMove)
            g_engfuncs.pfnRunPlayerMove(bot, angles, 0.0f, 0.0f, 0.0f,
                respawnButtons, 0, moveMsec);
        return;
    }
    const bool justRespawned = state.respawnPending;
    state.respawnPending = false;
    state.nextRespawnPulse = 0.0f;
    state.deathChatSent = false;

    const bool currentlyGrounded = (bot->v.flags & FL_ONGROUND) != 0;
    if (state.dropTracking && currentlyGrounded) {
        if (state.dropMisjudged) {
            PanicFallContext landingContext = {};
            landingContext.enabled = CVAR_GET_FLOAT("gm_bot_panic_fall") != 0.0f;
            landingContext.botAlive = true;
            landingContext.grounded = true;
            landingContext.landingConfirmed = true;
            landingContext.language = CurrentBotLanguage();
            landingContext.cooldownReady = true;
            const PanicFallPlan landingPlan = ChoosePanicFallAction(landingContext,
                static_cast<unsigned int>(g_engfuncs.pfnRandomLong(1, 0x7fffffff)));
            QueueBotPanicLine(bot, landingPlan.message, now);
        }
        RecordBotDrop(state, player, true);
        state.panicReacted = false;
    }

    if (state.chatTrackedEnemy && !state.chatTrackedEnemy->free &&
        (state.chatTrackedEnemy->v.deadflag != DEAD_NO ||
         state.chatTrackedEnemy->v.health <= 0.0f)) {
        QueueBotChatLine(bot, BotChatCategory::Kill, now);
        state.chatTrackedEnemy = nullptr;
    }
    if (state.lastHealth > bot->v.health + 4.0f)
        QueueBotChatLine(bot, BotChatCategory::TookDamage, now);
    const float botMaxHealth = bot->v.max_health > 1.0f ? bot->v.max_health : 100.0f;
    if (bot->v.health <= botMaxHealth * 0.35f &&
        state.lastHealth > botMaxHealth * 0.35f)
        QueueBotChatLine(bot, BotChatCategory::LowHealth, now);
    if ((!state.enemy || state.enemy->free) && now >= state.nextIdleChat) {
        QueueBotChatLine(bot, BotChatCategory::Idle, now);
        state.nextIdleChat = now + g_engfuncs.pfnRandomFloat(55.0f, 95.0f);
    }

    if (player->m_pActiveItem && player->m_pActiveItem->IsOutOfAmmo()) {
        if (player->m_pActiveItem->CanReload())
            player->m_pActiveItem->Reload();
        else
            player->SwitchToBestWeapon();
    }
    // If the current target disappeared while a grenade was being cooked,
    // release the grenade even when pickup/elevator movement bypasses combat.
    if ((!state.enemy || state.enemy->free || !state.enemy->pvPrivateData ||
         state.enemy->v.deadflag != DEAD_NO || state.enemy->v.health <= 0.0f) &&
        state.weaponTacticGrenadeCooking) {
        state.weaponTacticGrenadeCooking = false;
        state.weaponTacticReleaseAt = 0.0f;
        state.weaponTacticNextFire = now + 2.8f;
    }
    // Weapon selection reads the current enemy and inventory; do not run it
    // for dead players while the engine is waiting for respawn.
    if (!state.gaussJumpStage && state.gaussChargeStart <= 0.0f &&
        state.portalStage == 0)
        SelectBotWeapon(player, state, now);

    const bool superMode = state.superMode;
    Vector viewAngles = bot->v.v_angle;
    float forwardMove = 0.0f;
    float sideMove = 0.0f;
    unsigned short buttons = 0;
    // In CTF, an enemy carrying our flag is a strategic combat target.
    // Promote that carrier before UpdateCombat so the normal weapon/aim/fire
    // controller attacks the actual objective carrier rather than an unrelated
    // nearby opponent. Other modes never enter this branch.
    if (GunmodCTF_IsActive()) {
        Vector ctfObjective = g_vecZero;
        edict_t* ctfPriorityEnemy = nullptr;
        int ctfPriorityRole = 0;
        if (GunmodCTF_GetBotObjective(player, ctfObjective,
                &ctfPriorityEnemy, &ctfPriorityRole) &&
            ctfPriorityRole == GUNMOD_CTF_BOT_HUNT_CARRIER &&
            ctfPriorityEnemy && !ctfPriorityEnemy->free &&
            ctfPriorityEnemy->pvPrivateData &&
            ctfPriorityEnemy->v.deadflag == DEAD_NO &&
            ctfPriorityEnemy->v.health > 0.0f) {
            state.enemy = ctfPriorityEnemy;
            state.nextEnemyScan = now;
        }
    }

    const bool pickupIsNearby = state.pickupTarget && !state.pickupTarget->free &&
        DistanceSquared(bot->v.origin, state.pickupTarget->v.origin) < 420.0f * 420.0f;
    const bool enemyIsDistant = !state.enemy || state.enemy->free ||
        DistanceSquared(bot->v.origin, state.enemy->v.origin) > 650.0f * 650.0f;
    bool coopPickupAllowed = true;
    if (UsesAllyCombatBehavior()) {
        edict_t* leader = FindCoopLeader(state, now);
        coopPickupAllowed = false;
        if (leader && state.pickupTarget && !state.pickupTarget->free) {
            const float leaderDistance = DistanceSquared(bot->v.origin, leader->v.origin);
            const float pickupDistance = DistanceSquared(bot->v.origin, state.pickupTarget->v.origin);
            const float pickupToLeader = DistanceSquared(
                leader->v.origin, state.pickupTarget->v.origin);
            // Pick up useful items only when they are on the nearby route.
            // Catching up with the human takes priority over distant scavenging.
            coopPickupAllowed = leaderDistance < 520.0f * 520.0f &&
                pickupDistance < 300.0f * 300.0f &&
                pickupToLeader < 380.0f * 380.0f;
        }
    }
    const bool pursuingTransition = IsCoopModeActive() &&
        IsCoopTransitionTarget(FindCoopLeader(state, now));
    if (pursuingTransition)
        UpdateAllyFollow(state, now, forwardMove, sideMove, buttons, viewAngles);

    const bool pursuingPickup = !pursuingTransition && coopPickupAllowed &&
        (!state.enemy || (pickupIsNearby && enemyIsDistant)) &&
        UpdatePickupMovement(state, player, now, forwardMove, sideMove, buttons, viewAngles);
    const bool pursuingElevator = !pursuingTransition && !pursuingPickup &&
        UpdateElevatorButton(state, player, now, forwardMove, sideMove, buttons, viewAngles);
    const bool pursuingNearbyLadder = !pursuingTransition && !pursuingPickup && !pursuingElevator &&
        UpdateNearbyLadderTraversal(state, now, forwardMove, sideMove, buttons, viewAngles);
    if (!pursuingTransition && !pursuingPickup && !pursuingElevator && !pursuingNearbyLadder) {
        UpdateCombat(state, now, forwardMove, sideMove, buttons, viewAngles);
        if (state.enemy && !state.enemy->free && state.enemy->v.health > 0.0f &&
            state.enemy != state.chatTrackedEnemy) {
            QueueBotChatLine(bot, BotChatCategory::EnemySpotted, now);
            state.chatTrackedEnemy = state.enemy;
        }
        if (state.enemy && !state.enemy->free && state.enemy->v.health > 0.0f) {
            const float targetDistance = std::sqrt(
                DistanceSquared(bot->v.origin, state.enemy->v.origin));
            UpdateWeaponTactics(state, player, now, targetDistance, buttons, forwardMove);
        }
    }

    // Threat response overrides combat, pickup pursuit, elevator approach,
    // and ladder traversal immediately. A rocket or fast-moving physics
    // barrel is more urgent than any planned movement or damage output.
    const bool hazardAction =
        UpdateHazardResponse(state, player, now, forwardMove, sideMove, buttons, viewAngles);
    const bool crowbarAction = !state.portalStage && !pursuingPickup &&
        !pursuingElevator && !pursuingNearbyLadder && !hazardAction &&
        UpdateCrowbarCombat(state, player, now, forwardMove, sideMove, buttons, viewAngles);

    // Super bots prioritize direct combat. Portal planning is deliberately
    // reserved for ordinary portal specialists so it cannot stall a super bot.
    const bool portalAssaultAction = false; // CBot does not operate the Portal Gun.
    const bool gaussJumpAction = !pursuingPickup && !pursuingElevator && !pursuingNearbyLadder && !hazardAction && !crowbarAction && !portalAssaultAction &&
        UpdateGaussJump(state, player, now, buttons, viewAngles, forwardMove, sideMove);
    if (superMode && !pursuingPickup && !pursuingElevator && !pursuingNearbyLadder && !hazardAction && !crowbarAction && !portalAssaultAction && !gaussJumpAction) {
        bool blocked = false;
        bool safeFloor = false;
        TraceForwardAndFloor(bot, viewAngles.y, blocked, safeFloor);
        if (bot->v.flags & FL_ONGROUND) {
            const bool jumpCrouch = blocked && CanJumpCrouchObstacle(bot, viewAngles.y);
            const bool railVault = blocked && !jumpCrouch && CanVaultRail(bot, viewAngles.y);
            const bool obstacleHop = blocked && !jumpCrouch && !railVault && CanKZJump(bot, viewAngles.y);
            if (jumpCrouch || railVault) {
                // Prefer a forward jump-crouch over detouring around any
                // obstacle whose landing height is within normal jump reach.
                buttons |= IN_JUMP | IN_DUCK;
                forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.78f);
                sideMove = 0.0f;
            } else if (obstacleHop || (!blocked && safeFloor && forwardMove > 60.0f)) {
                // Release jump during flight; press again on landing for
                // consistent bunny-hop chaining in GoldSrc movement.
                buttons |= IN_JUMP;
            }
        } else {
            ApplyKZAirControl(state, now, forwardMove, sideMove, viewAngles);
        }
    } else if (!superMode && !pursuingPickup && !pursuingElevator && !pursuingNearbyLadder && !hazardAction && !crowbarAction && !portalAssaultAction && (bot->v.flags & FL_ONGROUND)) {
        // Ordinary bots do not bunny-hop or use advanced air strafing, but
        // they can clear a verified low obstacle instead of walking into it.
        bool blocked = false;
        bool safeFloor = false;
        TraceForwardAndFloor(bot, viewAngles.y, blocked, safeFloor);
        if (blocked && CanJumpCrouchObstacle(bot, viewAngles.y)) {
            buttons |= IN_JUMP | IN_DUCK;
            forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.78f);
            sideMove = 0.0f;
        } else if (blocked && CanVaultRail(bot, viewAngles.y)) {
            buttons |= IN_JUMP | IN_DUCK;
            forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.72f);
            sideMove = 0.0f;
        } else if (blocked && CanKZJump(bot, viewAngles.y)) {
            buttons |= IN_JUMP;
        }
    }

    // Apply server-side cliff/drop policy after combat and hazard planning.
    if (!pursuingNearbyLadder)
        ApplyCliffPolicy(state, now, forwardMove, sideMove, buttons, viewAngles);
    // Panic reaction is restricted to a fall the route planner misjudged.
    ApplyPanicFall(state, player, now, forwardMove, sideMove, buttons, viewAngles);

    // Ordinary stairs are traversed by GoldSrc's native 18-unit step
    // movement. Never inject a jump merely because the next tread is higher;
    // obstacle-jump decisions above are reserved for actual blocking geometry.

    // Explicit chat orders are applied after autonomous planning so their
    // movement intent wins, while independent actions (cease-fire/crouch) stack.
    if (state.chatCommandMode != 0 && now >= state.chatCommandUntil) {
        state.chatCommandMode = 0;
        state.chatCommandUntil = 0.0f;
        state.chatCommandTarget = nullptr;
    }
    const int movementOrder = (state.chatCommandMode & 4) ? 4 :
        ((state.chatCommandMode & 8) ? 8 :
         ((state.chatCommandMode & 2) ? 2 : ((state.chatCommandMode & 1) ? 1 : 0)));
    if (movementOrder == 4 && state.chatCommandTarget &&
        !state.chatCommandTarget->free && IsValidPlayer(state.chatCommandTarget)) {
        edict_t* followTarget = state.chatCommandTarget;
        Vector route = followTarget->v.origin - bot->v.origin;
        const float horizontalDistance = std::sqrt(route.x * route.x + route.y * route.y);
        const float verticalGap = route.z;
        const float distance = std::sqrt(horizontalDistance * horizontalDistance +
            verticalGap * verticalGap);

        // Do not stop merely because the bot is horizontally close to a player
        // standing on a higher stair/ramp. Vertical separation is part of the
        // follow distance, otherwise bots wait forever at the foot of a slope.
        if (distance > 125.0f) {
            float desiredYaw = state.yaw;
            if (horizontalDistance > 1.0f) {
                desiredYaw = std::atan2(route.y, route.x) * 57.29577951f;
            } else {
                desiredYaw = followTarget->v.v_angle.y;
            }
            state.yaw = NormalizeAngle(state.yaw +
                ClampFloat(NormalizeAngle(desiredYaw - state.yaw), -24.0f, 24.0f));

            bool blocked = false;
            bool safeFloor = false;
            float stairRise = 0.0f;
            float floorDelta = 0.0f;
            TraceForwardAndFloor(bot, state.yaw, blocked, safeFloor,
                &stairRise, &floorDelta);

            // Use a validated, short-lived detour before searching again.
            // Keeping the selected side for a short interval prevents bots
            // from oscillating between two equally attractive sides of a wall.
            if (blocked || !safeFloor) {
                bool cachedFollowRoute = false;
                if (state.followRouteUntil > now &&
                    DistanceSquared(state.followRouteGoal, followTarget->v.origin) <
                        192.0f * 192.0f) {
                    bool cachedBlocked = false;
                    bool cachedFloor = false;
                    TraceForwardAndFloor(bot, state.followRouteYaw,
                        cachedBlocked, cachedFloor);
                    if (!cachedBlocked && cachedFloor) {
                        state.yaw = state.followRouteYaw;
                        blocked = false;
                        safeFloor = true;
                        cachedFollowRoute = true;
                    } else {
                        state.followRouteUntil = 0.0f;
                    }
                }
                if (!cachedFollowRoute) {
                static const float offsets[] = {
                    20.0f, -20.0f, 40.0f, -40.0f, 65.0f, -65.0f,
                    95.0f, -95.0f, 130.0f, -130.0f, 165.0f, -165.0f, 180.0f
                };
                float bestScore = -1.0e30f;
                bool found = false;
                for (unsigned int oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
                    const float candidateYaw = NormalizeAngle(desiredYaw + offsets[oi]);
                    bool candidateBlocked = false;
                    bool candidateFloor = false;
                    TraceForwardAndFloor(bot, candidateYaw, candidateBlocked, candidateFloor);
                    if (candidateBlocked || !candidateFloor)
                        continue;
                    const float radians = candidateYaw * 0.01745329252f;
                    const float progress = std::cos(radians) * route.x +
                        std::sin(radians) * route.y;

                    // Evaluate a second movement segment from the candidate
                    // position. A route is preferred only when it remains
                    // traversable after the immediate obstacle, reducing
                    // oscillation and dead-end detours during follow orders.
                    const Vector firstDirection(std::cos(radians),
                        std::sin(radians), 0.0f);
                    const Vector projected = bot->v.origin + firstDirection * 72.0f;
                    Vector secondRoute = followTarget->v.origin - projected;
                    secondRoute.z = 0.0f;
                    const float secondLength = secondRoute.Length();
                    const float safeDrop = MaxSafeFallDrop(bot, bot->v.velocity.z);
                    Vector secondEnd = projected;
                    float lookAheadBonus = 0.0f;
                    if (secondLength > 48.0f) {
                        const float secondYaw = std::atan2(secondRoute.y, secondRoute.x);
                        const Vector secondDirection(std::cos(secondYaw),
                            std::sin(secondYaw), 0.0f);
                        secondEnd = projected + secondDirection * 72.0f;
                        TraceResult secondHull;
                        UTIL_TraceHull(projected, secondEnd, ignore_monsters,
                            1, bot, &secondHull);
                        TraceResult secondFloor;
                        UTIL_TraceLine(secondEnd + Vector(0, 0, 64),
                            secondEnd - Vector(0, 0, safeDrop + 96.0f),
                            dont_ignore_monsters, bot, &secondFloor);
                        const float secondFloorDelta =
                            projected.z - secondFloor.vecEndPos.z;
                        if (!secondHull.fStartSolid && secondHull.flFraction >= 0.82f &&
                            !secondFloor.fStartSolid && secondFloor.flFraction < 0.98f &&
                            secondFloor.vecPlaneNormal[2] > 0.55f &&
                            secondFloorDelta >= -80.0f && secondFloorDelta <= safeDrop)
                            lookAheadBonus = 180.0f;
                    }

                    float thirdLegBonus = 0.0f;
                    if (lookAheadBonus > 0.0f && secondLength > 120.0f) {
                        Vector thirdRoute = followTarget->v.origin - secondEnd;
                        thirdRoute.z = 0.0f;
                        if (thirdRoute.Length() > 48.0f) {
                            const float thirdYaw = std::atan2(thirdRoute.y, thirdRoute.x);
                            const Vector thirdDirection(std::cos(thirdYaw),
                                std::sin(thirdYaw), 0.0f);
                            const Vector thirdEnd = secondEnd + thirdDirection * 72.0f;
                            TraceResult thirdHull;
                            UTIL_TraceHull(secondEnd, thirdEnd, ignore_monsters,
                                1, bot, &thirdHull);
                            TraceResult thirdFloor;
                            UTIL_TraceLine(thirdEnd + Vector(0, 0, 64),
                                thirdEnd - Vector(0, 0, safeDrop + 96.0f),
                                dont_ignore_monsters, bot, &thirdFloor);
                            const float thirdFloorDelta =
                                secondEnd.z - thirdFloor.vecEndPos.z;
                            if (!thirdHull.fStartSolid && thirdHull.flFraction >= 0.82f &&
                                !thirdFloor.fStartSolid && thirdFloor.flFraction < 0.98f &&
                                thirdFloor.vecPlaneNormal[2] > 0.55f &&
                                thirdFloorDelta >= -80.0f && thirdFloorDelta <= safeDrop)
                                thirdLegBonus = 120.0f;
                        }
                    }

                    const float score = progress - std::fabs(offsets[oi]) * 0.62f +
                        lookAheadBonus + thirdLegBonus;
                    if (!found || score > bestScore) {
                        found = true;
                        bestScore = score;
                        state.yaw = candidateYaw;
                    }
                }
                if (found) {
                    blocked = false;
                    safeFloor = true;
                    state.followRouteGoal = followTarget->v.origin;
                    state.followRouteYaw = state.yaw;
                    state.followRouteUntil = now + 1.15f;
                    TraceForwardAndFloor(bot, state.yaw, blocked, safeFloor,
                        &stairRise, &floorDelta);
                }
                }
            }

            const bool targetAbove = horizontalDistance < 620.0f &&
                verticalGap > 30.0f && verticalGap < 320.0f;
            const bool targetRising = !(followTarget->v.flags & FL_ONGROUND) &&
                followTarget->v.velocity.z > 70.0f;
            if (bot->v.flags & FL_ONGROUND) {
                const bool ordinaryStep = safeFloor && stairRise > 0.5f &&
                    stairRise <= 18.0f;
                const bool rail = !ordinaryStep && CanVaultRail(bot, state.yaw);
                const bool jumpable = !ordinaryStep && CanKZJump(bot, state.yaw);
                if (safeFloor && (targetRising || targetAbove) && (rail || jumpable)) {
                    buttons |= IN_JUMP;
                    if (rail)
                        buttons |= IN_DUCK;
                    forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.72f);
                } else if (blocked && rail) {
                    buttons |= IN_JUMP | IN_DUCK;
                    forwardMove = BOT_MOVE_SPEED * 0.72f;
                    blocked = false;
                } else if (blocked && jumpable) {
                    buttons |= IN_JUMP;
                    forwardMove = BOT_MOVE_SPEED * 0.68f;
                    blocked = false;
                } else if (targetAbove && safeFloor) {
                    // When the route is walkable but the leader is above us,
                    // keep walking up the stairs/ramp. Only verified rails or
                    // non-step obstacles may request a jump.
                    forwardMove = std::max(forwardMove, BOT_MOVE_SPEED * 0.78f);
                }
            }

            if (blocked || !safeFloor)
                forwardMove = 0.0f;
            else if (forwardMove <= 0.0f)
                forwardMove = distance > 600.0f
                    ? BOT_MOVE_SPEED * 0.90f : BOT_MOVE_SPEED * 0.68f;
        } else {
            forwardMove = 0.0f;
            sideMove = 0.0f;
        }
        viewAngles.x = 0.0f;
        viewAngles.y = state.yaw;
        viewAngles.z = 0.0f;
        sideMove = 0.0f;
        // Preserve IN_JUMP when the follow traversal probe has verified a
        // stair/rail jump; only clear conflicting horizontal movement buttons.
        buttons &= static_cast<unsigned short>(~(IN_BACK |
            IN_MOVELEFT | IN_MOVERIGHT));
    } else if (movementOrder == 2 || movementOrder == 8) {
        const float commandYaw = movementOrder == 8
            ? NormalizeAngle(state.chatCommandYaw + 180.0f)
            : state.chatCommandYaw;
        viewAngles.x = 0.0f;
        viewAngles.y = commandYaw;
        viewAngles.z = 0.0f;
        bool commandBlocked = false;
        bool commandSafeFloor = false;
        TraceForwardAndFloor(bot, commandYaw, commandBlocked, commandSafeFloor);
        forwardMove = (!commandBlocked && commandSafeFloor)
            ? BOT_MOVE_SPEED * (movementOrder == 8 ? 0.62f : 0.78f) : 0.0f;
        sideMove = 0.0f;
        buttons &= static_cast<unsigned short>(~(IN_JUMP | IN_BACK |
            IN_MOVELEFT | IN_MOVERIGHT));
        state.yaw = commandYaw;
    } else if (movementOrder == 1) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        buttons &= static_cast<unsigned short>(~(IN_JUMP | IN_FORWARD | IN_BACK |
            IN_MOVELEFT | IN_MOVERIGHT));
    }
    if (state.chatCommandMode & 16)
        buttons |= IN_DUCK;
    if ((state.chatCommandMode & 32) && (bot->v.flags & FL_ONGROUND)) {
        buttons |= IN_JUMP;
        state.chatCommandMode &= ~32; // one jump pulse, not a multi-second held jump
    }

    // CTF has its own objective policy; ordinary DM/Co-op decision trees
    // remain untouched. Explicit chat movement orders keep precedence.
    if (movementOrder == 0 && GunmodCTF_IsActive() &&
        !pursuingTransition && !pursuingPickup && !pursuingElevator &&
        !pursuingNearbyLadder && !hazardAction) {
        Vector objective = g_vecZero;
        edict_t* priorityEnemy = nullptr;
        int ctfRole = 0;
        if (GunmodCTF_GetBotObjective(player, objective, &priorityEnemy, &ctfRole)) {
            const bool carrying = ctfRole == GUNMOD_CTF_BOT_RETURN_FLAG;
            const bool escorting = ctfRole == GUNMOD_CTF_BOT_ESCORT_CARRIER;
            const bool objectiveCombat = state.enemy && !state.enemy->free &&
                state.enemy->pvPrivateData && state.enemy->v.deadflag == DEAD_NO &&
                state.enemy->v.health > 0.0f;
            if (carrying || ctfRole == GUNMOD_CTF_BOT_HUNT_CARRIER ||
                !objectiveCombat) {
                Vector route = objective - bot->v.origin;
                route.z = 0.0f;
                const float distance = route.Length();
                const float stopDistance = escorting ? 210.0f : 48.0f;
                if (distance > stopDistance) {
                    const float desiredYaw = std::atan2(route.y, route.x) * 57.29577951f;
                    float moveYaw = desiredYaw;
                    bool blocked = false;
                    bool safeFloor = false;
                    TraceForwardAndFloor(bot, desiredYaw, blocked, safeFloor);
                    if (blocked || !safeFloor) {
                        bool cachedDetour = false;
                        if (state.ctfRouteUntil > now &&
                            DistanceSquared(state.ctfRouteGoal, objective) < 160.0f * 160.0f) {
                            bool detourBlocked = false;
                            bool detourFloor = false;
                            TraceForwardAndFloor(bot, state.ctfRouteYaw,
                                detourBlocked, detourFloor);
                            if (!detourBlocked && detourFloor) {
                                moveYaw = state.ctfRouteYaw;
                                cachedDetour = true;
                            } else {
                                state.ctfRouteUntil = 0.0f;
                            }
                        }

                        if (!cachedDetour) {
                            static const float offsets[] = {22.0f, -22.0f, 45.0f, -45.0f,
                                70.0f, -70.0f, 100.0f, -100.0f, 135.0f, -135.0f, 180.0f};
                            float bestScore = -1.0e30f;
                            bool found = false;
                            for (unsigned int oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
                                const float candidateYaw = NormalizeAngle(desiredYaw + offsets[oi]);
                                bool candidateBlocked = false;
                                bool candidateFloor = false;
                                TraceForwardAndFloor(bot, candidateYaw, candidateBlocked, candidateFloor);
                                if (candidateBlocked || !candidateFloor)
                                    continue;
                                const float radians = candidateYaw * 0.01745329252f;
                                const float progress = std::cos(radians) * route.x +
                                    std::sin(radians) * route.y;

                                // Two-stage look-ahead: after the first safe
                                // detour segment, test whether the bot can keep
                                // moving toward the objective. This avoids
                                // selecting a locally clear direction that
                                // immediately feeds into the far side of the
                                // same wall or a dead-end corner.
                                const Vector firstDirection(std::cos(radians),
                                    std::sin(radians), 0.0f);
                                const Vector projected = bot->v.origin + firstDirection * 72.0f;
                                Vector secondRoute = objective - projected;
                                secondRoute.z = 0.0f;
                                const float secondLength = secondRoute.Length();
                                float lookAheadBonus = 0.0f;
                                if (secondLength > 48.0f) {
                                    const float secondYaw = std::atan2(secondRoute.y,
                                        secondRoute.x);
                                    const Vector secondDirection(std::cos(secondYaw),
                                        std::sin(secondYaw), 0.0f);
                                    const Vector secondEnd = projected + secondDirection * 72.0f;
                                    TraceResult secondHull;
                                    UTIL_TraceHull(projected, secondEnd, ignore_monsters,
                                        1, bot, &secondHull);
                                    const float safeDrop = MaxSafeFallDrop(bot,
                                        bot->v.velocity.z);
                                    TraceResult secondFloor;
                                    UTIL_TraceLine(secondEnd + Vector(0, 0, 64),
                                        secondEnd - Vector(0, 0, safeDrop + 96.0f),
                                        dont_ignore_monsters, bot, &secondFloor);
                                    const float secondFloorDelta =
                                        projected.z - secondFloor.vecEndPos.z;
                                    const bool secondLegSafe =
                                        !secondHull.fStartSolid && secondHull.flFraction >= 0.82f &&
                                        !secondFloor.fStartSolid && secondFloor.flFraction < 0.98f &&
                                        secondFloor.vecPlaneNormal[2] > 0.55f &&
                                        secondFloorDelta >= -80.0f &&
                                        secondFloorDelta <= safeDrop;
                                    if (secondLegSafe)
                                        lookAheadBonus = 180.0f;
                                }

                                const float score = progress - std::fabs(offsets[oi]) * 0.55f +
                                    lookAheadBonus;
                                if (!found || score > bestScore) {
                                    found = true;
                                    bestScore = score;
                                    moveYaw = candidateYaw;
                                }
                            }
                            if (found && moveYaw != desiredYaw) {
                                state.ctfRouteGoal = objective;
                                state.ctfRouteYaw = moveYaw;
                                state.ctfRouteUntil = now + 1.1f;
                            } else {
                                state.ctfRouteUntil = 0.0f;
                            }
                            if (!found) {
                                forwardMove = 0.0f;
                                sideMove = 0.0f;
                            }
                        }
                    } else {
                        // The direct corridor is clear again; discard any
                        // stale detour and resume the shortest objective route.
                        state.ctfRouteUntil = 0.0f;
                    }
                    if (!blocked || safeFloor || moveYaw != desiredYaw) {
                        bool finalBlocked = false;
                        bool finalFloor = false;
                        TraceForwardAndFloor(bot, moveYaw, finalBlocked, finalFloor);
                        if (!finalBlocked && finalFloor) {
                            const float speed = distance > 600.0f
                                ? BOT_MOVE_SPEED * 0.92f : BOT_MOVE_SPEED * 0.76f;
                            if (objectiveCombat && carrying) {
                                const float relative = NormalizeAngle(moveYaw - viewAngles.y) *
                                    0.01745329252f;
                                forwardMove = std::cos(relative) * speed;
                                sideMove = -std::sin(relative) * speed;
                            } else {
                                viewAngles.x = 0.0f;
                                viewAngles.y = moveYaw;
                                viewAngles.z = 0.0f;
                                state.yaw = moveYaw;
                                forwardMove = speed;
                                sideMove = 0.0f;
                            }
                            if (blocked && (bot->v.flags & FL_ONGROUND) &&
                                CanJumpCrouchObstacle(bot, moveYaw))
                                buttons |= IN_JUMP | IN_DUCK;
                        }
                    }
                } else if (escorting && !objectiveCombat) {
                    forwardMove = 0.0f;
                    sideMove = 0.0f;
                }
            }
        }
    }

    // Infection has asymmetric player roles: zombies must close for a claw
    // infection, while human Bots keep a firing lane and retreat from zombies.
    // Explicit chat movement orders remain authoritative.
    bool zombieRoleMovement = false;
    if (movementOrder == 0 && !pursuingTransition && !pursuingPickup &&
        !pursuingElevator && !pursuingNearbyLadder && !hazardAction &&
        GunmodZombie_IsActive() && state.enemy && !state.enemy->free && state.enemy->pvPrivateData &&
        state.enemy->v.deadflag == DEAD_NO && state.enemy->v.health > 0.0f &&
        (state.enemy->v.flags & (FL_CLIENT | FL_FAKECLIENT)))
    {
        CBasePlayer* enemyPlayer =
            (CBasePlayer*)CBasePlayer::Instance(&state.enemy->v);
        if (enemyPlayer)
        {
            const bool botIsZombie = GunmodZombie_IsPlayerZombie(player);
            const bool enemyIsZombie = GunmodZombie_IsPlayerZombie(enemyPlayer);
            const Vector toEnemy = state.enemy->v.origin - bot->v.origin;
            const float distance = std::sqrt(toEnemy.x * toEnemy.x +
                toEnemy.y * toEnemy.y);
            const float distance3D = toEnemy.Length();
            const Vector enemyAimPoint = state.enemy->v.origin +
                state.enemy->v.view_ofs * 0.72f;
            const Vector aimDelta = enemyAimPoint - (bot->v.origin + bot->v.view_ofs);
            Vector desiredAngles;
            g_engfuncs.pfnVecToAngles(&aimDelta.x, &desiredAngles.x);
            desiredAngles.x = -desiredAngles.x;
            desiredAngles.z = 0.0f;

            if (botIsZombie && !enemyIsZombie)
            {
                const float desiredYaw = desiredAngles.y;
                viewAngles.x = desiredAngles.x;
                viewAngles.y = desiredYaw;
                viewAngles.z = 0.0f;
                state.yaw = desiredYaw;
                forwardMove = distance > 80.0f
                    ? BOT_ZOMBIE_SPRINT_SPEED : 0.0f;
                sideMove = 0.0f;
                buttons &= static_cast<unsigned short>(~(IN_ATTACK | IN_ATTACK2));
                if (!(buttons & IN_JUMP))
                    buttons &= static_cast<unsigned short>(~IN_DUCK);
                if (distance3D <= 80.0f)
                    buttons |= IN_ATTACK;
                zombieRoleMovement = distance > 80.0f;
            }
            else if (!botIsZombie && enemyIsZombie)
            {
                const float desiredYaw = desiredAngles.y;
                viewAngles.x = desiredAngles.x;
                viewAngles.y = desiredYaw;
                viewAngles.z = 0.0f;
                state.yaw = desiredYaw;

                if (distance < 900.0f)
                {
                    bool retreatBlocked = false;
                    bool retreatSafe = false;
                    TraceForwardAndFloor(bot,
                        NormalizeAngle(desiredYaw + 180.0f),
                        retreatBlocked, retreatSafe);
                    if (!retreatBlocked && retreatSafe)
                    {
                        forwardMove = distance < 680.0f
                            ? -BOT_ZOMBIE_SPRINT_SPEED : 0.0f;
                        sideMove = 0.0f;
                    }
                    else
                    {
                        bool leftBlocked = false, leftSafe = false;
                        bool rightBlocked = false, rightSafe = false;
                        TraceForwardAndFloor(bot,
                            NormalizeAngle(desiredYaw - 90.0f),
                            leftBlocked, leftSafe);
                        TraceForwardAndFloor(bot,
                            NormalizeAngle(desiredYaw + 90.0f),
                            rightBlocked, rightSafe);
                        forwardMove = 0.0f;
                        // sideMove positive is yaw -90 (left in this view),
                        // while negative is yaw +90.
                        if (!leftBlocked && leftSafe)
                            sideMove = BOT_ZOMBIE_SPRINT_SPEED;
                        else if (!rightBlocked && rightSafe)
                            sideMove = -BOT_ZOMBIE_SPRINT_SPEED;
                        else
                            sideMove = 0.0f;
                    }
                    if (!(buttons & IN_JUMP))
                        buttons &= static_cast<unsigned short>(~IN_DUCK);
                    zombieRoleMovement = distance < 680.0f &&
                        (forwardMove < 0.0f || sideMove != 0.0f);
                }
                else
                {
                    forwardMove = 0.0f;
                    sideMove = 0.0f;
                }
            }
        }
    }

    UpdateZombieSprintOverride(state, player, zombieRoleMovement);

    // Keep Co-op bots from collapsing into the same position while following
    // the same human route. Explicit hold orders still take precedence.
    if (movementOrder != 1)
        ApplyBotSeparation(state, forwardMove, sideMove, viewAngles);

    const float movementLimit = zombieRoleMovement
        ? BOT_ZOMBIE_SPRINT_SPEED : BOT_MOVE_SPEED;
    const float clampedForward = ClampFloat(forwardMove, -movementLimit, movementLimit);
    const float clampedSide = ClampFloat(sideMove, -movementLimit, movementLimit);
    const float angles[3] = {viewAngles.x, viewAngles.y, viewAngles.z};

    if (bot->v.flags & FL_FAKECLIENT) {
        RunFakeClientBotFrame(bot, angles, clampedForward,
            clampedSide, buttons, moveMsec);
    } else if (IsServerOwnedNpcBot(bot)) {
        if (GetBotRuntimeMode() == BotRuntimeMode::SinglePlayer) {
            GunmodBot::RunSinglePlayerNpcBotFrame(bot, player, viewAngles,
                clampedForward, clampedSide, buttons, moveMsec);
        } else {
            RunServerOwnedBotFrame(bot, player, viewAngles,
                clampedForward, clampedSide, buttons, moveMsec);
        }
    }

    // Keep authoritative server view and body orientation synchronized.
    bot->v.v_angle = viewAngles;
    bot->v.angles.x = 0.0f;
    bot->v.angles.y = viewAngles.y;
    bot->v.angles.z = 0.0f;

    const bool groundedAfterMove = (bot->v.flags & FL_ONGROUND) != 0;
    const bool plannedDropJump =
        state.pendingDropTraversal == DropTraversal::Jump ||
        state.pendingDropTraversal == DropTraversal::KzChain;
    const bool plannedControlledDrop =
        state.pendingDropTraversal == DropTraversal::ControlledDrop;
    const bool meaningfulFall =
        state.lastGroundedOrigin.z - bot->v.origin.z > 32.0f;
    const bool hasHorizontalIntent =
        std::fabs(forwardMove) > 15.0f || std::fabs(sideMove) > 15.0f;
    const bool leftGroundForDrop = state.wasGrounded && !groundedAfterMove &&
        (!(buttons & IN_JUMP) || plannedDropJump) &&
        (plannedDropJump || plannedControlledDrop || meaningfulFall) &&
        (plannedDropJump || bot->v.velocity.z <= 1.0f) && hasHorizontalIntent;
    // Start tracking a normal walk-off only after the bot has actually fallen
    // more than a short stair step. This avoids treating every descending
    // stair tread as a dangerous fall.
    const bool continuedOffEdge = !groundedAfterMove && !state.dropTracking &&
        !state.wasGrounded && meaningfulFall && bot->v.velocity.z < -80.0f &&
        hasHorizontalIntent;
    if (leftGroundForDrop || continuedOffEdge) {
        state.dropTracking = true;
        state.dropStartTime = now;
        state.dropStartHealth = bot->v.health;
        state.dropEdgeOrigin = state.lastGroundedOrigin;
        Vector horizontalVelocity(bot->v.velocity.x, bot->v.velocity.y, 0.0f);
        if (horizontalVelocity.Length() > 1.0f) {
            state.dropDirection = horizontalVelocity.Normalize();
        } else {
            const float yawRadians = viewAngles.y * 0.01745329252f;
            state.dropDirection = Vector(std::cos(yawRadians), std::sin(yawRadians), 0.0f);
        }
        Vector landing = g_vecZero;
        float dropHeight = 0.0f;
        bool hullValid = false, hazardFree = false;
        const float dropYaw = std::atan2(state.dropDirection.y,
            state.dropDirection.x) * 57.29577951f;
        const bool landingVisible = BuildDropLanding(bot, dropYaw, landing,
            dropHeight, hullValid, hazardFree, 0.0f);
        const float safeDrop = MaxSafeFallDrop(bot, bot->v.velocity.z);
        state.dropMisjudged = !landingVisible || !hullValid || !hazardFree ||
            dropHeight > safeDrop;
        float gravity = CVAR_GET_FLOAT("sv_gravity");
        if (gravity < 1.0f) gravity = 800.0f;
        gravity *= bot->v.gravity > 0.0f ? bot->v.gravity : 1.0f;
        const float impactSpeed = landingVisible
            ? std::sqrt(std::max(0.0f, 2.0f * gravity * dropHeight)) : 1000.0f;
        state.dropPredictedDamage = std::max(0.0f, (impactSpeed - 580.0f) * 0.01f);
    }
    if (groundedAfterMove) {
        state.lastGroundedOrigin = bot->v.origin;
        if (!state.dropTracking)
            state.pendingDropTraversal = DropTraversal::WalkOff;
    }
    state.wasGrounded = groundedAfterMove;
    state.lastHealth = bot->v.health;

    if (now - state.lastProgressCheck >= 1.2f) {
        const float moved = DistanceSquared(bot->v.origin, state.lastOrigin);
        if ((std::fabs(forwardMove) > 80.0f || std::fabs(sideMove) > 80.0f) &&
            moved < 18.0f * 18.0f) {
            ++state.stuckCount;
            if (GunmodCTF_IsActive() && state.stuckCount >= 1)
                state.ctfRouteUntil = 0.0f;

            if (GetBotRuntimeMode() != BotRuntimeMode::SinglePlayer) {
                // Invalidate every short-lived route cache after real movement
                // failure. Otherwise a follow/CTF detour can keep sending the
                // Bot back into the same corner after its heading changes.
                state.navigationGoalValid = false;
                state.followRouteUntil = 0.0f;
                state.ctfRouteUntil = 0.0f;
                state.nextForwardFanScan = now + 0.45f;

                float escapeYaw = state.yaw;
                if (FindSafeHeading(bot, state.yaw, escapeYaw)) {
                    state.yaw = escapeYaw;
                } else {
                    state.yaw = NormalizeAngle(state.yaw + 180.0f);
                }
                state.nextWander = now + 0.75f;
            } else {
                // Keep the legacy single-player NPC movement policy unchanged.
                state.yaw = NormalizeAngle(state.yaw +
                    g_engfuncs.pfnRandomFloat(105.0f, 175.0f));
                state.nextWander = now + 0.5f;
            }
        } else if (state.stuckCount > 0) {
            --state.stuckCount;
        }
        state.lastOrigin = bot->v.origin;
        state.lastProgressCheck = now;
    }
}

void BotAddCommand() {
    const char* name = g_engfuncs.pfnCmd_Argc() > 1 ? g_engfuncs.pfnCmd_Argv(1) : nullptr;
    if (CreateBot(name)) {
        const int desired = ClampInt(static_cast<int>(CVAR_GET_FLOAT("gm_bot_quota")), 0, MAX_GUNMOD_BOTS);
        CVAR_SET_FLOAT("gm_bot_quota", static_cast<float>(desired > CountBots() ? desired : CountBots()));
    }
}

bool BotMatchesSelector(edict_t* entity, const char* requested) {
    if (!entity || entity->free || !requested || !requested[0])
        return false;
    if (entity->v.netname && !std::strcmp(STRING(entity->v.netname), requested))
        return true;
    char* info = g_engfuncs.pfnGetInfoKeyBuffer
        ? g_engfuncs.pfnGetInfoKeyBuffer(entity) : nullptr;
    const char* infoName = info && g_engfuncs.pfnInfoKeyValue
        ? g_engfuncs.pfnInfoKeyValue(info, "name") : nullptr;
    return infoName && !std::strcmp(infoName, requested);
}

void BotKickCommand() {
    const char* requested = g_engfuncs.pfnCmd_Argc() > 1 ? g_engfuncs.pfnCmd_Argv(1) : "";
    if (!requested[0] || !std::strcmp(requested, "all")) {
        RemoveAllBots();
        CVAR_SET_FLOAT("gm_bot_quota", 0.0f);
        Print("[Gunmod Bot] Removed all bots.\n");
        return;
    }
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        if (BotMatchesSelector(g_bots[i].entity, requested)) {
            RemoveBotAt(i);
            CVAR_SET_FLOAT("gm_bot_quota", static_cast<float>(CountBots()));
            Print("[Gunmod Bot] Removed requested bot.\n");
            return;
        }
    }
    Print("[Gunmod Bot] No bot with that name was found.\n");
}

void BotKillCommand() {
    // No argument is the convenient all-Bot form.
    const char* requested = g_engfuncs.pfnCmd_Argc() > 1
        ? g_engfuncs.pfnCmd_Argv(1) : "all";
    const bool killAll = !requested || !requested[0] ||
        std::strcmp(requested, "all") == 0;

    int killed = 0;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        edict_t* entity = g_bots[i].entity;
        if (!entity || entity->free ||
            (!killAll && !BotMatchesSelector(entity, requested)))
            continue;

        CBasePlayer* player =
            static_cast<CBasePlayer*>(CBasePlayer::Instance(&entity->v));
        if (!player || !player->IsFullyAlive())
            continue;

        // Bypass TakeDamage: teammate/friendly-fire filters must not prevent
        // an explicit administrator bot_kill command from killing its target.
        // Keep the normal Killed -> GameRules::PlayerKilled path so each mode
        // still applies its own death, observer and respawn rules.
        player->m_buddha = false;
        player->pev->health = 0.0f;
        player->Killed(&entity->v, &entity->v, GIB_NEVER);
        ++killed;
    }

    char message[112];
    std::snprintf(message, sizeof(message),
        "[Gunmod Bot] Killed %d bot(s).\n", killed);
    Print(message);
}
void BotDifficultyCommand() {
    if (g_engfuncs.pfnCmd_Argc() < 2) {
        char message[96];
        std::snprintf(message, sizeof(message),
            "[Gunmod Bot] Difficulty is %d (range 1-5).\n",
            ClampInt(static_cast<int>(CVAR_GET_FLOAT("gm_bot_skill")), 1, 5));
        Print(message);
        return;
    }

    const int difficulty = ClampInt(std::atoi(g_engfuncs.pfnCmd_Argv(1)), 1, 5);
    CVAR_SET_FLOAT("gm_bot_skill", static_cast<float>(difficulty));
    char message[96];
    std::snprintf(message, sizeof(message),
        "[Gunmod Bot] Difficulty set to %d (1=easy, 5=hard).\n", difficulty);
    Print(message);
}

void BotQuotaCommand() {
    if (g_engfuncs.pfnCmd_Argc() < 2) {
        char message[96];
        std::snprintf(message, sizeof(message), "gm_bot_quota is %d\n", static_cast<int>(CVAR_GET_FLOAT("gm_bot_quota")));
        Print(message);
        return;
    }
    const int quota = ClampInt(std::atoi(g_engfuncs.pfnCmd_Argv(1)), 0, MAX_GUNMOD_BOTS);
    CVAR_SET_FLOAT("gm_bot_quota", static_cast<float>(quota));
}

void BotPauseCommand() {
    g_aiPaused = true;
    Print("[Gunmod Bot] AI paused; bots remain connected.\n");
}

void BotResumeCommand() {
    g_aiPaused = false;
    Print("[Gunmod Bot] AI resumed.\n");
}

void BotStopCommand() {
    if (g_engfuncs.pfnCmd_Argc() < 2) {
        Print(g_aiPaused
            ? "[Gunmod Bot] bot_stop is 1 (AI stopped). Usage: bot_stop <0|1>\n"
            : "[Gunmod Bot] bot_stop is 0 (AI running). Usage: bot_stop <0|1>\n");
        return;
    }

    const char* value = g_engfuncs.pfnCmd_Argv(1);
    if (!value || (std::strcmp(value, "0") != 0 &&
                   std::strcmp(value, "1") != 0)) {
        Print("[Gunmod Bot] Usage: bot_stop <0|1> (1=stop, 0=resume).\n");
        return;
    }

    g_aiPaused = std::strcmp(value, "1") == 0;
    Print(g_aiPaused
        ? "[Gunmod Bot] bot_stop 1: all Bot AI stopped.\n"
        : "[Gunmod Bot] bot_stop 0: all Bot AI resumed.\n");
}

void BotSuperCommand() {
    const int argc = g_engfuncs.pfnCmd_Argc();
    if (argc < 2) {
        Print("[Gunmod Bot] Usage: bot_super <bot_name> [0|1]\n");
        return;
    }
    const char* requested = g_engfuncs.pfnCmd_Argv(1);
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        BotState& state = g_bots[i];
        edict_t* entity = state.entity;
        if (!entity || entity->free || !entity->v.netname ||
            std::strcmp(STRING(entity->v.netname), requested) != 0)
            continue;
        const bool enabled = argc < 3 || std::atoi(g_engfuncs.pfnCmd_Argv(2)) != 0;
        state.superMode = enabled;
        if (enabled) {
            // Super mode owns the complete specialty arsenal. Give each
            // supported weapon through the normal inventory API; no client
            // code or direct inventory-slot mutation is involved.
            static const char* allSpecialtyWeapons[] = {
                "weapon_shotgun", "weapon_9mmAR", "weapon_9mmhandgun",
                "weapon_357", "weapon_crossbow", "weapon_rpg", "weapon_gauss",
                "weapon_ar2", "weapon_tripmine", "weapon_egon",
                "weapon_hornetgun", "weapon_displacer", "weapon_handgrenade",
                "weapon_satchel", "weapon_snark", "weapon_gateofbabylon",
                "weapon_big_cock"
            };
            CBasePlayer* superPlayer = (CBasePlayer*)CBasePlayer::Instance(&entity->v);
            if (superPlayer) {
                for (unsigned int weaponIndex = 0;
                     weaponIndex < sizeof(allSpecialtyWeapons) / sizeof(allSpecialtyWeapons[0]);
                     ++weaponIndex) {
                    if (!FindBotWeapon(superPlayer, allSpecialtyWeapons[weaponIndex]))
                        superPlayer->GiveNamedItem(allSpecialtyWeapons[weaponIndex]);
                    GrantSpecialtyWeaponAmmo(superPlayer, allSpecialtyWeapons[weaponIndex]);
                }
                superPlayer->SwitchToBestWeapon();
            }
        }
        state.weaponTacticClass = nullptr;
        state.weaponTacticNextFire = 0.0f;
        state.weaponTacticReleaseAt = 0.0f;
        state.weaponTacticGrenadeCooking = false;
        state.weaponTacticSatchelPlaced = false;
        state.nextThink = gpGlobals ? gpGlobals->time : 0.0f;
        state.nextEnemyScan = state.nextThink;
        state.nextWeaponEvaluation = state.nextThink;
        Print(enabled
            ? "[Gunmod Bot] Super mode enabled for selected bot.\n"
            : "[Gunmod Bot] Super mode disabled for selected bot.\n");
        return;
    }
    Print("[Gunmod Bot] Bot name not found. Super mode is per-bot only.\n");
}

void BotStatusCommand() {
    char message[160];
    int superCount = 0;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i)
        if (IsLiveBotEntity(g_bots[i].entity) && g_bots[i].superMode)
            ++superCount;
    std::snprintf(message, sizeof(message), "[Gunmod Bot] active=%d quota=%d skill=%d super_bots=%d paused=%s\n",
        CountBots(), static_cast<int>(CVAR_GET_FLOAT("gm_bot_quota")),
        ClampInt(static_cast<int>(CVAR_GET_FLOAT("gm_bot_skill")), 1, 5),
        superCount, g_aiPaused ? "yes" : "no");
    Print(message);
}
} // namespace

bool IsCoopModeActive() {
    return IsCoopModeActiveImpl();
}

bool IsAIStopped() {
    return g_aiPaused;
}

bool GunmodBot_IsBotEntity(edict_t* entity) {
    return IsLiveBotEntity(entity);
}

void GunmodBot_EndPlayerMove(edict_t* player) {
    if (g_singlePlayerCollisionOwner && player &&
        player != g_singlePlayerCollisionOwner)
        return;

    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        edict_t* bot = g_singlePlayerSuppressedBots[i];
        if (bot && !bot->free &&
            bot->serialnumber == g_singlePlayerSuppressedBotSerials[i] &&
            g_bots[i].entity == bot && IsLiveBotEntity(bot)) {
            bot->v.solid = g_singlePlayerSuppressedBotSolids[i];
        }
        g_singlePlayerSuppressedBots[i] = nullptr;
        g_singlePlayerSuppressedBotSerials[i] = 0;
        g_singlePlayerSuppressedBotSolids[i] = SOLID_NOT;
    }
    g_singlePlayerCollisionOwner = nullptr;
}

void GunmodBot_BeginPlayerMove(edict_t* player) {
    // PlayerPreThink is immediately before the local player's movement.
    // Hide only the NPC Bot hulls for this movement pass, then restore them
    // at the start of PlayerPostThink, before weapon traces are performed.
    if (!player || player->free || !gpGlobals || !g_pGameRules ||
        g_pGameRules->IsMultiplayer() ||
        !(player->v.flags & FL_CLIENT) ||
        (player->v.flags & FL_FAKECLIENT))
        return;

    if (g_singlePlayerCollisionOwner)
        GunmodBot_EndPlayerMove(g_singlePlayerCollisionOwner);

    g_singlePlayerCollisionOwner = player;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        edict_t* bot = g_bots[i].entity;
        if (!IsLiveBotEntity(bot) || (bot->v.flags & FL_FAKECLIENT))
            continue;

        g_singlePlayerSuppressedBots[i] = bot;
        g_singlePlayerSuppressedBotSerials[i] = bot->serialnumber;
        g_singlePlayerSuppressedBotSolids[i] = bot->v.solid;
        bot->v.solid = SOLID_NOT;
    }
}

int GunmodBot_GetBotSlot(edict_t* entity) {
    return BotSlot(entity);
}

bool GunmodBot_ApplyChatCommand(edict_t* sender, const char* message) {
    if (!sender || sender->free || !message || !message[0] || !gpGlobals)
        return false;
    CBasePlayer* senderPlayer = (CBasePlayer*)CBasePlayer::Instance(&sender->v);
    if (!senderPlayer || !senderPlayer->pev)
        return false;

    const char* cursor = message;
    while (*cursor == ' ' || *cursor == '\t')
        ++cursor;
    char requestedId[12] = {};
    unsigned int idLength = 0;
    while (idLength < sizeof(requestedId) - 1 &&
           cursor[idLength] >= '0' && cursor[idLength] <= '9')
        ++idLength;
    if (idLength > 0) {
        std::memcpy(requestedId, cursor, idLength);
        requestedId[idLength] = '\0';
    }

    const bool allBots = std::strstr(message, "全部") ||
        std::strstr(message, "所有") || std::strstr(message, "大家") ||
        std::strstr(message, "全体") || std::strstr(message, "都") ||
        std::strstr(message, "bots") || std::strstr(message, "everyone");
    const bool hold = std::strstr(message, "别动") ||
        std::strstr(message, "不要动") || std::strstr(message, "站这") ||
        std::strstr(message, "待在这") || std::strstr(message, "等我") ||
        std::strstr(message, "原地") || std::strstr(message, "停下") ||
        std::strstr(message, "停在这") || std::strstr(message, "防守") ||
        std::strstr(message, "守住") || std::strstr(message, "stay") ||
        std::strstr(message, "hold position") || std::strstr(message, "wait");
    const bool ceaseFire = std::strstr(message, "别打了") ||
        std::strstr(message, "不要打了") || std::strstr(message, "别攻击") ||
        std::strstr(message, "停止攻击") || std::strstr(message, "停火") ||
        std::strstr(message, "不要开火") || std::strstr(message, "别开枪") ||
        std::strstr(message, "别互殴") || std::strstr(message, "停止射击") ||
        std::strstr(message, "hold fire") || std::strstr(message, "ceasefire");
    const bool follow = std::strstr(message, "跟着我") ||
        std::strstr(message, "跟随我") || std::strstr(message, "跟我走") ||
        std::strstr(message, "跟我来") || std::strstr(message, "跟上") ||
        std::strstr(message, "跟随") || std::strstr(message, "集合") ||
        std::strstr(message, "回来") || std::strstr(message, "保护我") ||
        std::strstr(message, "掩护我") || std::strstr(message, "follow me") ||
        std::strstr(message, "regroup");
    const bool retreat = std::strstr(message, "撤退") ||
        std::strstr(message, "撤回来") || std::strstr(message, "后退") ||
        std::strstr(message, "撤离") || std::strstr(message, "fall back") ||
        std::strstr(message, "retreat");
    const bool advance = std::strstr(message, "进攻") ||
        std::strstr(message, "攻击") || std::strstr(message, "往前走") ||
        std::strstr(message, "前进") || std::strstr(message, "去那里") ||
        std::strstr(message, "去那边") || std::strstr(message, "那里") ||
        std::strstr(message, "向前") || std::strstr(message, "冲") ||
        std::strstr(message, "推进") || std::strstr(message, "占领") ||
        std::strstr(message, "advance") || std::strstr(message, "attack") ||
        std::strstr(message, "move forward");
    const bool crouch = std::strstr(message, "蹲下") ||
        std::strstr(message, "蹲着") || std::strstr(message, "低姿态") ||
        std::strstr(message, "crouch");
    const bool jump = std::strstr(message, "跳一下") ||
        std::strstr(message, "跳起来") || std::strstr(message, "jump");
    const bool hasBehavior = hold || ceaseFire || follow || retreat ||
        advance || crouch || jump;
    if (!hasBehavior || (!allBots && idLength == 0))
        return false;

    const bool coopMode = IsCoopModeActive();
    const char* senderName = senderPlayer->pev->netname
        ? STRING(senderPlayer->pev->netname) : "";
    const bool authorized = std::strcmp(senderName, "Cgjfmgslcjc") == 0;
    if (!coopMode && !authorized) {
        if (std::strstr(message, "扎啤吧")) {
            edict_t* responder = nullptr;
            for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
                if (g_bots[i].entity && !g_bots[i].entity->free) {
                    responder = g_bots[i].entity;
                    break;
                }
            }
            if (responder)
                GunmodBotChat_QueueReply(responder,
                    "扎啤吧？你先问问我们听不听你的。", gpGlobals->time + 0.25f, 0);
            return true;
        }
        return false;
    }

    const int requestedNumber = idLength > 0 ? std::atoi(requestedId) : -1;
    const float now = gpGlobals->time;
    const float playerYaw = senderPlayer->pev->v_angle.y;
    int affected = 0;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        BotState& state = g_bots[i];
        edict_t* bot = state.entity;
        if (!IsLiveBotEntity(bot))
            continue;

        bool selected = allBots;
        if (!selected && requestedNumber >= 0) {
            const char* name = bot->v.netname ? STRING(bot->v.netname) : "";
            const size_t length = std::strlen(name);
            size_t suffixStart = length;
            while (suffixStart > 0 && name[suffixStart - 1] >= '0' &&
                   name[suffixStart - 1] <= '9')
                --suffixStart;
            if (suffixStart < length)
                selected = std::atoi(name + suffixStart) == requestedNumber;
        }
        if (!selected)
            continue;

        // Build a fresh combined order from every matching keyword in this
        // message. A later message replaces old movement orders instead of
        // accidentally inheriting a previous follow/hold state.
        state.chatCommandMode = (hold ? 1 : 0) | (advance ? 2 : 0) |
            (follow ? 4 : 0) | (retreat ? 8 : 0) |
            (crouch ? 16 : 0) | (jump ? 32 : 0);
        if (follow)
            state.chatCommandTarget = sender;
        if (advance || retreat)
            state.chatCommandYaw = playerYaw;
        if (hold || advance || follow || retreat || crouch || jump)
            state.chatCommandUntil = now + (follow ? 20.0f : (hold ? 20.0f : 6.0f));
        if (ceaseFire) {
            state.chatCeaseFireUntil = now + 15.0f;
            state.enemy = nullptr;
            state.chatTrackedEnemy = nullptr;
            state.weaponTacticGrenadeCooking = false;
            state.weaponTacticReleaseAt = 0.0f;
            state.weaponTacticNextFire = now + 1.0f;
            state.gaussChargeStart = 0.0f;
            if (state.portalStage)
                ResetPortalAssault(state);
            state.portalTarget = nullptr;
        }
        ++affected;
    }
    return affected > 0;
}

void GunmodBot_RegisterCommands() {
    CVAR_REGISTER(&gm_bot_quota);
    CVAR_REGISTER(&gm_bot_skill);
    CVAR_REGISTER(&gm_bot_enabled);
    CVAR_REGISTER(&gm_bot_debug);

    g_engfuncs.pfnAddServerCommand("bot_add", BotAddCommand);
    // Traditional Half-Life community bot command alias.
    g_engfuncs.pfnAddServerCommand("addbot", BotAddCommand);
    g_engfuncs.pfnAddServerCommand("bot_super", BotSuperCommand);
    g_engfuncs.pfnAddServerCommand("bot_kick", BotKickCommand);
    g_engfuncs.pfnAddServerCommand("bot_remove", BotKickCommand);
    g_engfuncs.pfnAddServerCommand("bot_kill", BotKillCommand);
    g_engfuncs.pfnAddServerCommand("bot_difficulty", BotDifficultyCommand);
    g_engfuncs.pfnAddServerCommand("bot_skill", BotDifficultyCommand);
    g_engfuncs.pfnAddServerCommand("bot_quota", BotQuotaCommand);
    g_engfuncs.pfnAddServerCommand("bot_pause", BotPauseCommand);
    g_engfuncs.pfnAddServerCommand("bot_resume", BotResumeCommand);
    // ZBot-compatible global AI stop toggle: 1 stops, 0 resumes. This state is also queried by the single-player NPC frame.
    g_engfuncs.pfnAddServerCommand("bot_stop", BotStopCommand);
    g_engfuncs.pfnAddServerCommand("bot_status", BotStatusCommand);
    CVAR_REGISTER(&gm_bot_hobby_enabled);
    CVAR_REGISTER(&gm_bot_hobby_spawn_chance);
    CVAR_REGISTER(&gm_bot_panic_fall);
    CVAR_REGISTER(&gm_bot_panic_chance);
    CVAR_REGISTER(&gm_bot_chat_language);
    CVAR_REGISTER(&gm_bot_separation);
    CVAR_REGISTER(&gm_bot_separation_distance);
}

void GunmodBot_CaptureCoopLoadouts() {
    // This persistence hook belongs only to Co-op, not every ally mode.
    if (!IsCoopModeActive())
        return;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        edict_t* bot = g_bots[i].entity;
        if (!IsLiveBotEntity(bot) || !bot->pvPrivateData)
            continue;
        CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
        CaptureBotLoadout(i, player);
    }
}

void GunmodBot_Think() {
    if (!gpGlobals)
        return;

    // Restore any Bot hull left suppressed by an unusual player lifecycle
    // path before the next physics frame begins.
    if (g_singlePlayerCollisionOwner)
        GunmodBot_EndPlayerMove(g_singlePlayerCollisionOwner);

    const float now = gpGlobals->time;
    // Keep entity cleanup active even when Cbot AI itself is disabled.
    GunmodRules_RunMaintenance();
    const std::uint32_t currentMapCrc = CurrentBotMapCrc();
    if (currentMapCrc != g_botDropMapCrc) {
        g_botDropMapCrc = currentMapCrc;
        g_botDropMemory.ResetForMap(currentMapCrc);
        g_botPlayerModelCount = 0;
        std::memset(g_botPlayerModels, 0, sizeof(g_botPlayerModels));
        g_botPlayerModelsScanned = false;
        g_botModelShuffleCount = 0;
        g_botModelShuffleCursor = 0;
        g_botModelLastSelected = -1;
        g_botPlayerModelsNextScanTime = now;
        // Some Xash3D transitions retain FakeClients; others recreate them.
        // Restore retained bots here, while CreateBot handles recreated slots.
        for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
            edict_t* bot = g_bots[i].entity;
            if (IsLiveBotEntity(bot) && bot->pvPrivateData) {
                CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
                if (IsCoopModeActive())
                    RestoreBotLoadout(i, player);
                else
                    g_botLoadouts[i].valid = false;
            }
        }
    }

    // Scan after the current map's VFS state is established. Empty or early
    // search results remain retryable and cannot lock every Bot to a fallback.
    ScanBotPlayerModels();
    EnsureBotModelsAssigned();

    if (g_lastGlobalTime >= 0.0f && now < g_lastGlobalTime) {
        g_nextBotQuotaRetry = now;
        for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
            if (!IsLiveBotEntity(g_bots[i].entity)) {
                g_bots[i] = BotState();
                continue;
            }
            {
                BotState& state = g_bots[i];
                state.enemy = nullptr;
                state.pickupTarget = nullptr;
                state.chatTrackedEnemy = nullptr;
                state.dropTracking = false;
                state.dropMisjudged = false;
                state.panicReacted = false;
                state.deathChatSent = false;
                state.wasGrounded = (state.entity->v.flags & FL_ONGROUND) != 0;
                state.lastGroundedOrigin = state.entity->v.origin;
                state.lastHealth = state.entity->v.health;
                state.elevatorPlatform = nullptr;
                state.portalTarget = nullptr;
                state.portalStage = 0;
                state.portalCrowbarThrows = 0;
                state.portalTeleportSerial = 0;
                state.portalDeadline = 0.0f;
                state.portalRetryAfter = now;
                state.portalCrowbarNextThrow = 0.0f;
                state.gaussChargeStart = 0.0f;
                state.gaussNextCharge = now;
                state.gaussJumpStage = 0;
                state.gaussJumpCooldown = now;
                state.weaponTacticClass = nullptr;
                state.weaponTacticGrenadeCooking = false;
                state.weaponTacticReleaseAt = 0.0f;
                state.weaponTacticSatchelPlaced = false;
                state.weaponTacticNextFire = now;
                state.nextWeaponEvaluation = now;
                state.nextElevatorScan = now;
                state.nextStrafe = now;
                state.nextAimJitter = now;
                state.nextKZStrafe = now;
                state.nextObstacleJump = now;
                state.elevatorWaitUntil = 0.0f;
                state.chatCommandMode = 0;
                state.chatCommandUntil = 0.0f;
                state.chatCommandYaw = state.entity->v.v_angle.y;
                state.chatCommandTarget = nullptr;
                state.chatCeaseFireUntil = 0.0f;
                state.nextThink = now;
                state.lastThinkTime = now;
                state.nextEnemyScan = now;
                state.nextWander = now + 1.0f;
                state.lastProgressCheck = now;
                state.lastOrigin = state.entity->v.origin;
                state.stuckCount = 0;
            }
        }
    }
    g_lastGlobalTime = now;

    if (CVAR_GET_FLOAT("gm_bot_enabled") == 0.0f)
        return;

    const int requestedQuota = ClampInt(
        static_cast<int>(CVAR_GET_FLOAT("gm_bot_quota")), 0, MAX_GUNMOD_BOTS);
    const bool singlePlayerMode = g_pGameRules &&
        !g_pGameRules->IsMultiplayer();
    const int humanClients = CountHumanClients();
    // Multiplayer FakeClients wait for the first connected human. Single-
    // player NPC companions are server-owned edicts and must not be blocked
    // by a client-slot count that can be zero during map initialization.
    const int quota = requestedQuota;
    if (!singlePlayerMode && humanClients <= 0 && requestedQuota > 0) {
        g_nextBotQuotaRetry = now + 0.5f;
    } else if (now >= g_nextBotQuotaRetry) {
        while (CountBots() < quota) {
            if (!CreateBot(nullptr)) {
                // Retry later if the edict pool or game mode is not ready.
                g_nextBotQuotaRetry = now + 2.0f;
                break;
            }
        }
    }
    while (CountBots() > quota) {
        for (int i = MAX_GUNMOD_BOTS - 1; i >= 0; --i) {
            if (g_bots[i].entity && !g_bots[i].entity->free) {
                RemoveBotAt(i);
                break;
            }
        }
    }

    if (g_aiPaused)
        return;

    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i) {
        BotState& state = g_bots[i];
        if (!IsLiveBotEntity(state.entity)) {
            state = BotState();
            continue;
        }
        if (now < state.nextThink)
            continue;
        // Independent phases keep bots from firing and turning in lockstep.
        state.nextThink = now + (state.superMode ? 0.02f : BOT_THINK_INTERVAL);
        ThinkBot(state, now);
    }
}
// Drop stale player targets whenever Infection changes team assignments.
// This touches only multiplayer Bot combat references; single-player NPC Bot
// state and behavior remain untouched.
void GunmodBot_ResetZombieRoundRelations()
{
    if (!GunmodZombie_IsActive())
        return;

    const float now = gpGlobals ? gpGlobals->time : 0.0f;
    for (int i = 0; i < MAX_GUNMOD_BOTS; ++i)
    {
        BotState& state = g_bots[i];
        if (!IsLiveBotEntity(state.entity))
            continue;
        state.enemy = nullptr;
        state.chatTrackedEnemy = nullptr;
        state.portalTarget = nullptr;
        state.nextEnemyScan = now;
        state.gaussChargeStart = 0.0f;
        state.weaponTacticGrenadeCooking = false;
        state.weaponTacticReleaseAt = 0.0f;
    }
}

} // namespace GunmodBot