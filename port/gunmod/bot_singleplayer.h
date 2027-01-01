#pragma once

#include "extdll.h"

class CBasePlayer;

namespace GunmodBot {
bool IsAIStopped();
void RunSinglePlayerNpcBotFrame(edict_t* bot, CBasePlayer* player,
    const Vector& viewAngles, float forwardMove, float sideMove,
    unsigned short buttons, unsigned char moveMsec);
}
