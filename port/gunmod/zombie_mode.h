#pragma once

class CGameRules;
class CBasePlayer;

void GunmodZombie_RegisterCVars();
CGameRules* GunmodZombie_InstallGameRules();
bool GunmodZombie_IsActive();

void GunmodZombie_GiveSpawnLoadout(CBasePlayer* player);
bool GunmodZombie_IsPlayerZombie(CBasePlayer* player);
