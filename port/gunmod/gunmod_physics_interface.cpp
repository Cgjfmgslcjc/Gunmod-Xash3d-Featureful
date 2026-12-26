#include "extdll.h"
#include "physint.h"
#include "gunmod_entity_registry.h"

#include <cstring>

int GunmodScriptEntity_CreateDynamic(edict_t* ent, const char* classname);

/*
 * Xash3D FWGS already exposes this server-DLL extension point. It is called
 * when the engine cannot find a compiled entity factory for a classname.
 * Gunmod uses it to instantiate its generic private-data adapter for
 * classnames present in the dynamic registry. No engine source is changed.
 */
extern "C" EXPORT int Server_GetPhysicsInterface(
    int version,
    server_physics_api_t* engineApi,
    physics_interface_t* physicsApi)
{
    (void)engineApi;

    if (version != SV_PHYSICS_INTERFACE_VERSION || !physicsApi)
        return 0;

    // Map entity factories are invoked while the engine is still parsing the
    // entity lump, before worldspawn::Precache can run. Load definitions here
    // so arbitrary registered map classnames are already resolvable.
    GunmodEntityRegistry::LoadDefaultFiles();

    std::memset(physicsApi, 0, sizeof(*physicsApi));
    physicsApi->version = version;
    physicsApi->SV_CreateEntity = GunmodScriptEntity_CreateDynamic;
    return 1;
}
