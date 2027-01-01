#pragma once

class CBasePlayer;

void GunmodCTFPowerups_RegisterCVars();
void GunmodCTFPowerups_Reset();
void GunmodCTFPowerups_SetMapRespawnTime(float seconds);
void GunmodCTFPowerups_RunFrame();
bool GunmodCTFPowerups_DropPlayer(CBasePlayer* player, bool thrown);
float GunmodCTFPowerups_ScaleDamage(entvars_t* attacker, float damage);
