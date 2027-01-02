#pragma once

class CGameRules;
class CBasePlayer;

void GunmodZombie_RegisterCVars();
CGameRules* GunmodZombie_InstallGameRules();
bool GunmodZombie_IsActive();

void GunmodZombie_GiveSpawnLoadout(CBasePlayer* player, bool preserveInventory = false);
bool GunmodZombie_IsPlayerZombie(CBasePlayer* player);
void GunmodZombie_RestorePlayerModel(CBasePlayer* player);
