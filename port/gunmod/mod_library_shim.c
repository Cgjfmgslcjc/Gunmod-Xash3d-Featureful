/*
 * Tiny per-mod GameDLL entry point.
 *
 * The actual server implementation lives only in libhl_android_<abi>.so.
 * DT_NEEDED makes that library part of this DSO's lookup scope, allowing
 * Xash3D's dlsym(handle, symbol) calls to resolve GameDLL exports without
 * duplicating the implementation or the client library.
 *
 * This constructor runs after DT_NEEDED dependencies are loaded and before
 * Xash3D resolves GiveFnptrsToDll/GetEntityAPI. It sets identity in the one
 * canonical server library; it does not wrap or replace any GameDLL export.
 */
#include "gunmod_mod_identity.h"

#ifndef GUNMOD_SHIM_MOD_ID
#error "Each per-mod shim must define GUNMOD_SHIM_MOD_ID"
#endif

__attribute__((constructor))
static void GunmodSelectModIdentity(void)
{
    Gunmod_SetModIdentity(GUNMOD_SHIM_MOD_ID);
}

__attribute__((visibility("default")))
void GunmodModLibraryShimAnchor(void)
{
}
