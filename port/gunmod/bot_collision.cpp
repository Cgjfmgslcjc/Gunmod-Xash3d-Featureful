#include "extdll.h"
#include "gamerules.h"
#include "ctf_mode.h"

namespace GunmodBot {
bool GunmodBot_IsBotEntity(edict_t* entity);
}

namespace {

bool IsSinglePlayerNpcBot(edict_t* entity) {
    if (!entity || entity->free || (entity->v.flags & FL_FAKECLIENT) ||
        !g_pGameRules || g_pGameRules->IsMultiplayer())
        return false;
    return GunmodBot::GunmodBot_IsBotEntity(entity);
}

bool IsPlayerCollisionEntity(edict_t* entity) {
    return entity && !entity->free &&
        (entity->v.flags & (FL_CLIENT | FL_FAKECLIENT)) != 0;
}

// Xash3D calls this with (touch, passedict). Filter Bot movement and
// Bot-vs-Bot interactions here. Player movement is handled in the narrow
// PreThink/PostThink window so player weapon traces still hit Bot hitboxes.
int ShouldFilterSinglePlayerBotCollision(edict_t* touched, edict_t* other) {
    const bool touchedBot = IsSinglePlayerNpcBot(touched);
    const bool otherBot = IsSinglePlayerNpcBot(other);
    if (!touchedBot && !otherBot)
        return -1;

    // Filter only Bot-vs-player and Bot-vs-Bot pairs; preserve map, monster
    // and ordinary physics collisions for server-owned NPCs.
    if ((touchedBot && IsPlayerCollisionEntity(other)) ||
        (otherBot && IsPlayerCollisionEntity(touched)) ||
        (touchedBot && otherBot))
        return 0;

    return -1;
}

} // namespace

// -1 means no Gunmod override; retain Featureful's native collision policy.
int GunmodBot_ShouldCollide(edict_t* touched, edict_t* other) {
    // CTF teammates pass through one another; leave enemy and world collision intact.
    if (GunmodCTF_ShouldIgnoreTeammateCollision(touched, other))
        return 0;
    return ShouldFilterSinglePlayerBotCollision(touched, other);
}
