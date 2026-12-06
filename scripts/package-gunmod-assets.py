#!/usr/bin/env python3
"""Build the original Gunmod Android extras.pak from its pinned source assets.

The binary is written only into the Featureful Android build worktree. It is
not committed to this public integration repository.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import struct
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "upstream" / "gunmod" / "android" / "pak"
DEST = ROOT / "upstream" / "halflife-featureful" / "android" / "app" / "src" / "main" / "assets" / "extras.pak"

REQUIRED = (
    "models/v_ar2.mdl",
    "models/p_ar2.mdl",
    "models/w_ar2.mdl",
    "models/ar2grenade.mdl",
    "models/v_gravcannon.mdl",
    "models/w_gravcannon.mdl",
    "models/v_displacer.mdl",
    "models/v_shock.mdl",
    "models/v_knife.mdl",
    "models/v_saw.mdl",
    "models/v_bgrap.mdl",
    "models/v_9mmcockgunn.mdl",
    "models/winebottle.mdl",
    "models/xash/toilet.mdl",
    "sound/ar2/ar2launch1.wav",
    "sound/ar2/ar2launch2.wav",
    "sound/weapons/bgrapple_fire.wav",
    "sound/weapons/displacer_fire.wav",
    "sound/weapons/shock_fire.wav",
    "sound/weapons/knife1.wav",
    "sound/weapons/saw_fire1.wav",
    "sprites/disp_ring.spr",
    "sprites/tongue.spr",
    "sprites/weapon_ar2.txt",
    "sprites/weapon_big_cock.txt",
    "sprites/weapon_gravgun.txt",
)

def collect_files() -> list[tuple[str, Path, int]]:
    if not SOURCE.is_dir():
        raise SystemExit(f"Original Gunmod asset directory is missing: {SOURCE}")
    entries: list[tuple[str, Path, int]] = []
    for path in sorted(SOURCE.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(SOURCE).as_posix()
        if rel.startswith(".git"):
            continue
        try:
            encoded = rel.encode("ascii")
        except UnicodeEncodeError as exc:
            raise SystemExit(f"PAK path is not ASCII: {rel}") from exc
        if len(encoded) > 55:
            raise SystemExit(f"PAK path exceeds the 55-byte GoldSrc limit: {rel}")
        entries.append((rel, path, path.stat().st_size))

    names = {name for name, _, _ in entries}
    missing = [name for name in REQUIRED if name not in names]
    if missing:
        raise SystemExit("Required Gunmod runtime assets are missing:\n  " + "\n  ".join(missing))
    if not entries:
        raise SystemExit("Gunmod asset directory contains no files")
    return entries

def build_pak(entries: list[tuple[str, Path, int]], destination: Path) -> tuple[int, str]:
    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix="extras.", suffix=".pak", dir=destination.parent)
    os.close(fd)
    temp_path = Path(temp_name)
    try:
        with temp_path.open("wb") as pak:
            pak.write(struct.pack("<4sii", b"PACK", 0, 0))
            offset = 12
            directory: list[tuple[bytes, int, int]] = []
            for name, path, expected_size in entries:
                data = path.read_bytes()
                if len(data) != expected_size:
                    raise SystemExit(f"Asset changed while packaging: {name}")
                pak.write(data)
                directory.append((name.encode("ascii"), offset, len(data)))
                offset += len(data)
            directory_offset = offset
            for name, file_offset, length in directory:
                pak.write(struct.pack("<56sii", name, file_offset, length))
            directory_size = len(directory) * 64
            pak.seek(0)
            pak.write(struct.pack("<4sii", b"PACK", directory_offset, directory_size))
        os.replace(temp_path, destination)
    finally:
        if temp_path.exists():
            temp_path.unlink()

    digest = hashlib.sha256(destination.read_bytes()).hexdigest()
    return len(entries), digest

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="validate source assets without writing a PAK")
    args = parser.parse_args()
    entries = collect_files()
    total_bytes = sum(size for _, _, size in entries)
    if args.check:
        print(f"OK: {len(entries)} Gunmod asset files found ({total_bytes} bytes); required weapon assets are present")
        return 0
    count, digest = build_pak(entries, DEST)
    print(f"Created build-worktree asset archive: {DEST}")
    print(f"PAK files: {count}; source bytes: {total_bytes}; SHA-256: {digest}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
