#include "extdll.h"
#include "exportdef.h"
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

// Xash3D calls this with (touch, passedict). Filter Bot movement and
// Bot-vs-Bot interactions here. Player movement is handled in the narrow
// PreThink/PostThink window so player weapon traces still hit Bot hitboxes.
int GunmodBot_ShouldCollide(edict_t* touched, edict_t* other) {
    if (!IsSinglePlayerNpcBot(other))
        return 1;

    if (IsSinglePlayerNpcBot(touched) || IsPlayerCollisionEntity(touched))
        return 0;

    return 1;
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
