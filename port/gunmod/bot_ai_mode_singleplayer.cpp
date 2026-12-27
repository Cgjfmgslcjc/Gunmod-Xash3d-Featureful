#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "relationship.h"

#include <cmath>

extern globalvars_t* gpGlobals;

namespace GunmodBot {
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
