#pragma once

class CBasePlayer;

void GunmodRules_RegisterCVars();
bool GunmodRules_UseCustomSpawnLoadout();
bool GunmodRules_TolchockEnabled();
bool GunmodRules_CustomWeaponsEnabled();
void GunmodRules_GiveSpawnLoadout(CBasePlayer* player);
