#pragma once

class CBasePlayer;

void GunmodRules_RegisterCVars();
void GunmodHudColor_Update(CBasePlayer* player);
bool GunmodRules_PrecacheWeapons();
bool GunmodRules_UseCustomSpawnLoadout();
bool GunmodRules_TolchockEnabled();
bool GunmodRules_CustomWeaponsEnabled();
bool GunmodRules_AR2UsesMP5Ammo();
void GunmodRules_GiveSpawnLoadout(CBasePlayer* player);

// Called after Featureful restores and reattaches the player's inventory.
void GameDLL_ExtensionPlayerRestore(CBasePlayer* player);

bool GunmodRules_SemClipEnabled();

bool GunmodRules_CoopNoAngryEnabled();
bool GunmodRules_CoopCheckpointsEnabled();
