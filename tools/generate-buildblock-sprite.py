#!/usr/bin/env python3
"""Generate a deterministic 64x64 paletted checker texture in GoldSrc SPR format."""
from __future__ import annotations
import argparse
import math
import struct
from pathlib import Path

def build() -> bytes:
    width = height = 64
    # Half-Life SPR v2 header: IDSP, version, type, texFormat, radius,
    # bounds, frame count, cull mode, sync type.
    header = struct.pack("<10i", 0x50534449, 2, 0, 0,
                         int(math.sqrt(width * width + height * height) / 2),
                         width, height, 1, 1, 0)
    palette = bytearray(256 * 3)
    colors = ((0, 0, 0), (210, 0, 210), (35, 0, 35), (255, 255, 255))
    for i, rgb in enumerate(colors):
        palette[i * 3:i * 3 + 3] = bytes(rgb)
    # Index 255 is conventionally transparent; do not use it.
    pixels = bytearray(width * height)
    for y in range(height):
        for x in range(width):
            cell = ((x // 8) ^ (y // 8)) & 1
            pixels[y * width + x] = 1 if cell else 2
            if x in (0, width - 1) or y in (0, height - 1):
                pixels[y * width + x] = 3
    return (header + struct.pack("<H", 256) + bytes(palette) +
            struct.pack("<i4i", 0, 0, 0, width, height) + pixels)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = build()
    if args.check:
        if not args.output.is_file() or args.output.read_bytes() != data:
            raise SystemExit("Build Block SPR is missing or differs from deterministic generator output")
        print("OK: Build Block surface texture SPR header, palette and frame payload match")
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(data)
        print(f"Generated Build Block surface texture: {args.output} ({len(data)} bytes)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
