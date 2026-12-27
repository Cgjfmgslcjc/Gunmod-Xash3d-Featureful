#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"

#include <cmath>
#include <cstdio>

extern globalvars_t* gpGlobals;


// DM bots use ordinary server-owned player edicts, matching the stable
// pre-FakeClient lifecycle. The CBasePlayer base keeps an independent inventory.
class CGunmodServerBotPlayer : public CBasePlayer {
public:
    bool IsNetClient() override { return false; }
    void UpdateClientData() override {}
};
LINK_ENTITY_TO_CLASS(gunmod_bot, CGunmodServerBotPlayer)

namespace GunmodBot {
edict_t* GunmodBot_DMCreateEntity(const char* name, const char* selectedModel)
{
    if (!name || !g_engfuncs.pfnCreateNamedEntity)
        return nullptr;

    edict_t* entity = g_engfuncs.pfnCreateNamedEntity(ALLOC_STRING("gunmod_bot"));
    if (!entity || entity->free)
        return nullptr;
    if (DispatchSpawn(entity) < 0) {
        g_engfuncs.pfnRemoveEntity(entity);
        return nullptr;
    }

    entity->v.netname = ALLOC_STRING(name);
    entity->v.movetype = MOVETYPE_STEP;
    entity->v.flags |= FL_CLIENT | FL_MONSTER;
    entity->v.flags &= ~FL_FAKECLIENT;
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

void GunmodBot_DMDeathThink(
    edict_t* bot, CBasePlayer* player, unsigned short buttons)
{
    if (!bot || !player)
        return;
    bot->v.button = buttons;
    player->PlayerDeathThink();
    bot->v.button = 0;
}

// Server-owned DM players cannot use RunPlayerMove (there is no sv_client_t).
// Keep the legacy player PreThink/PostThink and WalkMove lifecycle.
void GunmodBot_DMRunFrame(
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

    if ((buttons & IN_JUMP) && (bot->v.flags & FL_ONGROUND) &&
        !(bot->v.flags & FL_DUCKING)) {
        bot->v.velocity.z = 270.0f;
        bot->v.flags &= ~FL_ONGROUND;
    }

    const float yaw = viewAngles.y * 0.017453292519943295f;
    const float forwardX = std::cos(yaw);
    const float forwardY = std::sin(yaw);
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
} // namespace GunmodBot

namespace GunmodBot {
namespace {
constexpr float BOT_DM_MAX_SIGHT = 2048.0f;

float BotDMDistanceSquared(const Vector& a, const Vector& b)
{
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return x * x + y * y + z * z;
}

bool BotDMIsValidPlayer(edict_t* entity)
{
    if (!entity || entity->free || !entity->pvPrivateData)
        return false;
    CBasePlayer* player = (CBasePlayer*)CBasePlayer::Instance(&entity->v);
    return player && player->IsFullyAlive() && !player->IsObserver();
}

bool BotDMHasLineOfSight(edict_t* observer, edict_t* target)
{
    if (!observer || !target || !g_engfuncs.pfnTraceLine)
        return false;
    const Vector start = observer->v.origin + observer->v.view_ofs;
    const Vector end = target->v.origin + target->v.view_ofs * 0.72f;
    TraceResult trace;
    g_engfuncs.pfnTraceLine(&start.x, &end.x, 0, observer, &trace);
    return trace.flFraction >= 0.995f || trace.pHit == target;
}
} // namespace

// Deathmatch exclusively targets hostile players. NPC combat is not part of
// this module; Co-op and single-player have their own target acquisition.
bool GunmodBot_ModeIsDeathmatch()
{
    return gpGlobals && gpGlobals->deathmatch != 0;
}

edict_t* GunmodBot_DMFindEnemy(edict_t* bot, bool superMode)
{
    if (!bot || bot->free || !gpGlobals || !g_pGameRules)
        return nullptr;

    CBasePlayer* observer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    if (!observer)
        return nullptr;

    edict_t* best = nullptr;
    float bestDistance = superMode
        ? 1.0e30f : BOT_DM_MAX_SIGHT * BOT_DM_MAX_SIGHT;

    for (int i = 1; i <= gpGlobals->maxClients; ++i) {
        edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!candidate || candidate == bot || !BotDMIsValidPlayer(candidate) ||
            (candidate->v.flags & FL_NOTARGET))
            continue;

        CBasePlayer* candidatePlayer = (CBasePlayer*)CBasePlayer::Instance(&candidate->v);
        if (!candidatePlayer)
            continue;

        const int relation = g_pGameRules->PlayerRelationship(observer, candidatePlayer);
        if (relation == GR_TEAMMATE || relation == GR_ALLY)
            continue;

        const float distance = BotDMDistanceSquared(bot->v.origin, candidate->v.origin);
        if (distance >= bestDistance ||
            (!superMode && !BotDMHasLineOfSight(bot, candidate)))
            continue;

        best = candidate;
        bestDistance = distance;
    }
    return best;
}
} // namespace GunmodBot
