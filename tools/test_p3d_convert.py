import struct
import unittest

from p3d_convert import (Chunk, ConversionError, convert_ps2_p3d, decode_ps2_pixels, expand_indexed_p3d,
                         decode_ps2_vertices, parse_chunks, rgba_to_dds_bc2, portable_strips, rebuild_ps2_geometry)


def words(*values):
    return struct.pack("<" + "I" * len(values), *values)


def vif(command, count, data=b"", immediate=0x8000):
    return words(command << 24 | count << 16 | immediate) + data + bytes((-len(data)) % 4)


def packet(positions, adc=None):
    count = len(positions)
    uv = b"".join(words(flag, 0x3f800000 | flag) for flag in (adc or [0] * count))
    return (vif(0x6c, 3, bytes(48))
            + vif(0x74, count, uv)
            + vif(0x6f, count, struct.pack("<" + "H" * count, *([0xffff] * count)))
            + vif(0x78, count, struct.pack("<" + "f" * (count * 3), *[c for p in positions for c in p]), immediate=0x8005))


def native_group(positions, following=(), logical_count=None):
    count = len(positions) if logical_count is None else logical_count
    body = words(0) + b"\x08shader\0\0" + words(1, 0x2021, count, 0, 0, 1, 1, 0, 0)
    blob = bytes(12) + packet(positions) + b"".join(packet(p) for p in following)
    return Chunk(0x10020, body, [Chunk(0x10011, b"\0"), Chunk(0x10012, blob)])


class GeometryTests(unittest.TestCase):
    def test_triangle_strip_winding_and_attributes(self):
        positions = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)]
        converted = parse_chunks(convert_ps2_p3d(native_group(positions).encode()))[0]
        attributes = {c.kind: c.body for c in converted.children}
        self.assertNotIn(0x10012, attributes)
        self.assertNotIn(0x10011, attributes)
        self.assertEqual(struct.unpack("<7I", attributes[0x1000a]), (6, 0, 1, 2, 2, 1, 3))
        self.assertEqual(struct.unpack("<I12f", attributes[0x10005]), (4,) + tuple(c for p in positions for c in p))
        self.assertEqual(struct.unpack("<5I", attributes[0x10008]), (4,) + (0xffffffff,) * 4)
        fields = struct.unpack_from("<9I", converted.body, 13)
        # Field6 selects the retail direct-PDDI-buffer loader; a cleared
        # flag selects the separate retained CPU-geometry path instead.
        self.assertEqual(fields, (0, 0x21, 4, 6, 0, 0, 1, 0, 0))

    def test_packet_continuation_has_no_spurious_connector_triangles(self):
        first = [(i, 0, 0) for i in range(4)]
        second = first[-2:] + [(4, 0, 0), (5, 0, 0)]
        converted = parse_chunks(convert_ps2_p3d(native_group(first, [second], 6).encode()))[0]
        indices = next(c.body for c in converted.children if c.kind == 0x1000a)
        self.assertEqual(struct.unpack("<13I", indices), (12, 0, 1, 2, 2, 1, 3, 4, 5, 6, 6, 5, 7))

    def test_malformed_native_data_is_rejected(self):
        with self.assertRaises(ConversionError):
            decode_ps2_vertices(bytes(12) + vif(0x78, 4, bytes(3)))
        with self.assertRaises(ConversionError):
            decode_ps2_vertices(bytes(12) + words(0x50000001))
        with self.assertRaises(ConversionError):
            parse_chunks(words(0xff443350, 12, 100))

    def test_mismatched_logical_count_is_rejected(self):
        group = native_group([(0, 0, 0), (1, 0, 0), (0, 1, 0)], logical_count=8)
        with self.assertRaises(ConversionError):
            convert_ps2_p3d(group.encode())

    def test_native_visibility_bounds_are_preserved(self):
        group = native_group([(0, 0, 0), (1, 0, 0), (0, 1, 0)])
        bounds = Chunk(0x10003, struct.pack("<6f", 0, 0, 0, 1, 1, 0))
        sphere = Chunk(0x10004, struct.pack("<4f", 0.5, 0.5, 0, 0.75))
        group.children.extend([bounds, sphere])
        converted = parse_chunks(convert_ps2_p3d(group.encode()))[0]
        self.assertEqual(next(c.body for c in converted.children if c.kind == 0x10003), bounds.body)
        self.assertEqual(next(c.body for c in converted.children if c.kind == 0x10004), sphere.body)

    def test_nonindexed_probe_expands_every_attribute(self):
        positions = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)]
        generic = convert_ps2_p3d(native_group(positions).encode())
        expanded = parse_chunks(expand_indexed_p3d(generic))[0]
        fields = struct.unpack_from("<9I", expanded.body, 13)
        self.assertEqual(fields[2:4], (6, 0))
        self.assertEqual(fields[6], 0)
        attrs = {c.kind: c.body for c in expanded.children}
        self.assertNotIn(0x1000a, attrs)
        actual = list(struct.iter_unpack("<3f", attrs[0x10005][4:]))
        self.assertEqual(actual, [positions[i] for i in (0, 1, 2, 2, 1, 3)])
        self.assertEqual(struct.unpack_from("<I", attrs[0x10007])[0], 6)
        self.assertEqual(struct.unpack_from("<I", attrs[0x10008])[0], 6)

    def test_source_strip_probe_preserves_attributes_and_packet_parity(self):
        for first in [[(0, 0, 0), (1, 0, 0), (0, 1, 0)],
                      [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0)]]:
            following = first[-2:] + [(2, 1, 0), (2, 2, 0)]
            source = native_group(first, [following], len(first) + 2).encode()
            generic = convert_ps2_p3d(source)
            strip = parse_chunks(portable_strips(source, generic))[0]
            fields = struct.unpack_from("<9I", strip.body, 13)
            self.assertEqual((fields[0], fields[6]), (1, 1))
            before = {c.kind: c.body for c in parse_chunks(generic)[0].children}
            after = {c.kind: c.body for c in strip.children}
            for kind in (0x10005, 0x10007, 0x10008):
                self.assertEqual(before[kind], after[kind])
            indices = list(struct.unpack("<" + "I" * ((len(after[0x1000a]) - 4) // 4), after[0x1000a][4:]))
            # Discard only degenerate index triples introduced by stitching.
            triangles = [(indices[i - 2 + ((i - 2) & 1)], indices[i - 1 - ((i - 2) & 1)], indices[i])
                         for i in range(2, len(indices))]
            triangles = [t for t in triangles if len(set(t)) == 3]
            expected = [(i - 2 + ((i - 2) & 1), i - 1 - ((i - 2) & 1), i)
                        for i in range(2, len(first))]
            base = len(first)
            expected += [(base + i - 2 + ((i - 2) & 1), base + i - 1 - ((i - 2) & 1), base + i)
                         for i in range(2, len(following))]
            self.assertEqual(triangles, expected)

    def test_adc_flags_remove_strip_connector_triangles_and_clean_uvs(self):
        positions = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (10, 10, 0), (11, 10, 0), (10, 11, 0)]
        group = native_group(positions)
        group.children[1].body = bytes(12) + packet(positions, [0, 0, 0, 1, 1, 0])
        converted = parse_chunks(convert_ps2_p3d(group.encode()))[0]
        attrs = {c.kind: c.body for c in converted.children}
        self.assertEqual(struct.unpack("<7I", attrs[0x1000a]), (6, 0, 1, 2, 4, 3, 5))
        self.assertEqual(list(struct.iter_unpack("<2f", attrs[0x10007][8:])), [(0, 1)] * 6)

    def test_geometry_refresh_preserves_texture_bytes(self):
        group = native_group([(0, 0, 0), (1, 0, 0), (0, 1, 0)])
        source = Chunk(0xff443350, b"", [Chunk(0x19002, b"unchanged DDS bytes"), group]).encode()
        original_conversion = convert_ps2_p3d(source)
        refreshed = rebuild_ps2_geometry(source, original_conversion)
        self.assertEqual(refreshed, original_conversion)


class TextureTests(unittest.TestCase):
    def test_psmt8_address_and_clut_mapping(self):
        palette = bytes(v for i in range(256) for v in (i, 0, 0, 128))
        pixels = bytearray(16 * 16)
        pixels[0], pixels[4], pixels[16] = 8, 16, 24
        rgba = decode_ps2_pixels(16, 16, 8, palette, pixels)
        self.assertEqual(rgba[0:4], bytes((16, 0, 0, 255)))
        self.assertEqual(rgba[4:8], bytes((8, 0, 0, 255)))
        self.assertEqual(rgba[16:20], bytes((24, 0, 0, 255)))

    def test_psmt4_vertical_nibbles(self):
        palette = bytes(v for i in range(16) for v in (i * 16, 0, 0, 128))
        pixels = bytearray(32 * 32 // 2)
        pixels[0], pixels[4], pixels[1], pixels[16] = 0xa1, 0xb2, 0xc3, 0xa0
        rgba = decode_ps2_pixels(32, 32, 4, palette, pixels)
        self.assertEqual(rgba[0], 16)
        self.assertEqual(rgba[4], 32)
        self.assertEqual(rgba[8 * 4], 48)
        self.assertEqual(rgba[2 * 32 * 4], 160)

    def test_dds_header_and_solid_color(self):
        dds = rgba_to_dds_bc2(4, 4, bytes((255, 0, 0, 255)) * 16)
        self.assertEqual(len(dds), 128 + 16)
        self.assertEqual(dds[:4], b"DDS ")
        self.assertEqual(dds[84:88], b"DXT3")
        self.assertEqual(dds[128:136], b"\xff" * 8)
        self.assertEqual(struct.unpack_from("<H", dds, 136)[0], 0xf800)


if __name__ == "__main__":
    unittest.main()
