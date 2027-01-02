#pragma once

class CGameRules;
class CBasePlayer;

void GunmodZombie_RegisterCVars();
CGameRules* GunmodZombie_InstallGameRules();
bool GunmodZombie_IsActive();

void GunmodZombie_GiveSpawnLoadout(CBasePlayer* player, bool preserveInventory = false);
bool GunmodZombie_IsPlayerZombie(CBasePlayer* player);

int GunmodZombie_ShouldCollide(edict_t* touched, edict_t* other);
