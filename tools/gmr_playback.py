#!/usr/bin/env python3
"""Reference timeline reconstruction for Gunmod Replay (GMR) v1.

The module turns recorded server snapshots into render-ready scene states.
It does not run game physics or AI: entity state is reconstructed from the
recorded samples and continuous fields are interpolated between adjacent
server frames.
"""
from __future__ import annotations

from bisect import bisect_right
from pathlib import Path
from typing import Any

from gmr_reader import build_index, read_frame_at

# These values describe presentation state. Discrete fields (model, sequence,
# skin, effects, owner, etc.) remain those of the preceding sample.
VECTOR_FIELDS = (
    "origin", "oldorigin", "velocity", "basevelocity", "angles",
    "avelocity", "punchangle", "v_angle", "rendercolor", "view_ofs",
)
FLOAT_FIELDS = ("frame", "framerate", "scale", "renderamt", "animtime")
ANGLE_FIELDS = {"angles", "avelocity", "punchangle", "v_angle"}


def _lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def _lerp_angle(a: float, b: float, t: float) -> float:
    """Interpolate degrees over the shortest path across the 360° seam."""
    delta = (b - a + 180.0) % 360.0 - 180.0
    value = (a + delta * t) % 360.0
    return value - 360.0 if value > 180.0 else value


def _interpolate_entity(left: dict[str, Any], right: dict[str, Any], t: float) -> dict[str, Any]:
    result = dict(left)
    for field in VECTOR_FIELDS:
        a, b = left.get(field), right.get(field)
        if not isinstance(a, (list, tuple)) or not isinstance(b, (list, tuple)):
            continue
        if len(a) != 3 or len(b) != 3:
            continue
        if field in ANGLE_FIELDS:
            result[field] = tuple(_lerp_angle(float(x), float(y), t) for x, y in zip(a, b))
        else:
            result[field] = tuple(_lerp(float(x), float(y), t) for x, y in zip(a, b))
    for field in FLOAT_FIELDS:
        if field in left and field in right:
            result[field] = _lerp(float(left[field]), float(right[field]), t)
    return result


class GMRPlayback:
    """Seekable GMR v1 scene reconstruction.

    Entity identity is (edict index, edict serial). This prevents a reused
    edict slot from being mistaken for the entity that previously occupied it.
    New entities appear at their first recorded sample; removed entities stay
    visible up to (but not including) the next frame in which they are absent.
    """

    def __init__(self, recording: str | Path):
        self.path = Path(recording)
        self.index = build_index(self.path)
        self.frames = self.index["frames"]
        if not self.frames:
            raise ValueError("GMR contains no frame snapshots")
        # timeline_time accumulates frame_time and remains monotonic when
        # gpGlobals time resets after a map transition.
        self.times = [float(frame["timeline_time"]) for frame in self.frames]
        self._cache: dict[int, dict[str, Any]] = {}

    @property
    def duration(self) -> float:
        return max(0.0, self.times[-1] - self.times[0])

    @property
    def frame_count(self) -> int:
        return len(self.frames)

    def _frame(self, position: int) -> dict[str, Any]:
        if position not in self._cache:
            if len(self._cache) >= 2:
                self._cache.clear()
            self._cache[position] = read_frame_at(
                self.path, int(self.frames[position]["offset"])
            )
        return self._cache[position]

    @staticmethod
    def _entity_map(frame: dict[str, Any]) -> dict[tuple[int, int], dict[str, Any]]:
        return {
            (int(entity["index"]), int(entity["serial"])): entity
            for entity in frame["entities"]
        }

    def scene_at(self, timeline_time: float) -> dict[str, Any]:
        """Return a render-ready scene at elapsed seconds since recording start."""
        position = bisect_right(self.times, float(timeline_time)) - 1
        position = max(0, min(position, len(self.frames) - 1))
        left_meta = self.frames[position]
        left = self._frame(position)
        entities_left = self._entity_map(left)

        # Clamp before/after the recording to the nearest recorded snapshot.
        if position + 1 >= len(self.frames) or timeline_time <= self.times[0]:
            return {
                "time": float(timeline_time),
                "sample_time": self.times[position],
                "server_time": left["server_time"],
                "map": left_meta.get("map", self.index.get("initial_map", "")),
                "frame_index": left["index"],
                "interpolation": 0.0,
                "entities": list(entities_left.values()),
            }

        next_meta = self.frames[position + 1]
        next_time = self.times[position + 1]
        current_map = left_meta.get("map", self.index.get("initial_map", ""))
        next_map = next_meta.get("map", current_map)

        # Never interpolate across a map transition or a zero-duration pair.
        if next_map != current_map or next_time <= self.times[position]:
            return {
                "time": float(timeline_time),
                "sample_time": self.times[position],
                "server_time": left["server_time"],
                "map": current_map,
                "frame_index": left["index"],
                "interpolation": 0.0,
                "entities": list(entities_left.values()),
            }

        right = self._frame(position + 1)
        entities_right = self._entity_map(right)
        alpha = max(0.0, min(1.0, (float(timeline_time) - self.times[position]) /
                                  (next_time - self.times[position])))
        scene_entities = []
        for identity, entity in entities_left.items():
            following = entities_right.get(identity)
            scene_entities.append(
                _interpolate_entity(entity, following, alpha)
                if following is not None else entity
            )

        return {
            "time": float(timeline_time),
            "sample_time": self.times[position],
            "server_time": left["server_time"],
            "map": current_map,
            "frame_index": left["index"],
            "interpolation": alpha,
            "entities": scene_entities,
        }

    def clear_cache(self) -> None:
        self._cache.clear()
