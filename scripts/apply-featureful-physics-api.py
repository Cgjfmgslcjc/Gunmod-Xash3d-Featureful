#!/usr/bin/env python3
"""Connect Featureful's existing PhysicsAPI export to Gunmod dynamic entities."""
from pathlib import Path
import sys

path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8")
old = """int Server_GetPhysicsInterface( int version, server_physics_api_t *api, physics_interface_t *interface )
{
\tg_fIsXash3D = true;
\tg_hasCorrectShouldCollide = true;
\treturn 0; // do not tell engine to init physics interface, as we're not using it
}"""
new = """int GunmodScriptEntity_CreateDynamic( edict_t *ent, const char *classname );
void GunmodEntityRegistry_LoadDefaultFiles( void );
extern "C" void Gunmod_StoreServerPhysicsAPI( int version, server_physics_api_t *api );

// Featureful keeps this engine extension opaque as void*. Mirror only the
// stable leading fields of Xash3D's physics_interface_t (physint.h).
struct GunmodPhysicsInterfacePrefix
{
\tint version;
\tint (*SV_CreateEntity)( edict_t *ent, const char *classname );
};

int Server_GetPhysicsInterface( int version, server_physics_api_t *api, physics_interface_t *interface )
{
\tg_fIsXash3D = true;
\tg_hasCorrectShouldCollide = true;

\t// Forward Xash3D's server VFS callback to Cbot's player-model scanner.
\tGunmod_StoreServerPhysicsAPI( version, api );

\tif( version != 6 || !interface )
\t\treturn 0;

\t// Map entities are dispatched before worldspawn::Precache. Load the
\t// registry here, after GiveFnptrsToDll has supplied engine callbacks.
\tGunmodEntityRegistry_LoadDefaultFiles();

\tGunmodPhysicsInterfacePrefix *physics = reinterpret_cast<GunmodPhysicsInterfacePrefix *>(interface);
\tphysics->version = version;
\tphysics->SV_CreateEntity = GunmodScriptEntity_CreateDynamic;
\treturn 1;
}"""
if new in source:
    print("Featureful PhysicsAPI dynamic-entity callback already installed")
elif old in source:
    path.write_text(source.replace(old, new, 1), encoding="utf-8")
    print("Connected Featureful PhysicsAPI to Gunmod dynamic classname factory")
else:
    raise SystemExit("Could not locate the expected Featureful Server_GetPhysicsInterface implementation")
