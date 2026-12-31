/*
 * Per-mod Android GameDLL entry point.
 *
 * The canonical Featureful/Gunmod server remains in libhl_android_<abi>.so.
 * This shim exports the GameDLL ABI itself and forwards each call through a
 * handle opened specifically for the canonical server. This is intentional:
 * Xash3D's legacy 32-bit Android dlsym fallback searches only the requested
 * ELF object, not its DT_NEEDED dependencies.
 */
#include <dlfcn.h>
#include "gunmod_mod_identity.h"

#ifndef GUNMOD_SHIM_MOD_ID
#error "Each per-mod shim must define GUNMOD_SHIM_MOD_ID"
#endif
#ifndef GUNMOD_SERVER_LIBRARY_NAME
#error "Each per-mod shim must define GUNMOD_SERVER_LIBRARY_NAME"
#endif

typedef void (*give_fn_t)(void *, void *);
typedef int (*get_api_fn_t)(void *, int);
typedef int (*get_api2_fn_t)(void *, int *);
typedef int (*get_new_dll_functions_fn_t)(void *, int *);
typedef int (*get_physics_interface_fn_t)(int, void *, void *);
typedef void (*set_mod_identity_fn_t)(int);

static give_fn_t g_give_fnptrs_to_dll;
static get_api_fn_t g_get_entity_api;
static get_api2_fn_t g_get_entity_api2;
static get_new_dll_functions_fn_t g_get_new_dll_functions;
static get_physics_interface_fn_t g_server_get_physics_interface;
static int g_exports_ready;

static void GunmodResolveCanonicalServer(void)
{
    void *server = dlopen(GUNMOD_SERVER_LIBRARY_NAME, RTLD_NOW);
    if (!server)
        return;

    g_give_fnptrs_to_dll = (give_fn_t)dlsym(server, "GiveFnptrsToDll");
    g_get_entity_api = (get_api_fn_t)dlsym(server, "GetEntityAPI");
    g_get_entity_api2 = (get_api2_fn_t)dlsym(server, "GetEntityAPI2");
    g_get_new_dll_functions = (get_new_dll_functions_fn_t)dlsym(server, "GetNewDLLFunctions");
    g_server_get_physics_interface =
        (get_physics_interface_fn_t)dlsym(server, "Server_GetPhysicsInterface");

    set_mod_identity_fn_t set_identity =
        (set_mod_identity_fn_t)dlsym(server, "Gunmod_SetModIdentity");

    g_exports_ready = g_give_fnptrs_to_dll != 0 &&
        (g_get_entity_api2 != 0 || g_get_entity_api != 0);

    if (set_identity)
        set_identity(GUNMOD_SHIM_MOD_ID);

    /* DT_NEEDED keeps the canonical server mapped for this shim's lifetime. */
    dlclose(server);
}

__attribute__((constructor))
static void GunmodSelectModIdentity(void)
{
    GunmodResolveCanonicalServer();
}

/* These names must be defined in the shim itself for Xash3D dlsym(handle). */
__attribute__((visibility("default")))
void GiveFnptrsToDll(void *enginefuncs, void *globals)
{
    if (g_exports_ready && g_give_fnptrs_to_dll)
        g_give_fnptrs_to_dll(enginefuncs, globals);
}

__attribute__((visibility("default")))
int GetEntityAPI(void *table, int version)
{
    if (g_exports_ready && g_get_entity_api)
        return g_get_entity_api(table, version);
    return 0;
}

__attribute__((visibility("default")))
int GetEntityAPI2(void *table, int *version)
{
    if (g_exports_ready && g_get_entity_api2)
        return g_get_entity_api2(table, version);
    return 0;
}

__attribute__((visibility("default")))
int GetNewDLLFunctions(void *table, int *version)
{
    if (g_exports_ready && g_get_new_dll_functions)
        return g_get_new_dll_functions(table, version);
    return 0;
}

__attribute__((visibility("default")))
int Server_GetPhysicsInterface(int version, void *api, void *interface)
{
    if (g_exports_ready && g_server_get_physics_interface)
        return g_server_get_physics_interface(version, api, interface);
    return 0;
}

__attribute__((visibility("default")))
void GunmodModLibraryShimAnchor(void)
{
}
