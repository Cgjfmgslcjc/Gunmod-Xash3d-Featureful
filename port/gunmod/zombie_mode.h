#pragma once

class CGameRules;
class CBasePlayer;

void GunmodZombie_RegisterCVars();
CGameRules* GunmodZombie_InstallGameRules();
bool GunmodZombie_IsActive();

void GunmodZombie_GiveSpawnLoadout(CBasePlayer* player, bool preserveInventory = false);
bool GunmodZombie_IsPlayerZombie(CBasePlayer* player);
bool GunmodZombie_AreTeammates(CBasePlayer* first, CBasePlayer* second);
bool GunmodZombie_RestorePlayerModel(CBasePlayer* player);
