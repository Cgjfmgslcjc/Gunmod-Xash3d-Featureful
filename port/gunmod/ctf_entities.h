#pragma once

class CBasePlayer;

void GunmodCTF_DropPlayerFlag(CBasePlayer* player);
void GunmodCTF_ResetFlags();
void GunmodCTF_SendState(CBasePlayer* player);
void GunmodCTF_RunFrame();
void GunmodCTF_OnMapChanged();
edict_t* GunmodCTF_FindTeamSpawn(CBasePlayer* player);
bool GunmodCTF_GetSpawnOrigin(CBasePlayer* player, edict_t* spot, Vector& origin);
int GunmodCTF_GetMapScoreLimit();

enum GunmodCTFBotRole
{
    GUNMOD_CTF_BOT_RETURN_FLAG = 1,
    GUNMOD_CTF_BOT_HUNT_CARRIER = 2,
    GUNMOD_CTF_BOT_ESCORT_CARRIER = 3,
    GUNMOD_CTF_BOT_ATTACK_FLAG = 4,
    GUNMOD_CTF_BOT_RECOVER_FLAG = 5
};
bool GunmodCTF_GetBotObjective(CBasePlayer* player, Vector& target,
    edict_t** priorityEnemy, int* role);
