#include "extdll.h"

extern globalvars_t* gpGlobals;

namespace GunmodBot {

// Base multiplayer mode. This check is intentionally independent from Coop.
bool GunmodBot_ModeIsDeathmatch()
{
    return gpGlobals && gpGlobals->deathmatch != 0;
}
} // namespace GunmodBot
