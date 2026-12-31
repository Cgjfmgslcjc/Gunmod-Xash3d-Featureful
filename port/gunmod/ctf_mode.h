#pragma once

class CBasePlayer;
class CGameRules;

void GunmodCTF_RegisterCVars();
CGameRules* GunmodCTF_InstallGameRules();
void GunmodCTF_RestoreTeamList();
void GunmodCTF_DropPlayerFlag(CBasePlayer* player);
void GunmodCTF_ResetFlags();
