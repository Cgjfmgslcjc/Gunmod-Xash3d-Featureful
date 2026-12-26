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

// Xash3D FWGS physint.h v6 layout. Featureful's SDK intentionally exposes
// physics_interface_t as void*, so use only the stable prefix through SV_EndFrame.
struct GunmodXashPhysicsInterfaceV6
{
	int version;
	void (*callbacksBeforeEndFrame[12])(void);
	void (*SV_EndFrame)(void);
	void (*callbacksAfterEndFrame[11])(void);
};

int Server_GetPhysicsInterface( int version, server_physics_api_t *api, physics_interface_t *interface )
{
	g_fIsXash3D = true;
	g_hasCorrectShouldCollide = true;
	Gunmod_StoreServerPhysicsAPI(version, api);
	if (version != 6 || !interface)
		return 0;
	GunmodXashPhysicsInterfaceV6 *xashInterface =
		reinterpret_cast<GunmodXashPhysicsInterfaceV6 *>(interface);
	memset(xashInterface, 0, sizeof(*xashInterface));
	xashInterface->version = version;
	xashInterface->SV_EndFrame = GunmodReplay_RecordFrame;
	return 1;
}"""
if new in source:
    print("Featureful PhysicsAPI hook already installed")
elif old in source:
    path.write_text(source.replace(old, new, 1), encoding="utf-8")
    print("Connected Featureful's existing PhysicsAPI hook to Gunmod")
else:
    raise SystemExit("Could not locate the expected Featureful Server_GetPhysicsInterface implementation")
