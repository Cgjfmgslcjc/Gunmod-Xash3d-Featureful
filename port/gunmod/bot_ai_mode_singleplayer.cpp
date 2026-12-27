#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "relationship.h"

#include <cmath>
#include <cstdio>
#include <cstring>

extern globalvars_t* gpGlobals;

// This NPC occupies an ordinary monster edict, not a network player slot.
// CBasePlayer supplies an independent weapon/ammo inventory and health state;
// IsPlayer=false makes the engine and NPC relationship system treat it as an ally NPC.
class CGunmodServerBotNPC : public CBasePlayer {
public:
    bool IsNetClient() override { return false; }
    bool IsPlayer() override { return false; }
    int Classify() override { return CLASS_PLAYER; }
    void UpdateClientData() override {}
    void Spawn() override {
        CBasePlayer::Spawn();
        pev->flags &= ~FL_CLIENT;
        pev->flags |= FL_MONSTER;
    }
};
LINK_ENTITY_TO_CLASS(monster_gunmod_bot, CGunmodServerBotNPC)

namespace GunmodBot {

// Find the actual local player. The companion itself is not a client and
// therefore never appears in the engine's maxClients range.
edict_t* GunmodBot_SinglePlayerFindHuman()
{
    if (!gpGlobals || !g_engfuncs.pfnPEntityOfEntIndex)
        return nullptr;
    for (int i = 1; i <= gpGlobals->maxClients; ++i) {
        edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!candidate || candidate->free || !candidate->pvPrivateData ||
            (candidate->v.flags & FL_FAKECLIENT))
            continue;
        CBasePlayer* human = (CBasePlayer*)CBasePlayer::Instance(&candidate->v);
        if (human && !human->IsObserver())
            return candidate;
    }
    return nullptr;
}

// Create an independent player entity for single-player. No sv_client_t,
// ClientConnect, ClientPutInServer or shared player inventory is involved.
edict_t* GunmodBot_SinglePlayerCreateEntity(
    const char* name, const char* selectedModel, edict_t* human)
{
    if (!name || !human || human->free || !g_engfuncs.pfnCreateNamedEntity)
        return nullptr;

    edict_t* entity = g_engfuncs.pfnCreateNamedEntity(ALLOC_STRING("monster_gunmod_bot"));
    if (!entity || entity->free)
        return nullptr;
    if (DispatchSpawn(entity) < 0) {
        g_engfuncs.pfnRemoveEntity(entity);
        return nullptr;
    }

    const float yaw = human->v.angles.y * 0.017453292519943295f;
    const Vector forward(std::cos(yaw), std::sin(yaw), 0.0f);
    const Vector right(std::sin(yaw), -std::cos(yaw), 0.0f);
    const Vector offsets[] = {
        right * 72.0f, right * -72.0f,
        forward * -88.0f, forward * 104.0f,
        right * 112.0f + forward * -48.0f,
        right * -112.0f + forward * -48.0f
    };
    for (unsigned int i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        const Vector candidateOrigin = human->v.origin + offsets[i];
        TraceResult placement;
        UTIL_TraceHull(candidateOrigin, candidateOrigin, dont_ignore_monsters,
            1, entity, &placement);
        if (placement.fStartSolid || placement.fAllSolid)
            continue;
        SET_ORIGIN(entity, candidateOrigin);
        entity->v.groundentity = nullptr;
        entity->v.flags &= ~FL_ONGROUND;
        break;
    }

    entity->v.netname = ALLOC_STRING(name);
    entity->v.movetype = MOVETYPE_STEP;
    entity->v.flags |= FL_MONSTER;
    entity->v.flags &= ~(FL_CLIENT | FL_FAKECLIENT);
    entity->v.solid = SOLID_SLIDEBOX;
    entity->v.takedamage = DAMAGE_AIM;
    if (selectedModel && selectedModel[0]) {
        char modelPath[96] = {};
        std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
            selectedModel, selectedModel);
        SET_MODEL(entity, modelPath);
    }
    return entity;
}

void GunmodBot_SinglePlayerDeathThink(
    edict_t* bot, CBasePlayer* player, unsigned short buttons)
{
    if (!bot || !player)
        return;
    bot->v.button = buttons;
    player->PlayerDeathThink();
    bot->v.button = 0;
}

void GunmodBot_SinglePlayerRestoreRespawnState(
    edict_t* bot, const char* selectedModel)
{
    if (!bot || bot->free)
        return;
    bot->v.movetype = MOVETYPE_STEP;
    bot->v.flags |= FL_MONSTER;
    bot->v.flags &= ~(FL_CLIENT | FL_FAKECLIENT);
    bot->v.solid = SOLID_SLIDEBOX;
    bot->v.takedamage = DAMAGE_AIM;
    if (selectedModel && selectedModel[0]) {
        char modelPath[96] = {};
        std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
            selectedModel, selectedModel);
        SET_MODEL(bot, modelPath);
    }
}

void GunmodBot_SinglePlayerRunFrame(
    edict_t* bot, CBasePlayer* player, const Vector& viewAngles,
    float forwardMove, float sideMove, unsigned short buttons,
    unsigned char moveMsec)
{
    if (!bot || !player)
        return;

    bot->v.v_angle = viewAngles;
    bot->v.angles.x = 0.0f;
    bot->v.angles.y = viewAngles.y;
    bot->v.angles.z = 0.0f;
    bot->v.button = buttons;
    player->PreThink();

    const float yaw = viewAngles.y * 0.017453292519943295f;
    const float forwardX = std::cos(yaw);
    const float forwardY = std::sin(yaw);
    const float targetX = forwardX * forwardMove - forwardY * sideMove;
    const float targetY = forwardY * forwardMove + forwardX * sideMove;
    const float dt = static_cast<float>(moveMsec) * 0.001f;
    const float maxDelta = 900.0f * dt;
    const float dx = targetX - bot->v.velocity.x;
    const float dy = targetY - bot->v.velocity.y;
    const float delta = std::sqrt(dx * dx + dy * dy);
    if (delta > maxDelta && delta > 0.001f) {
        bot->v.velocity.x += dx * (maxDelta / delta);
        bot->v.velocity.y += dy * (maxDelta / delta);
    } else {
        bot->v.velocity.x = targetX;
        bot->v.velocity.y = targetY;
    }

    if ((buttons & IN_JUMP) && (bot->v.flags & FL_ONGROUND) &&
        !(bot->v.flags & FL_DUCKING)) {
        bot->v.velocity.z = 270.0f;
        bot->v.flags &= ~FL_ONGROUND;
    }
    player->PostThink();
}

namespace {
constexpr float BOT_SP_MAX_SIGHT = 2048.0f;

float BotSPDistanceSquared(const Vector& a, const Vector& b)
{
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return x * x + y * y + z * z;
}
} // namespace

// Single-player companion behavior is isolated from both multiplayer modes.
bool GunmodBot_ModeIsSinglePlayer()
{
    return gpGlobals && gpGlobals->deathmatch == 0 &&
        g_pGameRules && !g_pGameRules->IsMultiplayer();
}

// Single-player companions select the nearest visible hostile NPC. Unlike
// Co-op, target scoring is not weighted by pressure on a human teammate.
edict_t* GunmodBot_SinglePlayerFindEnemy(edict_t* bot, bool superMode)
{
    (void)superMode;
    if (!bot || bot->free || !gpGlobals || !g_pGameRules)
        return nullptr;

    CBasePlayer* botPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    if (!botPlayer)
        return nullptr;

    edict_t* best = nullptr;
    float bestDistance = BOT_SP_MAX_SIGHT * BOT_SP_MAX_SIGHT;
    CBaseEntity* candidate = nullptr;
    while ((candidate = UTIL_FindEntityInSphere(
            candidate, bot->v.origin, BOT_SP_MAX_SIGHT)) != nullptr) {
        if (candidate == botPlayer || !candidate->pev || candidate->IsPlayer() ||
            candidate->Classify() == CLASS_NONE || !candidate->IsFullyAlive() ||
            (candidate->pev->flags & FL_NOTARGET))
            continue;

        const float distance = BotSPDistanceSquared(
            bot->v.origin, candidate->pev->origin);
        if (distance >= bestDistance)
            continue;
        if (botPlayer->IRelationship(candidate) < R_DL ||
            !botPlayer->FVisible(candidate))
            continue;

        bestDistance = distance;
        best = candidate->edict();
    }
    return best;
}
} // namespace GunmodBot
