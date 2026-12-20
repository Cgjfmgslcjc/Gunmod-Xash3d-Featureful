#!/usr/bin/env python3
"""Temporarily connect Featureful's existing PhysicsAPI hook to Gunmod's VFS scanner."""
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
new = """void Gunmod_StoreServerPhysicsAPI(int version, server_physics_api_t *api);

int Server_GetPhysicsInterface( int version, server_physics_api_t *api, physics_interface_t *interface )
{
\tg_fIsXash3D = true;
\tg_hasCorrectShouldCollide = true;
\tGunmod_StoreServerPhysicsAPI(version, api);
\treturn 0; // keep Featureful's physics initialization disabled; Gunmod only reads the VFS callback
}"""
if new in source:
    print("Featureful PhysicsAPI hook already installed")
elif old in source:
    path.write_text(source.replace(old, new, 1), encoding="utf-8")
    print("Connected Featureful's existing PhysicsAPI hook to Gunmod")
else:
    raise SystemExit("Could not locate the expected Featureful Server_GetPhysicsInterface implementation")
