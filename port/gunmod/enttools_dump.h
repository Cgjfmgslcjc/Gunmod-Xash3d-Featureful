#pragma once

class CBaseEntity;

// Gunmod Entity Tools' extra entity-inspection command.
// Entity Tools state values mirror the original Gunmod marker semantics.
enum GunmodEntToolsState
{
    GUNMOD_ENTTOOLS_MAP = 0,
    GUNMOD_ENTTOOLS_TEMPORARY = 1,
    GUNMOD_ENTTOOLS_IMPORTED = 2
};

// Persistent ownership helpers. The owner string is bounded to 32 characters.
void GunmodEntTools_SetOwner(CBaseEntity* entity, int state, const char* ownerId);
bool GunmodEntTools_OwnsEntity(const CBaseEntity* entity, const char* ownerId);
// Mirrors upstream Ent_CheckFire policy. ownerOnline means the entity's recorded owner is currently online.
bool GunmodEntTools_CanFireEntity(const CBaseEntity* target, const char* callerOwnerId,
                                  bool ownerOnline, int checkOwnerMode,
                                  bool lockMapEntities, bool allowPlayerTargets);
int GunmodEntTools_ChangeOwner(const char* oldOwner, const char* pattern,
                               const char* newOwner, int oldState, int newState);
int GunmodEntTools_RunGC(const char* ownerId);

// Returns true when the command was handled.
void GunmodEntTools_RegisterCVars();
bool GunmodEntTools_ClientCommand(edict_t* player);
