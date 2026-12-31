#pragma once

class CBasePlayer;
class CGameRules;

void GunmodCTF_RegisterCVars();
CGameRules* GunmodCTF_InstallGameRules();
void GunmodCTF_RestoreTeamList();
void GunmodCTF_DropPlayerFlag(CBasePlayer* player);
void GunmodCTF_ResetFlags();

bool GunmodCTF_ShouldIgnoreTeammateCollision(edict_t* touched, edict_t* other);
bool GunmodCTF_ShouldIgnorePMPlayer(int movingPlayerIndex, int otherEntityIndex);

bool GunmodCTF_IsActive();
