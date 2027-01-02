#!/usr/bin/env python3
"""Generate a soft additive GoldSrc beam sprite for volumetric light shafts."""
from __future__ import annotations
import argparse
import math
import struct
from pathlib import Path

def build() -> bytes:
    width, height = 128, 64
    header = struct.pack(
        "<10i", 0x50534449, 2, 0, 0,
        int(math.sqrt(width * width + height * height) / 2),
        width, height, 1, 1, 0,
    )
    # Paletted SPRs have a single transparent index. Encode the soft edge as
    # a grayscale intensity ramp; additive beam blending turns black into
    # transparent-looking pixels without requiring an alpha-capable renderer.
    palette = bytearray(256 * 3)
    for i in range(255):
        palette[i * 3:i * 3 + 3] = bytes((i, i, i))
    palette[255 * 3:255 * 3 + 3] = bytes((0, 0, 0))

    pixels = bytearray(width * height)
    center = (height - 1) * 0.5
    sigma = height * 0.19
    for y in range(height):
        vertical = math.exp(-0.5 * ((y - center) / sigma) ** 2)
        for x in range(width):
            modulation = 0.94 + 0.06 * math.sin((x / width) * math.pi * 2.0)
            intensity = max(0, min(254, int(254 * vertical * modulation)))
            pixels[y * width + x] = intensity if intensity > 1 else 0

    frame = struct.pack("<i4i", 0, 0, 0, width, height)
    return header + struct.pack("<H", 256) + bytes(palette) + frame + bytes(pixels)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = build()
    if args.check:
        if not args.output.is_file() or args.output.read_bytes() != data:
            raise SystemExit("Volumetric beam SPR differs from deterministic generator output")
        print("OK: volumetric beam SPR palette and frame payload match")
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(data)
        print(f"Generated volumetric beam SPR: {args.output} ({len(data)} bytes)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
