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
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "upstream" / "gunmod" / "android" / "pak"
INTEGRATION_ASSETS = ROOT / "port" / "gunmod" / "assets"
DEST = ROOT / "upstream" / "halflife-featureful" / "android" / "app" / "src" / "main" / "assets" / "extra.pak"

REQUIRED = (
    # Every Gunmod-owned model, sprite and sound reported missing in the supplied engine.log.
    "models/xash/error.mdl",
    "models/combine_rifle_cartridge01.mdl",
    "models/combine_rifle_ammo01.mdl",
    "models/ar2grenade.mdl",
    "models/player/nero/nero.mdl",
    "models/winebottle.mdl",
    "models/xash/barrel_blue.mdl",
    "models/xash/barrel_brown.mdl",
    "models/xash/toilet.mdl",
    "models/w_bgrap.mdl",
    "models/v_bgrap.mdl",
    "models/p_bgrap.mdl",
    "models/shock_effect.mdl",
    "models/w_saw.mdl",
    "models/v_saw.mdl",
    "models/p_saw.mdl",
    "models/w_displacer.mdl",
    "models/v_displacer.mdl",
    "models/p_displacer.mdl",
    "models/w_shock.mdl",
    "models/v_shock.mdl",
    "models/p_shock.mdl",
    "models/w_knife.mdl",
    "models/v_knife.mdl",
    "models/p_knife.mdl",
    "models/w_gravcannon.mdl",
    "models/w_gravcannonT.mdl",
    "models/v_gravcannon.mdl",
    "models/p_gravcannon.mdl",
    "models/w_ar2.mdl",
    "models/v_ar2.mdl",
    "models/p_ar2.mdl",
    "models/w_9mmcockgunn.mdl",
    "models/v_9mmcockgunn.mdl",
    "models/p_9mmcockgunn.mdl",
    "models/w_saw_clip.mdl",
    "sprites/tongue.spr",
    "sprites/volumetric_beam.spr",
    "sprites/disp_ring.spr",
    "sprites/ar2.spr",
    "sprites/weapon_ar2.txt",
    "sprites/weapon_big_cock.txt",
    "sprites/weapon_displacer.txt",
    "sprites/weapon_grapple.txt",
    "sprites/weapon_gravgun.txt",
    "sprites/weapon_knife.txt",
    "sprites/weapon_m249.txt",
    "sprites/weapon_shockrifle.txt",
    "sprites/weapon_gateofbabylon.txt",
    "sprites/weapon_portalgun.txt",
    "sound/ar2/ar2launch1.wav",
    "sound/ar2/ar2launch2.wav",
    "sound/ar2/ar2gravgun.wav",
    "sound/ar2/ar2strike1.wav",
    "sound/ar2/ar2strike2.wav",
    "sound/ar2/ar2bounce1.wav",
    "sound/ar2/ar2bounce2.wav",
    "sound/ar2/ar2explosion.wav",
    "sound/ar2s1.wav",
    "sound/ar2launch.wav",
    "sound/weapons/alienweap_draw.wav",
    "sound/weapons/bgrapple_release.wav",
    "sound/weapons/bgrapple_impact.wav",
    "sound/weapons/bgrapple_fire.wav",
    "sound/weapons/bgrapple_cough.wav",
    "sound/weapons/bgrapple_pull.wav",
    "sound/weapons/bgrapple_wait.wav",
    "sound/weapons/saw_fire1.wav",
    "sound/weapons/saw_fire2.wav",
    "sound/weapons/saw_fire3.wav",
    "sound/weapons/saw_reload.wav",
    "sound/weapons/saw_reload2.wav",
    "sound/weapons/displacer_fire.wav",
    "sound/weapons/displacer_self.wav",
    "sound/weapons/displacer_spin.wav",
    "sound/weapons/displacer_spin2.wav",
    "sound/weapons/displacer_impact.wav",
    "sound/weapons/displacer_teleport.wav",
    "sound/weapons/shock_fire.wav",
    "sound/weapons/shock_recharge.wav",
    "sound/weapons/shock_draw.wav",
    "sound/weapons/shock_impact.wav",
    "sound/weapons/shock_discharge.wav",
    "sound/weapons/knife1.wav",
    "sound/weapons/knife2.wav",
    "sound/weapons/knife3.wav",
    "sound/weapons/knife_hit_flesh1.wav",
    "sound/weapons/knife_hit_flesh2.wav",
    "sound/weapons/knife_hit_wall1.wav",
    "sound/weapons/knife_hit_wall2.wav",
)

def ensure_gravgun_world_texture_companion() -> None:
    """Create the external texture model required by w_gravcannon.mdl.

    The pinned Android PAK's world model has zero embedded textures. Xash3D
    therefore looks for models/w_gravcannonT.mdl. The third-person model
    carries the matching world/physics-cannon texture set, so use its valid
    StudioMDL texture lump as the companion. The engine only consumes the
    texture and skin tables from this companion.
    """
    source = SOURCE / "models" / "p_gravcannon.mdl"
    target = INTEGRATION_ASSETS / "models" / "w_gravcannonT.mdl"
    if not source.is_file():
        raise SystemExit(f"Cannot generate gravcannon world textures: source model missing: {source}")
    data = source.read_bytes()
    if len(data) < 244 or data[:4] != b"IDST":
        raise SystemExit("p_gravcannon.mdl is not a valid GoldSrc StudioMDL file")
    version = struct.unpack_from("<i", data, 4)[0]
    declared_length = struct.unpack_from("<i", data, 72)[0]
    if version != 10 or declared_length != len(data):
        raise SystemExit(
            f"p_gravcannon.mdl header mismatch: version={version}, length={declared_length}, bytes={len(data)}"
        )
    num_textures, texture_index, texture_data_index = struct.unpack_from("<iii", data, 180)
    num_skin_refs, num_skin_families, skin_index = struct.unpack_from("<iii", data, 192)
    if num_textures <= 0 or texture_index < 244 or texture_index + num_textures * 80 > len(data):
        raise SystemExit("p_gravcannon.mdl has no valid embedded texture table")
    if num_skin_refs <= 0 or num_skin_families <= 0 or skin_index < 244:
        raise SystemExit("p_gravcannon.mdl has no valid skin-reference table")
    for index in range(num_textures):
        offset = texture_index + index * 80
        width, height, pixel_index = struct.unpack_from("<iii", data, offset + 68)
        if width <= 0 or height <= 0 or pixel_index < texture_data_index:
            raise SystemExit(f"Invalid gravcannon texture entry {index}")
        if pixel_index + width * height + 768 > len(data):
            raise SystemExit(f"Gravcannon texture entry {index} exceeds the source model")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)


def verify_ar2_hud_metadata() -> None:
    """Validate the stock GoldSrc weapon sprite manifest used by Featureful's HUD."""
    metadata = SOURCE / "sprites" / "weapon_ar2.txt"
    try:
        lines = metadata.read_text(encoding="ascii").splitlines()
    except (OSError, UnicodeError) as exc:
        raise SystemExit(f"Cannot read original AR2 HUD metadata: {exc}") from exc

    declared_count = None
    records: list[tuple[str, int, str]] = []
    for line in lines:
        line = line.split("//", 1)[0].strip()
        if not line:
            continue
        fields = line.split()
        if declared_count is None:
            try:
                declared_count = int(fields[0])
            except (ValueError, IndexError) as exc:
                raise SystemExit("AR2 HUD metadata has no valid sprite-count header") from exc
            continue
        if len(fields) != 7:
            raise SystemExit(f"Malformed AR2 HUD sprite entry: {line}")
        try:
            records.append((fields[0], int(fields[1]), fields[2]))
        except ValueError as exc:
            raise SystemExit(f"Invalid resolution in AR2 HUD sprite entry: {line}") from exc

    if declared_count != len(records):
        raise SystemExit(
            f"AR2 HUD sprite-count mismatch: header declares {declared_count}, found {len(records)}"
        )

    expected = {
        (name, resolution, sprite)
        for resolution, sprite in ((320, "ar2"), (640, "ar2"))
        for name in ("weapon", "weapon_s")
    }
    expected.update({
        ("ammo", 320, "320hud2"),
        ("ammo2", 320, "320hud2"),
        ("crosshair", 320, "crosshairs"),
        ("autoaim", 320, "crosshairs"),
        ("ammo", 640, "640hud7"),
        ("ammo2", 640, "640hud7"),
        ("crosshair", 640, "crosshairs"),
        ("autoaim", 640, "crosshairs"),
    })
    if set(records) != expected or len(records) != len(expected):
        raise SystemExit("AR2 HUD metadata does not match the original 320/640 sprite layout")


def collect_files() -> list[tuple[str, Path, int]]:
    # Generate the Build Block texture and the soft additive volumetric beam texture.
    subprocess.run(
        [sys.executable, str(ROOT / "scripts" / "generate-volumetric-beam-sprite.py"),
         str(INTEGRATION_ASSETS / "sprites" / "volumetric_beam.spr")],
        check=True,
    )
    subprocess.run(
        [sys.executable, str(ROOT / "scripts" / "generate-buildblock-sprite.py"),
         str(INTEGRATION_ASSETS / "sprites" / "buildblock.spr")],
        check=True,
    )
    if not SOURCE.is_dir():
        raise SystemExit(f"Original Gunmod asset directory is missing: {SOURCE}")
    ensure_gravgun_world_texture_companion()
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

    # Integration-owned HUD metadata is overlaid into the same extras.pak.
    # It is kept outside the pinned upstream submodule to preserve provenance.
    if INTEGRATION_ASSETS.is_dir():
        existing = {name for name, _, _ in entries}
        for path in sorted(INTEGRATION_ASSETS.rglob("*")):
            if not path.is_file():
                continue
            rel = path.relative_to(INTEGRATION_ASSETS).as_posix()
            if rel in existing:
                raise SystemExit(f"Integration asset collides with upstream Gunmod asset: {rel}")
            try:
                encoded = rel.encode("ascii")
            except UnicodeEncodeError as exc:
                raise SystemExit(f"PAK path is not ASCII: {rel}") from exc
            if len(encoded) > 55:
                raise SystemExit(f"PAK path exceeds the 55-byte GoldSrc limit: {rel}")
            entries.append((rel, path, path.stat().st_size))
            existing.add(rel)

    names = {name for name, _, _ in entries}
    missing = [name for name in REQUIRED if name not in names]
    if missing:
        raise SystemExit("Required Gunmod runtime assets are missing:\n  " + "\n  ".join(missing))
    if not entries:
        raise SystemExit("Gunmod asset directory contains no files")
    verify_ar2_hud_metadata()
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

def verify_pak(path: Path, expected: list[tuple[str, Path, int]]) -> None:
    data = path.read_bytes()
    if len(data) < 12:
        raise SystemExit("Generated PAK is shorter than its 12-byte header")
    magic, directory_offset, directory_size = struct.unpack_from("<4sii", data, 0)
    if magic != b"PACK":
        raise SystemExit("Generated archive does not have a GoldSrc PACK header")
    if directory_size != len(expected) * 64:
        raise SystemExit(f"PAK directory size mismatch: expected {len(expected) * 64}, got {directory_size}")
    if directory_offset < 12 or directory_offset + directory_size != len(data):
        raise SystemExit("PAK directory offsets do not cover the end of the archive")
    found: dict[str, tuple[int, int]] = {}
    for index in range(len(expected)):
        base = directory_offset + index * 64
        raw_name, file_offset, length = struct.unpack_from("<56sii", data, base)
        name = raw_name.split(b"\0", 1)[0].decode("ascii")
        if name in found:
            raise SystemExit(f"Duplicate path in generated PAK: {name}")
        if file_offset < 12 or length < 0 or file_offset + length > directory_offset:
            raise SystemExit(f"Invalid PAK data range for {name}")
        found[name] = (file_offset, length)

    if set(found) != {name for name, _, _ in expected}:
        raise SystemExit("Generated PAK file list does not match the pinned source asset list")
    for name, source, source_size in expected:
        file_offset, length = found[name]
        if length != source_size or data[file_offset:file_offset + length] != source.read_bytes():
            raise SystemExit(f"Generated PAK payload does not match source asset: {name}")

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="validate source assets without writing a PAK")
    args = parser.parse_args()
    entries = collect_files()
    total_bytes = sum(size for _, _, size in entries)
    if args.check:
        import tempfile
        with tempfile.TemporaryDirectory(prefix="gunmod-pak-check-") as temp_dir:
            test_pak = Path(temp_dir) / "extras.pak"
            build_pak(entries, test_pak)
            verify_pak(test_pak, entries)
        print(f"OK: {len(entries)} Gunmod asset files found ({total_bytes} bytes); PACK header, directory and every payload verified")
        return 0
    count, digest = build_pak(entries, DEST)
    print(f"Created build-worktree asset archive: {DEST}")
    print(f"PAK files: {count}; source bytes: {total_bytes}; SHA-256: {digest}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
