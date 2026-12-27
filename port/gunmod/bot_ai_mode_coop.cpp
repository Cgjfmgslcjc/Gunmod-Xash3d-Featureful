#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "relationship.h"

#include <cstring>

#include <cmath>

extern globalvars_t* gpGlobals;

namespace GunmodBot {
namespace {
constexpr float BOT_COOP_MAX_SIGHT = 2048.0f;

float BotCoopDistanceSquared(const Vector& a, const Vector& b)
{
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return x * x + y * y + z * z;
}
} // namespace

// Co-op is an overlay, never allowed to override active Deathmatch.
bool GunmodBot_ModeIsCoop()
{
    return gpGlobals && gpGlobals->deathmatch == 0 &&
        gpGlobals->coop != 0 && g_pGameRules && g_pGameRules->IsCoOp();
}

// Co-op bots prioritize hostile NPCs near the human team, rather than
// competing with the humans for a player target.
edict_t* GunmodBot_CoopFindEnemy(edict_t* bot, bool superMode)
{
    (void)superMode;
    if (!bot || bot->free || !gpGlobals || !g_pGameRules)
        return nullptr;

    CBasePlayer* botPlayer = (CBasePlayer*)CBasePlayer::Instance(&bot->v);
    if (!botPlayer)
        return nullptr;

    edict_t* best = nullptr;
    float bestScore = 1.0e30f;
    CBaseEntity* candidate = nullptr;
    while ((candidate = UTIL_FindEntityInSphere(
            candidate, bot->v.origin, BOT_COOP_MAX_SIGHT)) != nullptr) {
        if (candidate == botPlayer || !candidate->pev || candidate->IsPlayer() ||
            candidate->Classify() == CLASS_NONE || !candidate->IsFullyAlive() ||
            (candidate->pev->flags & FL_NOTARGET))
            continue;

        const float botDistance = std::sqrt(
            BotCoopDistanceSquared(bot->v.origin, candidate->pev->origin));
        // The human-pressure term is non-negative. Candidates already farther
        // from the bot than the best complete score cannot win, so avoid an
        // expensive relationship/visibility trace for them.
        if (botDistance >= bestScore)
            continue;
        if (botPlayer->IRelationship(candidate) < R_DL ||
            !botPlayer->FVisible(candidate))
            continue;

        float nearestHumanDistance = 1.0e30f;
        for (int i = 1; i <= gpGlobals->maxClients; ++i) {
            edict_t* human = g_engfuncs.pfnPEntityOfEntIndex(i);
            if (!human || human == bot || (human->v.flags & FL_FAKECLIENT) ||
                !human->pvPrivateData)
                continue;
            CBasePlayer* humanPlayer = (CBasePlayer*)CBasePlayer::Instance(&human->v);
            if (!humanPlayer || !humanPlayer->IsFullyAlive() || humanPlayer->IsObserver())
                continue;
            const float distance = std::sqrt(
                BotCoopDistanceSquared(human->v.origin, candidate->pev->origin));
            if (distance < nearestHumanDistance)
                nearestHumanDistance = distance;
        }

        const float score = botDistance +
            (nearestHumanDistance < 900.0f
                ? nearestHumanDistance * 0.42f : 380.0f);
        if (score < bestScore) {
            bestScore = score;
            best = candidate->edict();
        }
    }
    return best;
}
// Co-op explicitly forbids utility weapons whose physics/portal controllers
// are intentionally not part of cooperative Bot combat.
bool GunmodBot_CoopAllowsWeapon(const char* classname)
{
    if (!classname)
        return true;
    return std::strcmp(classname, "weapon_gravgun") != 0 &&
        std::strcmp(classname, "weapon_portalgun") != 0;
}

// A selection score is not a hard ban: stale Co-op snapshots or map pickups
// can leave a forbidden weapon in inventory. Remove it before the Bot acts.
void GunmodBot_CoopStripForbiddenWeapons(CBasePlayer* player)
{
    if (!player)
        return;

    bool removedActiveWeapon = false;
    for (int i = 0; i < MAX_WEAPONS; ++i) {
        CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
        if (!weapon || !weapon->pev || !weapon->pev->classname ||
            GunmodBot_CoopAllowsWeapon(STRING(weapon->pev->classname)))
            continue;

        const bool wasActive = player->m_pActiveItem == weapon;
        if (player->RemovePlayerItem(weapon, false)) {
            weapon->Kill();
            removedActiveWeapon = removedActiveWeapon || wasActive;
        }
    }

    if (removedActiveWeapon || !player->m_pActiveItem)
        player->SwitchToBestWeapon();
}

} // namespace GunmodBot
