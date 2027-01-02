#pragma once
class CBasePlayer;
void GunmodRules_RegisterCVars();
void GunmodRules_RunMaintenance();
bool GunmodRules_PrecacheWeapons();
bool GunmodRules_UseCustomSpawnLoadout();
bool GunmodRules_TolchockEnabled();
bool GunmodRules_CustomWeaponsEnabled();
bool GunmodRules_AR2UsesMP5Ammo();
void GunmodRules_GiveSpawnLoadout(CBasePlayer* player);
int GunmodRules_GetAllowedWeapons(const char** classnames, int maxCount);
int GunmodBotLanguageMode();
void GameDLL_ExtensionPlayerRestore(CBasePlayer* player);
bool GunmodRules_SemClipEnabled();
bool GunmodRules_CoopNoAngryEnabled();
bool GunmodRules_CoopCheckpointsEnabled();
bool GunmodRules_CoopFriendlyFireEnabled();
bool GunmodRules_CoopSpawnNoCollisionEnabled();
bool GunmodRules_CoopPlayerNoCollisionEnabled();
