import struct
import unittest

from content_arena import ArenaRepairError, repair_bonus2_spawns
from p3d_convert import Chunk


def script(x=0, y=15, z=0):
    return b"Unchanged prefix\n" + b"".join(
        (f"BeginObject Location CarLocation{i}\nthis.SetPosition({x + i * 0.1},{y},{z})\n"
         "this.SetQuaternion(-1,0,0,0)\nEndObject\n").encode()
        for i in range(8)) + b"Unchanged suffix\n"


def collision(slope=0, limited=False, bad_count=False, bad_bounds=False):
    vertices = [(-100, 6 - slope * 100, -100), (100, 6 + slope * 100, -100),
                (-100, 6 - slope * 100, 100), (100, 6 + slope * 100, 100)]
    bounds = (-100, min(p[1] for p in vertices), -100, 100, max(p[1] for p in vertices), 100)
    if bad_bounds:
        bounds = (-50,) + bounds[1:]
    vertex_bytes = struct.pack("<I", 5 if bad_count else 4) + b"".join(struct.pack("<3f", *p) for p in vertices)
    triangles = [(0, 1, 2, 0)] if limited else [(0, 1, 2, 0), (2, 1, 3, 0)]
    face_bytes = struct.pack("<I", len(triangles)) + b"".join(struct.pack("<4H", *p) for p in triangles)
    volume = Chunk(0x701000a, struct.pack("<3I6f", 5, 0, 0, *bounds),
                   [Chunk(0x7000003, vertex_bytes), Chunk(0x7000006, face_bytes)])
    mesh = Chunk(0x7010025, b"\x10fairy_arenaShape" + struct.pack("<I", 1),
                 [Chunk(0x7010001, bytes(12), [volume])])
    return Chunk(0xff443350, b"", [mesh]).encode()


class ArenaSpawnRepairTests(unittest.TestCase):
    def test_replaces_all_locations_and_preserves_other_objects(self):
        source, reference = script(200, 33), script()
        result = repair_bonus2_spawns(source, collision(), reference)
        self.assertEqual(result, reference)
        self.assertTrue(result.startswith(b"Unchanged prefix\n"))
        self.assertTrue(result.endswith(b"Unchanged suffix\n"))

    def test_preserves_source_line_endings(self):
        source = script(200, 33).replace(b"\n", b"\r\n")
        result = repair_bonus2_spawns(source, collision(), script())
        self.assertEqual(result, script().replace(b"\n", b"\r\n"))

    def test_malformed_collision_counts_and_bounds_fail(self):
        for flags in ({"bad_count": True}, {"bad_bounds": True}):
            with self.assertRaises(ArenaRepairError):
                repair_bonus2_spawns(script(), collision(**flags), script())

    def test_reference_footprint_outside_bounds_fails(self):
        with self.assertRaisesRegex(ArenaRepairError, "outside collision bounds"):
            repair_bonus2_spawns(script(), collision(), script(95))

    def test_ground_ray_miss_fails(self):
        with self.assertRaisesRegex(ArenaRepairError, "no ground collision"):
            repair_bonus2_spawns(script(), collision(limited=True), script(40, 15, 40))

    def test_uneven_ground_fails(self):
        with self.assertRaisesRegex(ArenaRepairError, "uneven ground"):
            repair_bonus2_spawns(script(), collision(slope=0.5), script())

    def test_unsafe_height_and_missing_locations_fail(self):
        with self.assertRaisesRegex(ArenaRepairError, "vertical clearance"):
            repair_bonus2_spawns(script(), collision(), script(y=7))
        with self.assertRaisesRegex(ArenaRepairError, "eight distinct"):
            repair_bonus2_spawns(script().replace(b"CarLocation7", b"CarLocation6"), collision(), script())


if __name__ == "__main__":
    unittest.main()
