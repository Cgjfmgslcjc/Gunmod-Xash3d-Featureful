#include "extdll.h"

extern globalvars_t* gpGlobals;
#include "gamerules.h"

namespace GunmodBot {

// Co-op is an overlay, never allowed to override active Deathmatch.
bool GunmodBot_ModeIsCoop()
{
    return gpGlobals && gpGlobals->deathmatch == 0 &&
        gpGlobals->coop != 0 && g_pGameRules && g_pGameRules->IsCoOp();
}
} // namespace GunmodBot
