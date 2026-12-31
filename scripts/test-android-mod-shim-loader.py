#!/usr/bin/env python3
"""Exercise the real per-mod shim through the host ELF dynamic loader.

The test mirrors Xash3D's dlopen(shim) + dlsym(handle, GameDLL export) path.
It proves that the tiny shim's DT_NEEDED dependency exposes the canonical
GameDLL entry points and that the shim constructor selects the requested mod.
"""
from __future__ import annotations

import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "port" / "gunmod"
SHIM_SOURCE = GUNMOD / "mod_library_shim.c"


def run(command: list[str]) -> None:
    subprocess.run(command, check=True)


def main() -> int:
    compiler = os.environ.get("CC") or shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        raise SystemExit("A host C compiler (cc, clang, or gcc) is required for the shim loader smoke test.")

    with tempfile.TemporaryDirectory(prefix="gunmod-shim-loader-") as temp:
        out = Path(temp)
        server_source = out / "canonical_server.c"
        server = out / "libhl_android_arm64.so"
        server_source.write_text(
            r"""
static int selected_mod = 0;
void Gunmod_SetModIdentity(int id) { selected_mod = id; }
int Gunmod_GetModIdentity(void) { return selected_mod; }
void GiveFnptrsToDll(void *engine, void *globals) { (void)engine; (void)globals; }
int GetEntityAPI(void *table, int version) { (void)table; (void)version; return 1; }
int GetEntityAPI2(void *table, int *version) { (void)table; (void)version; return 1; }
int GetNewDLLFunctions(void *table, int *version) { (void)table; (void)version; return 1; }
int Server_GetPhysicsInterface(int version, void *api, void *interface) { (void)version; (void)api; (void)interface; return 1; }
void worldspawn(void *pev) { (void)pev; }
void player(void *pev) { (void)pev; }
void weapon_gravgun(void *pev) { (void)pev; }
""",
            encoding="utf-8",
        )
        run([
            compiler, "-fPIC", "-shared", str(server_source),
            "-Wl,-soname,libhl_android_arm64.so", "-o", str(server),
        ])

        expected = {"opfor": 1, "bshift": 2, "spirit": 3}
        for mod, mod_id in expected.items():
            shim = out / f"lib{mod}_android_arm64.so"
            run([
                compiler,
                "-fPIC", "-shared",
                "-I", str(GUNMOD),
                f"-DGUNMOD_SHIM_MOD_ID={mod_id}",
                f'-DGUNMOD_SERVER_LIBRARY_NAME="libhl_android_arm64.so"',
                str(SHIM_SOURCE),
                "-Wl,--no-as-needed",
                str(server),
                "-ldl",
                "-Wl,-rpath,$ORIGIN",
                f"-Wl,-soname,{shim.name}",
                "-o", str(shim),
            ])

            # Use a fresh process for each shim because all three DT_NEEDED
            # entries intentionally resolve to the same canonical server DSO.
            probe = r"""
import ctypes
import os
import sys

library = ctypes.CDLL(sys.argv[1], mode=os.RTLD_NOW | os.RTLD_LOCAL)
for symbol in (
    "GiveFnptrsToDll",
    "GetEntityAPI",
    "GetEntityAPI2",
    "GetNewDLLFunctions",
    "Server_GetPhysicsInterface",
    "worldspawn",
    "player",
    "weapon_gravgun",
):
    getattr(library, symbol)

library.GiveFnptrsToDll.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
library.GiveFnptrsToDll(None, None)
library.GetEntityAPI.argtypes = [ctypes.c_void_p, ctypes.c_int]
library.GetEntityAPI.restype = ctypes.c_int
if library.GetEntityAPI(None, 1) != 1:
    raise SystemExit("GetEntityAPI did not forward to the canonical server")
library.GetEntityAPI2.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_int)]
library.GetEntityAPI2.restype = ctypes.c_int
version = ctypes.c_int(1)
if library.GetEntityAPI2(None, ctypes.byref(version)) != 1:
    raise SystemExit("GetEntityAPI2 did not forward to the canonical server")
library.GetNewDLLFunctions.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_int)]
library.GetNewDLLFunctions.restype = ctypes.c_int
if library.GetNewDLLFunctions(None, ctypes.byref(version)) != 1:
    raise SystemExit("GetNewDLLFunctions did not forward to the canonical server")
library.Server_GetPhysicsInterface.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p]
library.Server_GetPhysicsInterface.restype = ctypes.c_int
if library.Server_GetPhysicsInterface(1, None, None) != 1:
    raise SystemExit("Server_GetPhysicsInterface did not forward to the canonical server")

library.Gunmod_GetModIdentity.restype = ctypes.c_int
actual = library.Gunmod_GetModIdentity()
expected = int(sys.argv[2])
if actual != expected:
    raise SystemExit(f"shim constructor selected mod {actual}, expected {expected}")
print(f"{sys.argv[1]}: dependency exports resolved; mod identity={actual}")
"""
            run([sys.executable, "-c", probe, str(shim), str(mod_id)])

    print("All per-mod shims passed dlopen/dlsym dependency and constructor checks.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
