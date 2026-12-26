#!/usr/bin/env python3
"""Reader and validator for Gunmod Replay (GMR) version 1 recordings.

This module intentionally uses only Python's standard library so it can be
used in desktop tooling and CI without additional dependencies.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import BinaryIO, Iterator

MAGIC = b"GMR\0"
VERSION = 1
ENDIAN_MARKER = 0x01020304

STRING_FIELDS = (
    "classname", "globalname", "model", "viewmodel", "weaponmodel", "team",
    "target", "targetname", "netname", "message", "noise", "noise1",
    "noise2", "noise3",
)
INTEGER_FIELDS = (
    "modelindex", "fixangle", "movetype", "solid", "skin", "body", "effects",
    "sequence", "gaitsequence", "rendermode", "renderfx", "deadflag", "weapons",
    "spawnflags", "flags", "colormap", "waterlevel", "watertype", "button",
    "impulse", "playerclass", "weaponanim", "pushmsec", "bInDuck",
    "flTimeStepSound", "flSwimTime", "flDuckTime", "iStepLeft", "gamestate",
    "oldbuttons", "groupinfo", "iuser1", "iuser2", "iuser3", "iuser4",
)
VECTOR_FIELDS = (
    "origin", "oldorigin", "velocity", "basevelocity", "clbasevelocity",
    "movedir", "angles", "avelocity", "punchangle", "v_angle", "endpos",
    "startpos", "absmin", "absmax", "mins", "maxs", "size", "view_ofs",
    "rendercolor", "vuser1", "vuser2", "vuser3", "vuser4",
)
FLOAT_FIELDS = (
    "impacttime", "starttime", "idealpitch", "pitch_speed", "ideal_yaw",
    "yaw_speed", "ltime", "nextthink", "gravity", "friction", "frame",
    "animtime", "framerate", "scale", "renderamt", "health", "frags",
    "takedamage", "max_health", "teleport_time", "armortype", "armorvalue",
    "dmg_take", "dmg_save", "dmg", "dmgtime", "speed", "air_finished",
    "pain_finished", "radsuit_finished", "maxspeed", "fov", "flFallVelocity",
    "fuser1", "fuser2", "fuser3", "fuser4",
)
REFERENCE_FIELDS = (
    "chain", "dmg_inflictor", "enemy", "aiment", "owner", "groundentity",
    "euser1", "euser2", "euser3", "euser4",
)


class GMRFormatError(ValueError):
    pass


class _Reader:
    def __init__(self, stream: BinaryIO):
        self.stream = stream
        self.offset = 0

    def read(self, size: int) -> bytes:
        data = self.stream.read(size)
        self.offset += len(data)
        if len(data) != size:
            raise EOFError(
                f"unexpected end of file at byte {self.offset}; "
                f"needed {size} bytes, received {len(data)}"
            )
        return data

    def unpack(self, fmt: str):
        size = struct.calcsize("<" + fmt)
        return struct.unpack("<" + fmt, self.read(size))[0] if len(fmt) == 1 else struct.unpack("<" + fmt, self.read(size))

    def u16(self) -> int:
        return self.unpack("H")

    def u32(self) -> int:
        return self.unpack("I")

    def u64(self) -> int:
        return self.unpack("Q")

    def f32(self) -> float:
        return self.unpack("f")

    def string(self) -> str:
        length = self.u16()
        raw = self.read(length)
        return raw.decode("utf-8", errors="replace")


def _read_entity(reader: _Reader) -> dict:
    entity = {
        "index": reader.u32(),
        "serial": reader.u32(),
    }
    for name in STRING_FIELDS:
        entity[name] = reader.string()
    for name in INTEGER_FIELDS:
        entity[name] = reader.u32()
    for name in VECTOR_FIELDS:
        entity[name] = reader.unpack("fff")
    for name in FLOAT_FIELDS:
        entity[name] = reader.f32()
    entity["controller"] = list(reader.read(4))
    entity["blending"] = list(reader.read(2))
    references = {}
    for name in REFERENCE_FIELDS:
        index, serial = reader.unpack("II")
        references[name] = None if index == 0xFFFFFFFF else {
            "index": index, "serial": serial
        }
    entity["references"] = references
    return entity


def iter_recording(path: str | Path) -> Iterator[dict]:
    """Yield header, frame, map and end records without loading the whole file."""
    with Path(path).open("rb") as stream:
        reader = _Reader(stream)
        if reader.read(4) != MAGIC:
            raise GMRFormatError("not a GMR recording (bad magic)")
        version = reader.u16()
        flags = reader.u16()
        endian = reader.u32()
        reserved = reader.u32()
        if version != VERSION:
            raise GMRFormatError(f"unsupported GMR version {version}")
        if endian != ENDIAN_MARKER:
            raise GMRFormatError(f"unexpected endian marker 0x{endian:08x}")
        initial_map = reader.string()
        current_map = initial_map
        yield {
            "type": "header", "version": version, "flags": flags,
            "reserved": reserved, "map": initial_map,
        }

        while True:
            tag = stream.read(4)
            if not tag:
                return
            reader.offset += len(tag)
            if len(tag) != 4:
                raise EOFError(f"truncated chunk tag at byte {reader.offset}")
            if tag == b"FRAM":
                chunk_offset = reader.offset - 4
                frame_index = reader.u64()
                server_time = reader.f32()
                frame_time = reader.f32()
                count = reader.u32()
                if count > 1_000_000:
                    raise GMRFormatError(f"implausible entity count {count}")
                entities = [_read_entity(reader) for _ in range(count)]
                yield {
                    "type": "frame", "index": frame_index, "offset": chunk_offset,
                    "server_time": server_time, "frame_time": frame_time,
                    "map": current_map, "entities": entities,
                }
            elif tag == b"MAP ":
                current_map = reader.string()
                yield {"type": "map", "name": current_map}
            elif tag == b"END!":
                yield {"type": "end", "frames": reader.u64()}
                if stream.read(1):
                    raise GMRFormatError("unexpected bytes after END! chunk")
                return
            else:
                raise GMRFormatError(
                    f"unknown chunk {tag!r} at byte {reader.offset - 4}"
                )


def build_index(path: str | Path) -> dict:
    """Build a compact seek index without retaining entity snapshots in memory."""
    result = {
        "path": str(path), "version": None, "initial_map": "",
        "frames": [], "map_changes": [], "clean_end": False,
    }
    timeline_time = 0.0
    have_frame = False
    for record in iter_recording(path):
        if record["type"] == "header":
            result["version"] = record["version"]
            result["initial_map"] = record["map"]
        elif record["type"] == "frame":
            if have_frame:
                timeline_time += max(0.0, float(record["frame_time"]))
            have_frame = True
            result["frames"].append({
                "index": record["index"], "offset": record["offset"],
                "server_time": record["server_time"],
                "frame_time": record["frame_time"],
                "timeline_time": timeline_time,
                "map": record["map"],
                "entity_count": len(record["entities"]),
            })
        elif record["type"] == "map":
            result["map_changes"].append(record["name"])
        elif record["type"] == "end":
            result["clean_end"] = True
            result["declared_frames"] = record["frames"]
    return result


def read_frame_at(path: str | Path, offset: int) -> dict:
    """Read one complete frame directly from its indexed byte offset."""
    with Path(path).open("rb") as stream:
        stream.seek(offset)
        reader = _Reader(stream)
        if reader.read(4) != b"FRAM":
            raise GMRFormatError(f"no FRAM chunk at byte offset {offset}")
        frame_index = reader.u64()
        server_time = reader.f32()
        frame_time = reader.f32()
        count = reader.u32()
        if count > 1_000_000:
            raise GMRFormatError(f"implausible entity count {count}")
        entities = [_read_entity(reader) for _ in range(count)]
        return {
            "type": "frame", "index": frame_index, "offset": offset,
            "server_time": server_time, "frame_time": frame_time,
            "entities": entities,
        }


def validate(path: str | Path) -> dict:
    summary = {
        "path": str(path), "version": None, "initial_map": "",
        "frames": 0, "entity_samples": 0, "map_changes": [],
        "clean_end": False, "declared_frames": None, "last_frame": None,
    }
    try:
        for record in iter_recording(path):
            if record["type"] == "header":
                summary["version"] = record["version"]
                summary["initial_map"] = record["map"]
            elif record["type"] == "frame":
                expected_index = summary["frames"]
                if record["index"] != expected_index:
                    summary["error"] = (
                        f"non-contiguous frame index: expected {expected_index}, "
                        f"got {record['index']}"
                    )
                if (summary["last_frame"] is not None and
                        record["map"] == summary.get("last_map") and
                        record["server_time"] < summary.get("last_server_time", record["server_time"])):
                    summary["error"] = "server time moves backwards within one map"
                summary["frames"] += 1
                summary["entity_samples"] += len(record["entities"])
                summary["last_frame"] = record["index"]
                summary["last_server_time"] = record["server_time"]
                summary["last_map"] = record["map"]
            elif record["type"] == "map":
                summary["map_changes"].append(record["name"])
            elif record["type"] == "end":
                summary["clean_end"] = True
                summary["declared_frames"] = record["frames"]
                if record["frames"] != summary["frames"]:
                    summary["error"] = (
                        f"END! declares {record['frames']} frames, "
                        f"but {summary['frames']} were read"
                    )
    except EOFError as exc:
        summary["truncated"] = str(exc)
    except GMRFormatError as exc:
        summary["error"] = str(exc)
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspect or validate a .gmr replay file")
    parser.add_argument("recording", type=Path)
    parser.add_argument("--json", action="store_true", help="print machine-readable JSON")
    args = parser.parse_args()
    result = validate(args.recording)
    if args.json:
        print(json.dumps(result, ensure_ascii=False, indent=2))
    else:
        print(f"GMR v{result['version']} | map: {result['initial_map'] or '(unknown)'}")
        print(f"Frames: {result['frames']} | entity samples: {result['entity_samples']}")
        print(f"Map changes: {len(result['map_changes'])} | clean stop: {result['clean_end']}")
        if result["declared_frames"] is not None:
            print(f"Declared frames: {result['declared_frames']}")
        if result.get("truncated"):
            print(f"TRUNCATED: {result['truncated']}")
        if result.get("error"):
            print(f"INVALID: {result['error']}")
    return 0 if result["version"] == VERSION and "error" not in result and "truncated" not in result else 1


if __name__ == "__main__":
    sys.exit(main())
