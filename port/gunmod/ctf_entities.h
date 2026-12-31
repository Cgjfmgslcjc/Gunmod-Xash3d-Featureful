#pragma once

class CBasePlayer;

void GunmodCTF_DropPlayerFlag(CBasePlayer* player);
void GunmodCTF_ResetFlags();
void GunmodCTF_SendState(CBasePlayer* player);
void GunmodCTF_RunFrame();
void GunmodCTF_OnMapChanged();
edict_t* GunmodCTF_FindTeamSpawn(CBasePlayer* player);
int GunmodCTF_GetCaptures(int team);
int GunmodCTF_GetMapScoreLimit();
