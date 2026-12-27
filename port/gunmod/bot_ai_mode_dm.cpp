#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"

extern globalvars_t* gpGlobals;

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
