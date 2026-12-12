#pragma once

class CBaseEntity;

// Gunmod extension bridge: keep Gate bolt interaction out of Featureful's
// CBaseEntity virtual interface and dispatch by the original entity classname.
float GunmodGateOfBabylon_TouchGravGun(CBaseEntity* target, CBaseEntity* attacker, int stage);
