#pragma once

#define GUNMOD_MOD_ID_FEATUREFUL 0
#define GUNMOD_MOD_ID_OPFOR 1
#define GUNMOD_MOD_ID_BSHIFT 2
#define GUNMOD_MOD_ID_SPIRIT 3

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__)
__attribute__((visibility("default")))
#endif
void Gunmod_SetModIdentity(int mod_id);

int Gunmod_GetModIdentity(void);
const char *Gunmod_GetModName(void);
void Gunmod_ApplyModDefaults(void);

#ifdef __cplusplus
}
#endif
