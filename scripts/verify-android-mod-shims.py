#!/usr/bin/env python3
"""Verify Android Xash3D GameDLL aliases retain the Featureful server dependency."""
from __future__ import annotations

import argparse
import re
import subprocess
from pathlib import Path


def output(*args: str) -> str:
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT)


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
        raise SystemExit(f"Missing Featureful server library: {server}")

    symbols = output("readelf", "--dyn-syms", str(server))
    if "GiveFnptrsToDll" not in symbols:
        raise SystemExit(f"{server_name} does not export GiveFnptrsToDll")
    if not re.search(r"GetEntityAPI2?|GetEntityAPI", symbols):
        raise SystemExit(f"{server_name} does not export GetEntityAPI/GetEntityAPI2")

    for mod in ("opfor", "bshift", "spirit"):
        alias_name = f"lib{mod}_android_{args.arch}.so"
        alias = directory / alias_name
        if not alias.is_file():
            raise SystemExit(f"Missing Xash3D Android compatibility alias: {alias_name}")
        dynamic = output("readelf", "-d", str(alias))
        needed = re.findall(r"Shared library: \[([^]]+)\]", dynamic)
        if server_name not in needed:
            raise SystemExit(
                f"{alias_name} does not have DT_NEEDED={server_name}; found {needed}"
            )
        machine = output("readelf", "-h", str(alias))
        if not re.search(r"Machine:", machine):
            raise SystemExit(f"Cannot read ELF machine for {alias_name}")
        print(f"OK: {alias_name} -> DT_NEEDED {server_name}")

    print(f"OK: {server_name} exports the GameDLL entry points required by the aliases")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
