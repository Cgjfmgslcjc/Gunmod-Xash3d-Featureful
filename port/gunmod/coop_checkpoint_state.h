#pragma once

#include "extdll.h"

struct GunmodCoopCheckpointData
{
    char displayName[32];
    Vector origin;
    Vector angles;
    Vector viewAngles;
    Vector velocity;
};

int GunmodCoopCheckpoint_Count(const char* mapName);
bool GunmodCoopCheckpoint_Read(const char* mapName, int index, GunmodCoopCheckpointData& out);
bool GunmodCoopCheckpoint_Push(const char* mapName, const GunmodCoopCheckpointData& checkpoint);
\nvoid GunmodCoopCheckpoint_PrepareTransition(const Vector& transitionOrigin);\n