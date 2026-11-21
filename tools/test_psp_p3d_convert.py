import itertools
import struct
import unittest

from p3d_convert import Chunk, ConversionError, parse_chunks
from psp_p3d_convert import convert_psp_p3d, decode_psp_image, decode_psp_vertices, unswizzle_psp


def u32(*values):
    return struct.pack("<" + "I" * len(values), *values)


def string(value):
    raw = value.encode("ascii") + b"\0"
    padded = (len(raw) + 3) & ~3
    return bytes((padded,)) + raw.ljust(padded, b"\0")


def native(positions, primitive=3, normals=False):
    count = len(positions)
    body = bytearray(208 + count * 20)
    struct.pack_into("<3I", body, 0, 0x40001, len(body) - 12, len(body) - 12)
    struct.pack_into("<7I", body, 12, primitive, 0x1a2 if normals else 0x19e,
                     count // 3 if primitive == 3 else count - 2, count, 0, 0, 20)
    struct.pack_into("<5I", body, 40, 0, 0, 0 if normals else 4, 4 if normals else 0, 8)
    corners = list(itertools.product((0.0, 1.0), repeat=3))
    for i, corner in enumerate(corners):
        struct.pack_into("<3f", body, 104 + i * 12, *corner)
    struct.pack_into("<II", body, 200, 196, 0)
    for i, position in enumerate(positions):
        at = 208 + i * 20
        struct.pack_into("<2H", body, at, 32768 if i == 1 else 0, 32768 if i == 2 else 0)
        if normals:
            struct.pack_into("<3b", body, at + 4, -127, 0, 127)
        else:
            body[at + 4:at + 8] = bytes((255, 32, 8, 255))
        struct.pack_into("<3f", body, at + 8, *position)
    return bytes(body)


def group(positions, primitive=3, normals=False):
    body = u32(0) + string("shader") + u32(primitive - 3, 0x2021, len(positions), 0, 0, 1, 1, 0, 0)
    return Chunk(0x10020, body, [Chunk(0x10011, b"\0"), Chunk(0x10012, native(positions, primitive, normals))])


class PSPConversionTest(unittest.TestCase):
    def test_triangle_attributes_and_color_order(self):
        positions = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0)]
        converted = parse_chunks(convert_psp_p3d(group(positions).encode()))[0]
        fields = struct.unpack_from("<9I", converted.body, 5 + converted.body[4])
        self.assertEqual(fields[6], 1)
        children = {child.kind: child.body for child in converted.children}
        self.assertNotIn(0x10012, children)
        self.assertNotIn(0x10011, children)
        self.assertEqual(list(struct.iter_unpack("<3f", children[0x10005][4:])), positions)
        self.assertEqual(list(struct.iter_unpack("<2f", children[0x10007][8:])), [(0, 0), (1, 0), (0, 1)])
        self.assertEqual(struct.unpack_from("<I", children[0x10008], 4)[0], 0xffff2008)
        self.assertEqual(struct.unpack("<4I", children[0x1000a]), (3, 0, 1, 2))

    def test_strip_winding_and_signed_normals(self):
        positions = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (0, 1, 1)]
        converted = parse_chunks(convert_psp_p3d(group(positions, 4, True).encode()))[0]
        fields = struct.unpack_from("<9I", converted.body, 5 + converted.body[4])
        self.assertEqual(fields[6], 1)
        children = {child.kind: child.body for child in converted.children}
        self.assertEqual(struct.unpack("<10I", children[0x1000a]), (9, 0, 1, 2, 2, 1, 3, 2, 3, 4))
        self.assertEqual(list(struct.iter_unpack("<3f", children[0x10006][4:])), [(-1, 0, 1)] * 5)

    def test_bad_native_buffers_fail(self):
        original = native([(0, 0, 0), (1, 0, 0), (0, 1, 0)])
        for offset, value in [(0, 0xdeadbeef), (16, 0), (24, 300), (36, 16), (200, 0), (216, 0x7fc00000), (216, 0x40000000)]:
            body = bytearray(original)
            struct.pack_into("<I", body, offset, value)
            with self.subTest(offset=offset, value=value), self.assertRaises(ConversionError):
                decode_psp_vertices(body)
        with self.assertRaises(ConversionError):
            decode_psp_vertices(original[:-1])

    def test_swizzled_clut_image_pixel_identity(self):
        width, height = 64, 16
        row_bytes = width // 2
        expected = [(x // 3 + y * 5) & 15 for y in range(height) for x in range(width)]
        linear = bytes(expected[i] | expected[i + 1] << 4 for i in range(0, len(expected), 2))
        swizzled = bytearray(len(linear))
        for y in range(height):
            for x in range(row_bytes):
                at = ((y // 8) * (row_bytes // 16) + x // 16) * 128 + y % 8 * 16 + x % 16
                swizzled[at] = linear[y * row_bytes + x]
        self.assertEqual(unswizzle_psp(swizzled, row_bytes, height), linear)
        palette = b"".join(bytes((i * 16, 255 - i * 16, i * 8, i * 17)) for i in range(16))
        payload = b"P3DI" + u32(0, width, height, 4, 64, len(swizzled)) + palette + swizzled
        image = Chunk(0x19001, string("fixture") + u32(0, width, height, 4, 1, 1, 25),
                      [Chunk(0x19002, u32(len(payload)) + payload)])
        w, h, rgba = decode_psp_image(image)
        self.assertEqual((w, h), (width, height))
        self.assertEqual(rgba, b"".join(palette[i * 4:i * 4 + 4] for i in expected))
        converted = parse_chunks(convert_psp_p3d(image.encode()))[0]
        self.assertEqual(converted.children[0].body[4:8], b"DDS ")

    def test_generic_chunks_survive(self):
        original = Chunk(0xff443350, b"", [Chunk(0x10003, bytes(range(24)))]).encode()
        self.assertEqual(convert_psp_p3d(original), original)

    def test_primitive_culling_bounds_and_metadata_survive(self):
        source = group([(0, 0, 0), (1, 0, 0), (0, 1, 0)])
        metadata = [Chunk(0x10003, struct.pack("<6f", 0, 0, 0, 1, 1, 0)),
                    Chunk(0x10004, struct.pack("<4f", 0.5, 0.5, 0, 1)),
                    Chunk(0x122000, u32(0, 1))]
        source.children.extend(metadata)
        converted = parse_chunks(convert_psp_p3d(source.encode()))[0]
        children = {child.kind: child for child in converted.children}
        for child in metadata:
            self.assertEqual(children[child.kind].encode(), child.encode())
        self.assertNotIn(0x10011, children)
        self.assertNotIn(0x10012, children)


if __name__ == "__main__":
    unittest.main()
