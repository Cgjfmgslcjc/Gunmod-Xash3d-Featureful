#pragma once

class CBaseEntity;

// Called by the Gravity Gun's central interaction dispatcher.
float GunmodGateBoltTouchGravGun(CBaseEntity* target, CBaseEntity* attacker, int stage);

// Drop stale portal handles when a weapon survives a level transition.
void GunmodGateOfBabylon_OnMapTransition();
