import struct
import tempfile
import unittest
from pathlib import Path

from content_sources import Region, cement_key, rcf_members, write_rcf
from content_ui import bible_key, extend_language, extend_ingame, pstring, string_at
from import_extra_content import patch_archive, patch_bonus_arena_objects
from p3d_convert import Chunk


class ContentImportTests(unittest.TestCase):
    def test_ingame_track_names_preserve_other_resources(self):
        languages = []
        for language in "DEFGIS":
            body = pstring("ingame" + language) + language.encode() + struct.pack("<III", 0, 2990119, 0)
            languages.append(Chunk(0x1800e, body))
        untouched = Chunk(0x123456, b"resource bytes")
        source = Chunk(0xFF443350, children=[untouched, Chunk(0x1800d, pstring("ingame"), languages)])
        from p3d_convert import parse_chunks
        changed = parse_chunks(extend_ingame(source.encode()))[0]
        self.assertEqual(changed.children[0].encode(), untouched.encode())
        for language in changed.children[1].children:
            _, at = string_at(language.body)
            self.assertEqual(struct.unpack_from("<I", language.body, at + 1)[0], 2)
        with self.assertRaises(ValueError):
            extend_ingame(untouched.encode())

    def test_arena_grid_uses_stage_bounds_and_native_row_column_order(self):
        points = [(12.0, 0.0, -37.0), (65.0, 0.0, 42.0)]
        track = Chunk(0xFF443350, children=[Chunk(0x10005,
            struct.pack("<I", 2) + b"".join(struct.pack("<3f", *p) for p in points))]).encode()
        objects = b"BeginObject Location CarLocation0\nthis.SetPosition(-25,3,5)\nEndObject\n"
        changed = patch_bonus_arena_objects(objects, track)
        self.assertTrue(changed.startswith(objects))
        self.assertIn(b"this.Set(-60.0,80.0,7,8)", changed)
        with self.assertRaises(ValueError):
            patch_bonus_arena_objects(changed, track)
        with self.assertRaises(ValueError):
            patch_bonus_arena_objects(objects, Chunk(0x10005, struct.pack("<I", 9)).encode())
        with self.assertRaises(ValueError):
            patch_bonus_arena_objects(objects, Chunk(0x10005,
                struct.pack("<I3f", 1, float("nan"), 0, 0)).encode())

    def test_retail_filename_hash_including_punctuation(self):
        self.assertEqual(cement_key("art/animation/babyyeti_onfoot_animations.p3d"), 0x2ebcb07d)
        self.assertEqual(cement_key("\\ART\\animation\\babyyeti_onfoot_animations.p3d"), 0x2ebcb07d)

    def test_archive_roundtrip_and_replacement_keep_other_members(self):
        with tempfile.TemporaryDirectory() as directory:
            source, patched = Path(directory) / "source.rcf", Path(directory) / "patched.rcf"
            files = {"design/startup.god": b"original script", "art/thing.p3d": bytes(range(256))}
            write_rcf(source, files)
            members = rcf_members(Region(source))
            for name, value in files.items():
                self.assertEqual(members[name].read(0, members[name].size), value)
            value = b"longer patched script" * 200
            patch_archive(Region(source), patched, {"design/startup.god": value})
            members = rcf_members(Region(patched))
            self.assertEqual(members["design/startup.god"].read(0, len(value)), value)
            self.assertEqual(members["art/thing.p3d"].read(0, 256), bytes(range(256)))
            self.assertEqual(rcf_members(Region(source))["design/startup.god"].read(0, 15), b"original script")

    def test_archive_rejects_traversal_and_out_of_bounds(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises(ValueError):
                write_rcf(Path(directory) / "bad.rcf", {"../escape": b"bad"})
            source = Path(directory) / "good.rcf"
            write_rcf(source, {"safe/file": b"data"})
            with self.assertRaises(ValueError):
                Region(source).read(Region(source).size - 1, 2)
            raw = bytearray(source.read_bytes())
            struct.pack_into("<I", raw, 64, len(raw) + 1)
            source.write_bytes(raw)
            with self.assertRaises(ValueError):
                rcf_members(Region(source))

    def test_language_append_preserves_original_key_offsets(self):
        modulus = 2990119
        pool = "Original\0".encode("utf-16le")
        header = pstring("frontendE") + b"E"
        key = bible_key("adventure1", modulus)
        body = header + struct.pack("<III2I", 1, modulus, len(pool), key, 0) + pool
        changed = extend_language(body, {"bonus11": "Bonus 11", "bonus2_arena": "Bonus Arena 2"})
        at = len(header)
        count, actual_modulus, size = struct.unpack_from("<III", changed, at)
        self.assertEqual((count, actual_modulus), (3, modulus))
        hashes = struct.unpack_from("<3I", changed, at + 12)
        offsets = struct.unpack_from("<3I", changed, at + 24)
        data = changed[at + 36:]
        self.assertEqual(len(data), size)
        self.assertEqual(offsets[hashes.index(key)], 0)
        self.assertTrue(data.startswith(pool))
        self.assertEqual(bible_key("bonus1_arena", modulus), 0x18c66c)
        with self.assertRaises(ValueError):
            extend_language(changed, {"bonus11": "Duplicate"})


if __name__ == "__main__":
    unittest.main()
