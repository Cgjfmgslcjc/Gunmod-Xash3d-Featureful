#pragma once

class CBasePlayer;
class CGameRules;

CGameRules* GunmodCTF_InstallGameRules();
void GunmodCTF_RestoreTeamList();
void GunmodCTF_DropPlayerFlag(CBasePlayer* player);
void GunmodCTF_ResetFlags();
