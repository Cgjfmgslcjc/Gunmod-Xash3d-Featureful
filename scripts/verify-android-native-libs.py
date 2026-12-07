#!/usr/bin/env python3
"""Verify that native compile outputs contain the expected Android ARM64 ELF libraries."""
from __future__ import annotations
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "upstream" / "halflife-featureful" / "android" / "app" / "build"
EXPECTED = ("libhl_android_arm64.so", "libclient_android_arm64.so")

def inspect(path: Path) -> tuple[int, int]:
    data = path.read_bytes()[:20]
    if len(data) < 20 or data[:4] != b"\\x7fELF":
        raise ValueError("not an ELF file")
    elf_class, encoding = data[4], data[5]
    if elf_class != 2:
        raise ValueError(f"expected ELF64, got ELF class {elf_class}")
    if encoding not in (1, 2):
        raise ValueError(f"unsupported ELF byte order {encoding}")
    endian = "<" if encoding == 1 else ">"
    machine = struct.unpack(endian + "H", data[18:20])[0]
    return elf_class, machine

def main() -> int:
    failures = []
    for name in EXPECTED:
        matches = list(BUILD.rglob(name)) if BUILD.is_dir() else []
        valid = []
        for path in matches:
            try:
                elf_class, machine = inspect(path)
                if machine == 183:
                    valid.append(path)
            except (OSError, ValueError) as exc:
                failures.append(f"{path}: {exc}")
        if not valid:
            failures.append(f"{name}: no valid ELF64 AArch64 output found")
        else:
            for path in valid:
                print(f"OK: {path.relative_to(ROOT)} is ELF64/AArch64")
    if failures:
        print("\\n".join(f"ERROR: {item}" for item in failures), file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
