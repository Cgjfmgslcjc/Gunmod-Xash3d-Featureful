import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

MODULE_PATH = Path(__file__).with_name("gmr_reader.py")
SPEC = importlib.util.spec_from_file_location("gmr_reader", MODULE_PATH)
gmr = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(gmr)


def u16(v): return struct.pack("<H", v)
def u32(v): return struct.pack("<I", v)
def u64(v): return struct.pack("<Q", v)
def f32(v): return struct.pack("<f", v)
def string(s):
    b = s.encode("utf-8")
    return u16(len(b)) + b


def minimal_entity():
    data = u32(1) + u32(7)
    data += b"".join(string("") for _ in gmr.STRING_FIELDS)
    data += b"".join(u32(0) for _ in gmr.INTEGER_FIELDS)
    data += b"".join(struct.pack("<fff", 0.0, 0.0, 0.0) for _ in gmr.VECTOR_FIELDS)
    data += b"".join(f32(0.0) for _ in gmr.FLOAT_FIELDS)
    data += bytes(6)
    data += b"".join(struct.pack("<II", 0xFFFFFFFF, 0xFFFFFFFF) for _ in gmr.REFERENCE_FIELDS)
    return data


def sample_file(clean=True):
    data = b"GMR\0" + u16(1) + u16(0) + u32(0x01020304) + u32(0) + string("crossfire")
    data += b"FRAM" + u64(0) + f32(1.0) + f32(0.01) + u32(1) + minimal_entity()
    data += b"FRAM" + u64(1) + f32(1.01) + f32(0.01) + u32(1) + minimal_entity()
    if clean:
        data += b"END!" + u64(2)
    return data

class GMRReaderTests(unittest.TestCase):
    def write_temp(self, data):
        f = tempfile.NamedTemporaryFile(delete=False)
        f.write(data)
        f.close()
        self.addCleanup(lambda: Path(f.name).unlink(missing_ok=True))
        return Path(f.name)

    def test_round_trip_minimal_frame(self):
        result = gmr.validate(self.write_temp(sample_file()))
        self.assertEqual(result["version"], 1)
        self.assertEqual(result["initial_map"], "crossfire")
        self.assertEqual(result["frames"], 2)
        self.assertEqual(result["entity_samples"], 2)
        self.assertTrue(result["clean_end"])
        self.assertEqual(result["declared_frames"], 2)

    def test_incomplete_file_keeps_complete_frames(self):
        result = gmr.validate(self.write_temp(sample_file(clean=False)))
        self.assertEqual(result["frames"], 2)
        self.assertFalse(result["clean_end"])

    def test_build_index_and_seek_frame(self):
        path = self.write_temp(sample_file())
        index = gmr.build_index(path)
        self.assertEqual(len(index["frames"]), 2)
        second = gmr.read_frame_at(path, index["frames"][1]["offset"])
        self.assertEqual(second["index"], 1)
        self.assertEqual(second["entities"][0]["serial"], 7)

    def test_rejects_bad_magic(self):
        path = self.write_temp(b"NOPE" + sample_file()[4:])
        with self.assertRaises(gmr.GMRFormatError):
            list(gmr.iter_recording(path))


if __name__ == "__main__":
    unittest.main()
