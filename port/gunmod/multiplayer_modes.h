#pragma once

enum GunmodMultiplayerMode
{
    GUNMOD_MODE_NONE = 0,
    GUNMOD_MODE_COOP,
    GUNMOD_MODE_CTF,
    GUNMOD_MODE_ZOMBIE
};

void GunmodModes_Register();
void GunmodModes_SetActive(GunmodMultiplayerMode mode, bool enabled);
void GunmodModes_EnforceExclusive();
void GunmodModes_ApplyPendingBeforeGameRules();
bool GunmodModes_ZombieEnabled();
bool GunmodModes_CoopEnabled();
