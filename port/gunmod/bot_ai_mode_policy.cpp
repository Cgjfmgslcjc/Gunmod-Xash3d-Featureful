#include "extdll.h"
#include "gamerules.h"

namespace GunmodBot {

// Deathmatch is the foundational multiplayer Bot mode. It deliberately takes
// precedence over stale Coop flags so DM Bots always retain hostile-player
// targeting and ordinary player-vs-player damage semantics.
bool GunmodBot_ModeIsDeathmatch()
{
    return gpGlobals && gpGlobals->deathmatch != 0;
}

bool GunmodBot_ModeIsCoop()
{
    return gpGlobals && !GunmodBot_ModeIsDeathmatch() &&
        gpGlobals->coop != 0 && g_pGameRules && g_pGameRules->IsCoOp();
}

bool GunmodBot_ModeIsSinglePlayer()
{
    return gpGlobals && !GunmodBot_ModeIsDeathmatch() &&
        g_pGameRules && !g_pGameRules->IsMultiplayer();
}

// This is the only mode switch consumed by the shared combat/follow core.
// DM remains the default; ally behavior is an explicit Co-op/SP overlay.
bool GunmodBot_ModeUsesAllyCombat()
{
    if (GunmodBot_ModeIsDeathmatch())
        return false;
    return GunmodBot_ModeIsCoop() || GunmodBot_ModeIsSinglePlayer();
}

} // namespace GunmodBot
