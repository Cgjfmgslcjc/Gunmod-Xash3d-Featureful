#!/usr/bin/env python3
"""Relink one tiny Android GameDLL shim without shell-expanding $ORIGIN."""
from __future__ import annotations

import argparse
from pathlib import Path
import subprocess


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--clang", required=True)
    parser.add_argument("--target", required=True)
    parser.add_argument("--sysroot", default="")
    parser.add_argument("--include-dir", required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--server", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--mod-id", type=int, required=True)
    args = parser.parse_args()

    output = Path(args.output)
    command = [
        args.clang,
        f"--target={args.target}",
    ]
    if args.sysroot:
        command.append(f"--sysroot={args.sysroot}")
    command.extend([
        "-I", args.include_dir,
        f"-DGUNMOD_SHIM_MOD_ID={args.mod_id}",
        f'-DGUNMOD_SERVER_LIBRARY_NAME="{Path(args.server).name}"',
        "-fPIC",
        "-shared",
        args.source,
        "-Wl,--no-as-needed",
        args.server,
        "-ldl",
        "-Wl,-rpath,$ORIGIN",
        f"-Wl,-soname,{output.name}",
        "-o", str(output),
    ])

    subprocess.run(command, check=True)
    if not output.is_file() or output.stat().st_size == 0:
        raise SystemExit(f"Android shim relink produced no output: {output}")
    print(f"Relinked {output.name} with literal $ORIGIN and mod identity {args.mod_id}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
