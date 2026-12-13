#pragma once

class CBasePlayer;
class CBasePlayerWeapon;

#ifndef CLIENT_DLL
void GunmodStartFlyingCrowbarInputMonitor();
#endif
void GunmodCrowbarSecondaryAttack(CBasePlayer* player, CBasePlayerWeapon* weapon);
