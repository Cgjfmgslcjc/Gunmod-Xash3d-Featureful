#pragma once

class CBaseEntity;
class CBasePlayer;

// Called by the Gravity Gun's central interaction dispatcher.
float GunmodGateBoltTouchGravGun(CBaseEntity* target, CBaseEntity* attacker, int stage);

// Drop stale portal handles when a weapon survives a level transition.
void GunmodGateOfBabylon_OnMapTransition();
void GunmodGateOfBabylon_OnPlayerRestore(CBasePlayer* player);

// Return the number of active launch portals owned by this bot.
int GunmodGateOfBabylon_GetBotSpawnerCount(CBasePlayer* player);

// Calculate the bot's view angles from the selected Gate of Babylon portal
// muzzle to the intended target, rather than from the player's eye position.
bool GunmodGateOfBabylon_GetBotAimAngles(CBasePlayer* player, const Vector& target, Vector& angles);
