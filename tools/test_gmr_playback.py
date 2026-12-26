import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).parent
for module_name in ("gmr_reader", "gmr_playback"):
    spec = importlib.util.spec_from_file_location(module_name, TOOLS / f"{module_name}.py")
    module = importlib.util.module_from_spec(spec)
    import sys
    sys.modules[module_name] = module
    spec.loader.exec_module(module)
    globals()[module_name] = module


def u16(v): return struct.pack("<H", v)
def u32(v): return struct.pack("<I", v)
def u64(v): return struct.pack("<Q", v)
def f32(v): return struct.pack("<f", v)
def string(s):
    raw = s.encode("utf-8")
    return u16(len(raw)) + raw


def entity(index, serial, origin, angles=(0.0, 0.0, 0.0)):
    data = u32(index) + u32(serial)
    values = {
        "classname": "player", "globalname": "", "model": "models/player.mdl",
        "viewmodel": "", "weaponmodel": "", "team": "", "target": "",
        "targetname": "", "netname": "Player", "message": "",
        "noise": "", "noise1": "", "noise2": "", "noise3": "",
    }
    data += b"".join(string(values[name]) for name in gmr_reader.STRING_FIELDS)
    data += b"".join(u32(0) for _ in gmr_reader.INTEGER_FIELDS)
    vectors = {name: (0.0, 0.0, 0.0) for name in gmr_reader.VECTOR_FIELDS}
    vectors["origin"] = origin
    vectors["angles"] = angles
    data += b"".join(struct.pack("<fff", *vectors[name]) for name in gmr_reader.VECTOR_FIELDS)
    floats = {name: 0.0 for name in gmr_reader.FLOAT_FIELDS}
    data += b"".join(f32(floats[name]) for name in gmr_reader.FLOAT_FIELDS)
    data += bytes(6)
    data += b"".join(struct.pack("<II", 0xFFFFFFFF, 0xFFFFFFFF)
                     for _ in gmr_reader.REFERENCE_FIELDS)
    return data


def make_recording(path):
    data = bytes((71, 77, 82, 0)) + u16(1) + u16(0) + u32(0x01020304) + u32(0) + string("crossfire")
    data += b"FRAM" + u64(0) + f32(1.0) + f32(0.01) + u32(1)
    data += entity(1, 10, (0.0, 0.0, 0.0), (0.0, 350.0, 0.0))
    data += b"FRAM" + u64(1) + f32(2.0) + f32(0.01) + u32(2)
    data += entity(1, 10, (100.0, 0.0, 0.0), (0.0, 10.0, 0.0))
    data += entity(2, 20, (5.0, 0.0, 0.0))
    data += b"END!" + u64(2)
    path.write_bytes(data)
    return path


class GMRPlaybackTests(unittest.TestCase):
    def test_interpolates_continuous_state_and_wraps_angles(self):
        with tempfile.TemporaryDirectory() as directory:
            playback = gmr_playback.GMRPlayback(make_recording(Path(directory) / "test.gmr"))
            scene = playback.scene_at(0.005)
            player = next(item for item in scene["entities"] if item["index"] == 1)
            self.assertAlmostEqual(player["origin"][0], 50.0, places=5)
            self.assertAlmostEqual(player["angles"][1], 0.0, places=5)
            self.assertEqual(scene["map"], "crossfire")
            self.assertAlmostEqual(scene["interpolation"], 0.5, places=5)

    def test_new_entity_appears_at_its_first_sample(self):
        with tempfile.TemporaryDirectory() as directory:
            playback = gmr_playback.GMRPlayback(make_recording(Path(directory) / "test.gmr"))
            self.assertEqual(len(playback.scene_at(0.005)["entities"]), 1)
            self.assertEqual(len(playback.scene_at(0.01)["entities"]), 2)

    def test_seek_clamps_to_recorded_range(self):
        with tempfile.TemporaryDirectory() as directory:
            playback = gmr_playback.GMRPlayback(make_recording(Path(directory) / "test.gmr"))
            self.assertEqual(playback.scene_at(-10)["frame_index"], 0)
            self.assertEqual(playback.scene_at(99)["frame_index"], 1)


    def test_map_switch_uses_elapsed_clock_and_disables_cross_map_interpolation(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "map-switch.gmr"
            data = bytes((71, 77, 82, 0)) + u16(1) + u16(0) + u32(0x01020304) + u32(0) + string("crossfire")
            data += b"FRAM" + u64(0) + f32(120.0) + f32(0.01) + u32(1)
            data += entity(1, 10, (0.0, 0.0, 0.0))
            data += b"MAP " + string("c1a1")
            data += b"FRAM" + u64(1) + f32(0.0) + f32(0.01) + u32(1)
            data += entity(1, 10, (100.0, 0.0, 0.0))
            data += b"END!" + u64(2)
            path.write_bytes(data)

            validation = gmr_reader.validate(path)
            self.assertNotIn("error", validation)
            playback = gmr_playback.GMRPlayback(path)
            self.assertAlmostEqual(playback.duration, 0.01)
            between = playback.scene_at(0.005)
            self.assertEqual(between["map"], "crossfire")
            self.assertEqual(between["interpolation"], 0.0)
            self.assertAlmostEqual(between["entities"][0]["origin"][0], 0.0)
            after = playback.scene_at(0.01)
            self.assertEqual(after["map"], "c1a1")
            self.assertEqual(after["frame_index"], 1)

    def test_cache_is_bounded(self):
        with tempfile.TemporaryDirectory() as directory:
            playback = gmr_playback.GMRPlayback(make_recording(Path(directory) / "test.gmr"))
            playback.scene_at(0.005)
            self.assertLessEqual(len(playback._cache), 2)


if __name__ == "__main__":
    unittest.main()
