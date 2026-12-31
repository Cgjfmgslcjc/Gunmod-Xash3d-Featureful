#!/usr/bin/env python3
"""Verify Android Xash3D aliases resolve GameDLL exports from libhl."""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path


def output(*args: str) -> str:
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT)


def soname(path: Path) -> str | None:
    dynamic = output("readelf", "-d", str(path))
    match = re.search(r"Library soname: \[([^]]+)\]", dynamic)
    return match.group(1) if match else None


def exported_symbols(path: Path) -> set[str]:
    table = output("readelf", "--dyn-syms", "--wide", str(path))
    result: set[str] = set()
    for line in table.splitlines():
        # Require a defined, globally visible dynamic symbol. Merely finding
        # the name in a string table or an undefined import is not sufficient.
        fields = line.split()
        if len(fields) < 8 or not fields[0].rstrip(":").isdigit():
            continue
        _, _value, _size, _type, bind, visibility, section, name = fields[:8]
        if bind == "GLOBAL" and visibility == "DEFAULT" and section != "UND":
            result.add(name.split("@", 1)[0])
    return result


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", type=Path, required=True,
                        help="Directory containing the compiled Android shared libraries")
    parser.add_argument("--arch", required=True,
                        choices=("arm64", "armv7", "i386", "amd64"))
    args = parser.parse_args()

    directory = args.dir
    server_name = f"libhl_android_{args.arch}.so"
    server = directory / server_name
    if not server.is_file():
        raise SystemExit(f"Missing real Featureful GameDLL implementation: {server_name}")

    actual_server_soname = soname(server)
    if actual_server_soname != server_name:
        raise SystemExit(
            f"{server_name} has incorrect/missing DT_SONAME: {actual_server_soname!r}"
        )

    server_exports = exported_symbols(server)
    required_api = {"GiveFnptrsToDll"}
    if not required_api.issubset(server_exports):
        raise SystemExit(
            f"{server_name} is missing exported GameDLL API symbols: "
            f"{sorted(required_api - server_exports)}"
        )
    if not ({"GetEntityAPI", "GetEntityAPI2"} & server_exports):
        raise SystemExit(f"{server_name} exports neither GetEntityAPI nor GetEntityAPI2")

    # Verify representative stock and Gunmod classname entry points are in
    # the implementation library, not copied into the marker libraries.
    required_entities = {
        "worldspawn", "player", "weapon_gravgun", "weapon_ar2",
        "weapon_pistol3", "weapon_smg3", "weapon_rifle3",
        "weapon_shotgun3", "weapon_sniperrifle3",
        "item_jumpkit", "gunmod_bot",
    }
    missing_entities = required_entities - server_exports
    if missing_entities:
        raise SystemExit(
            f"{server_name} is missing exported entity classnames: "
            f"{sorted(missing_entities)}"
        )

    for mod in ("opfor", "bshift", "spirit"):
        alias_name = f"lib{mod}_android_{args.arch}.so"
        alias = directory / alias_name
        if not alias.is_file():
            raise SystemExit(f"Missing Xash3D Android compatibility alias: {alias_name}")

        actual_alias_soname = soname(alias)
        if actual_alias_soname != alias_name:
            raise SystemExit(
                f"{alias_name} has incorrect/missing DT_SONAME: {actual_alias_soname!r}"
            )

        dynamic = output("readelf", "-d", str(alias))
        needed = re.findall(r"Shared library: \[([^]]+)\]", dynamic)
        if needed.count(server_name) != 1:
            raise SystemExit(
                f"{alias_name} must depend exactly once on {server_name}; found {needed}"
            )

        alias_exports = exported_symbols(alias)
        if not {"GunmodModLibraryShimAnchor"}.issubset(alias_exports):
            raise SystemExit(f"{alias_name} is not a valid loadable shim (anchor missing)")
        forbidden = {"GiveFnptrsToDll", "GetEntityAPI", "GetEntityAPI2"} & alias_exports
        if forbidden:
            raise SystemExit(
                f"{alias_name} unexpectedly implements GameDLL API itself: {sorted(forbidden)}"
            )

        machine = output("readelf", "-h", str(alias))
        if not re.search(r"Machine:", machine):
            raise SystemExit(f"Cannot read ELF machine for {alias_name}")
        print(
            f"OK: {alias_name} is a marker/entry library; "
            f"DT_NEEDED -> {server_name}; GameDLL implementation remains in {server_name}"
        )

    print(f"OK: {server_name} exports the GameDLL entry points used by Xash3D")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
