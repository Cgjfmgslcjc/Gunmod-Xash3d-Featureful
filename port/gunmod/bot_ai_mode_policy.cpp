#include "extdll.h"

namespace GunmodBot {
bool GunmodBot_ModeIsDeathmatch();
bool GunmodBot_ModeIsCoop();
bool GunmodBot_ModeIsSinglePlayer();

// DM remains the default multiplayer combat model. Ally behavior is enabled
// only by the explicit Co-op or single-player overlays.
bool GunmodBot_ModeUsesAllyCombat()
{
    if (GunmodBot_ModeIsDeathmatch())
        return false;
    return GunmodBot_ModeIsCoop() || GunmodBot_ModeIsSinglePlayer();
}
} // namespace GunmodBot
