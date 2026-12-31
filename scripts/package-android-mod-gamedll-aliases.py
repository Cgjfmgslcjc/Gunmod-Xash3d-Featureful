#!/usr/bin/env python3
"""Create real per-mod GameDLL/client DLLs from the verified Featureful outputs.

These are full implementation libraries, not marker DSOs that depend on a
sibling libhl at runtime. That avoids Android linker namespace/path problems
when a mod loads its GameDLL from a private XASH3D_GAMELIBDIR.
"""
from __future__ import annotations

import argparse
import re
import shutil
import subprocess
from pathlib import Path

MODS = ("opfor", "bshift", "spirit")
SERVER_REQUIRED = {
    "GiveFnptrsToDll",
    "worldspawn", "player", "weapon_pistol3", "weapon_smg3",
    "weapon_rifle3", "weapon_shotgun3", "weapon_sniperrifle3",
    "gunmod_bot",
}
CLIENT_REQUIRED = {
    "Initialize", "HUD_Init", "HUD_Redraw", "HUD_UpdateClientData",
}

def output(*args: str) -> str:
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT)

def exports(path: Path) -> set[str]:
    table = output("readelf", "--dyn-syms", "--wide", str(path))
    found: set[str] = set()
    for line in table.splitlines():
        fields = line.split()
        if len(fields) < 8 or not fields[0].rstrip(":").isdigit():
            continue
        _, _value, _size, _kind, bind, visibility, section, name = fields[:8]
        if bind == "GLOBAL" and visibility == "DEFAULT" and section != "UND":
            found.add(name.split("@", 1)[0])
    return found

def soname(path: Path) -> str | None:
    dynamic = output("readelf", "-d", str(path))
    match = re.search(r"Library soname: \[([^]]+)\]", dynamic)
    return match.group(1) if match else None

def make_alias(source: Path, destination: Path, required: set[str]) -> None:
    if not source.is_file():
        raise SystemExit(f"Missing full Featureful library: {source}")
    shutil.copy2(source, destination)
    subprocess.run(["patchelf", "--set-soname", destination.name, str(destination)],
                   check=True)
    actual = exports(destination)
    missing = required - actual
    if missing:
        raise SystemExit(f"{destination.name} lacks implementation exports: {sorted(missing)}")
    if not destination.name.startswith("libclient_") and not ({"GetEntityAPI", "GetEntityAPI2"} & actual):
        raise SystemExit(f"{destination.name} exports neither GetEntityAPI nor GetEntityAPI2")
    if soname(destination) != destination.name:
        raise SystemExit(f"{destination.name} has an incorrect DT_SONAME")
    dynamic = output("readelf", "-d", str(destination))
    if re.search(r"Shared library: \[lib(?:hl|client)_android_", dynamic):
        raise SystemExit(f"{destination.name} still depends on a base GameDLL/client library")
    print(f"OK: full implementation alias {destination.name} ({destination.stat().st_size} bytes)")

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", type=Path, required=True)
    parser.add_argument("--arch", required=True)
    args = parser.parse_args()
    directory = args.dir
    # The Android ABI directory is arm64-v8a, while Xash3D's library suffix
    # is arm64. Keep those two naming conventions separate.
    suffix = {"arm64-v8a": "arm64"}.get(args.arch, args.arch)
    server = directory / f"libhl_android_{suffix}.so"
    client = directory / f"libclient_android_{suffix}.so"
    for mod in MODS:
        make_alias(server, directory / f"lib{mod}_android_{suffix}.so", SERVER_REQUIRED)
        make_alias(client, directory / f"libclient_{mod}_android_{suffix}.so", CLIENT_REQUIRED)
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
