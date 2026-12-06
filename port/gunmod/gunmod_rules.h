#pragma once

class CBasePlayer;

void GunmodRules_RegisterCVars();
bool GunmodRules_UseCustomSpawnLoadout();
bool GunmodRules_TolchockEnabled();
void GunmodRules_GiveSpawnLoadout(CBasePlayer* player);
