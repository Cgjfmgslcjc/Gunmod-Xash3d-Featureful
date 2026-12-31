#include "extdll.h"
#include "gamerules.h"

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

// Xash3D calls this with (touch, passedict). Apply the rule symmetrically:
// whichever entity is moving, Bot-vs-player and Bot-vs-Bot are non-solid.
// World geometry and all unrelated entity pairs retain normal collision.
int GunmodBot_ShouldCollide(edict_t* touched, edict_t* other) {
    const bool touchedBot = IsSinglePlayerNpcBot(touched);
    const bool otherBot = IsSinglePlayerNpcBot(other);
    if (!touchedBot && !otherBot)
        return 1;

    if (touchedBot && otherBot)
        return 0;

    const edict_t* counterpart = touchedBot ? other : touched;
    return IsPlayerCollisionEntity(const_cast<edict_t*>(counterpart)) ? 0 : 1;
}

} // namespace

// Xash3D's NEW_DLL_FUNCTIONS callback is server-only. Featureful does not
// currently export this table, so Gunmod supplies the narrow collision hook
// without changing the pinned SDK or the client library.
extern "C" int DLLEXPORT GetNewDLLFunctions(
    NEW_DLL_FUNCTIONS* functionTable, int* interfaceVersion) {
    if (!functionTable || !interfaceVersion)
        return 0;

    if (*interfaceVersion != NEW_DLL_FUNCTIONS_VERSION) {
        *interfaceVersion = NEW_DLL_FUNCTIONS_VERSION;
        return 0;
    }

    functionTable->pfnOnFreeEntPrivateData = nullptr;
    functionTable->pfnGameShutdown = nullptr;
    functionTable->pfnShouldCollide = GunmodBot_ShouldCollide;
    functionTable->pfnCvarValue = nullptr;
    functionTable->pfnCvarValue2 = nullptr;
    return 1;
}
