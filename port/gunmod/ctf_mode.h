#pragma once

class CBasePlayer;
class CGameRules;

void GunmodCTF_RegisterCVars();
CGameRules* GunmodCTF_InstallGameRules();
void GunmodCTF_RestoreTeamList();
void GunmodCTF_DropPlayerFlag(CBasePlayer* player);
void GunmodCTF_ResetFlags();
void GunmodCTF_AddCapture(int team);
int GunmodCTF_GetCaptures(int team);
void GunmodCTF_ResetMatchScores();

bool GunmodCTF_ShouldIgnoreTeammateCollision(edict_t* touched, edict_t* other);
bool GunmodCTF_ShouldIgnorePMPlayer(int movingPlayerIndex, int otherEntityIndex);
int GunmodCTF_GetPlayerTeamIndex(CBasePlayer* player);

void GunmodCTF_RefreshPlayerModel(CBasePlayer* player, bool chooseNew);
bool GunmodCTF_IsActive();
bool GunmodCTF_ClientCommand(CBasePlayer* player, const char* command);
