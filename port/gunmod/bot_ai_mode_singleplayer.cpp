#include "extdll.h"

extern globalvars_t* gpGlobals;
#include "gamerules.h"

namespace GunmodBot {

// Single-player ally behavior is isolated from multiplayer and DM.
bool GunmodBot_ModeIsSinglePlayer()
{
    return gpGlobals && gpGlobals->deathmatch == 0 &&
        g_pGameRules && !g_pGameRules->IsMultiplayer();
}
} // namespace GunmodBot
