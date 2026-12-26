#!/usr/bin/env python3
"""Temporarily connect Featureful's existing PhysicsAPI hook to Gunmod's VFS scanner."""
from pathlib import Path
import sys

path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8")
old = """int Server_GetPhysicsInterface( int version, server_physics_api_t *api, physics_interface_t *interface )
{
	g_fIsXash3D = true;
	g_hasCorrectShouldCollide = true;
	return 0; // do not tell engine to init physics interface, as we're not using it
}"""
new = """void Gunmod_StoreServerPhysicsAPI(int version, server_physics_api_t *api);
extern "C" void GunmodReplay_RecordFrame();

int Server_GetPhysicsInterface( int version, server_physics_api_t *api, physics_interface_t *interface )
{
	g_fIsXash3D = true;
	g_hasCorrectShouldCollide = true;
	Gunmod_StoreServerPhysicsAPI(version, api);
	if (version != SV_PHYSICS_INTERFACE_VERSION || !interface)
		return 0;
	interface->version = version;
	interface->SV_EndFrame = GunmodReplay_RecordFrame;
	return 1;
}"""
if new in source:
    print("Featureful PhysicsAPI hook already installed")
elif old in source:
    path.write_text(source.replace(old, new, 1), encoding="utf-8")
    print("Connected Featureful's existing PhysicsAPI hook to Gunmod")
else:
    raise SystemExit("Could not locate the expected Featureful Server_GetPhysicsInterface implementation")
