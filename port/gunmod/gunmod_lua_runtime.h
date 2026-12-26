#pragma once

#include "extdll.h"

#ifdef __cplusplus
extern "C" {
#endif

int GunmodLuaRuntime_Initialize(void);
void GunmodLuaRuntime_Shutdown(void);
int GunmodLuaRuntime_LoadScript(const char* relativePath);
int GunmodLuaRuntime_HasEntityCallback(const char* classname, const char* callback);
int GunmodLuaRuntime_CallEntity(const char* classname, const char* callback,
                                edict_t* self, edict_t* other,
                                float value, int mode);
void GunmodLuaRuntime_EmitHook(const char* name, edict_t* self,
                               edict_t* other, float value);

#ifdef __cplusplus
}
#endif
