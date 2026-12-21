"""ship_shapes.py (G813, docs/NETWORKING.md "Same shapes everywhere"): the shapes number is the engine's for the same
file, whatever the order of its records, and --models keeps only fits of the game's own model files."""
import pathlib
import shutil
import struct
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ship_shapes  # noqa: E402


def record(key, centre, rot=(0.0, 0.0, 0.0, 1.0), half=(0.5, 0.5, 0.5)):
    """One fit record with one box part (FitCache's layout; rot is x, y, z, w as glm keeps it)."""
    k = key.encode("utf-8")
    out = struct.pack("<I", len(k)) + k + struct.pack("<3f", 0.95, 0.01, 1.0) + struct.pack("<I", 1)
    out += struct.pack("<3f", *centre) + struct.pack("<4f", *rot) + struct.pack("<3f", *half) + struct.pack("<3f", 0.0, 0.0, 0.0)
    corners = [(x, y, z) for x in (-0.5, 0.5) for y in (-0.5, 0.5) for z in (-0.5, 0.5)]
    out += struct.pack("<I", len(corners)) + b"".join(struct.pack("<3f", *c) for c in corners)
    out += struct.pack("<I", 0)
    return out


class ShipShapes(unittest.TestCase):
    def setUp(self):
        self.dir = pathlib.Path(tempfile.mkdtemp(prefix="khy-ship-shapes-"))
        self.addCleanup(shutil.rmtree, self.dir, True)

    def write(self, name, *records):
        path = self.dir / name
        path.write_bytes(ship_shapes.MAGIC + b"".join(records))
        return path

    def test_the_number_is_the_engines_and_the_order_does_not_change_it(self):
        a = record("crate.obj|4|0000000000000001|v2 g32 p4 c0.9500 m0.0200", (0.0, 0.5, 0.0))
        b = record("post.obj|4|0000000000000002|v2 g32 p4 c0.9500 m0.0200", (1.0, 1.25, -0.5), rot=(0.0, 0.0, 0.0, -1.0))
        ab = ship_shapes.read_records(self.write("ab.bin", a, b))
        ba = ship_shapes.read_records(self.write("ba.bin", b, a))
        # 0xef229ec9: khy::shapefit::shapesNumber of this same file in the engine (cloud machine, 21 Dec).
        self.assertEqual(ship_shapes.shapes_number(ab), 0xEF229EC9)
        self.assertEqual(ship_shapes.shapes_number(ba), 0xEF229EC9)
        moved = ship_shapes.read_records(self.write("moved.bin", a, record(
            "post.obj|4|0000000000000002|v2 g32 p4 c0.9500 m0.0200", (1.001, 1.25, -0.5), rot=(0.0, 0.0, 0.0, -1.0))))
        self.assertNotEqual(ship_shapes.shapes_number(moved), 0xEF229EC9)
        self.assertEqual(ship_shapes.shapes_number({}), 0)

    def test_only_the_games_own_models_ship_and_a_torn_last_record_is_left_out(self):
        models = self.dir / "art"
        models.mkdir()
        (models / "crate.obj").write_bytes(b"v 0 0 0\n")
        head = ship_shapes.model_key_head(models / "crate.obj")
        mine = record(head + "v2 g32 p4 c0.9500 m0.0200", (0.0, 0.5, 0.0))
        other = record("barrel.obj|9|00000000000000ff|v2 g32 p4 c0.9500 m0.0200", (0.0, 0.5, 0.0))
        cache = self.write("cache.bin", other, mine, mine[:20])
        out = self.dir / "game" / "shapes" / "shape-fits.bin"
        self.assertEqual(ship_shapes.main(["--cache", str(cache), "--models", str(models), "--out", str(out)]), 0)
        shipped = ship_shapes.read_records(out)
        self.assertEqual(list(shipped), [head + "v2 g32 p4 c0.9500 m0.0200"])
        (self.dir / "not.bin").write_bytes(b"not a fit file")
        self.assertIsNone(ship_shapes.read_records(self.dir / "not.bin"))


if __name__ == "__main__":
    unittest.main()
