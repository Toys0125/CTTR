import struct
import unittest

from PIL import Image

from content_maps import (MapProjection, _frontend_sprite, _hud_resource,
                          _name, _string, floor_triangles, make_map_image)
from p3d_convert import Chunk, ConversionError, parse_chunks


def u32(*values):
    return struct.pack("<" + "I" * len(values), *values)


def floor_fixture(mesh="fairy3_track_fixture"):
    vertices = [(0, 0, 0), (100, 0, 0), (100, 0, 200), (0, 0, 200), (0, 100, 0)]
    elements = [0, 1, 2, 0, 2, 3, 0, 1, 4, 0, 0, 0]  # floor, floor, wall, degenerate
    positions = Chunk(0x10005, u32(len(vertices)) + b"".join(struct.pack("<3f", *v) for v in vertices))
    indices = Chunk(0x1000a, u32(len(elements)) + u32(*elements))
    group = Chunk(0x10020, u32(0) + _string("floor") + u32(0, 1, len(vertices), len(elements), 0, 0, 0, 0, 0),
                  [positions, indices])
    return Chunk(0xff443350, b"", [Chunk(0x10000, _string(mesh) + u32(0, 1), [group])]).encode()


def image_template(name, width, height):
    return Chunk(0x19001, _string(name) + u32(14000, width, height, 32, 0, 1, 10),
                 [Chunk(0x19002, b"original data is replaced")])


class ContentMapsTest(unittest.TestCase):
    def test_geometry_selection_drops_walls_and_props(self):
        source = floor_fixture()
        self.assertEqual(len(floor_triangles(source, "bonus11")), 2)
        self.assertEqual(len(floor_triangles(floor_fixture("groundShape"), "bonus2_arena")), 2)
        with self.assertRaises(ConversionError):
            floor_triangles(floor_fixture("animatedProp"), "bonus11")
        with self.assertRaises(ConversionError):
            floor_triangles(source, "invented_stage")

    def test_projection_preserves_scale_and_image_comes_from_floor(self):
        image, projection = make_map_image(floor_fixture(), "bonus11")
        self.assertEqual(image.size, (135, 147))
        self.assertEqual(projection.project(0, 0), (33.75, 6))
        self.assertEqual(projection.project(100, 200), (101.25, 141))
        self.assertEqual(image.getpixel((65, 70)), (255, 255, 255, 255))
        self.assertEqual(image.getpixel((5, 70))[3], 0)
        dx = projection.project(10, 0)[0] - projection.project(0, 0)[0]
        dz = projection.project(0, 10)[1] - projection.project(0, 0)[1]
        self.assertAlmostEqual(dx, dz)

    def test_native_sprite_headers_and_tile_sizes_survive(self):
        header = struct.pack("<IIBIIII", 640, 480, 0, 135, 147, 4, 1)
        dimensions = ((128, 128), (32, 128), (128, 32), (32, 32))
        template = Chunk(0x19005, _string("adventure1.png") + header,
                         [image_template("adventure1.png", w, h) for w, h in dimensions])
        silhouette, _ = make_map_image(floor_fixture(), "bonus11")
        sprite = _frontend_sprite(template, "bonus11", silhouette)
        name, at = _name(sprite.body)
        self.assertEqual(name, "bonus11.png")
        self.assertEqual(sprite.body[at:], header)
        self.assertEqual(len(sprite.children), 4)
        for child, expected_dimensions in zip(sprite.children, dimensions):
            name, at = _name(child.body)
            fields = struct.unpack_from("<7I", child.body, at)
            self.assertEqual(name, "bonus11.png")
            self.assertEqual(fields[1:3], expected_dimensions)
            self.assertEqual(child.children[0].body[4:8], b"DDS ")

    def test_hud_resource_preserves_authored_placement(self):
        placement = struct.pack("<IIBIIII", 640, 480, 0, 0, 0, 1, 0)
        sprite = Chunk(0x19005, _string("adventure1.png") + placement,
                       [image_template("adventure1.png", 256, 256)])
        template = Chunk(0xff443350, b"", [sprite]).encode()
        silhouette, _ = make_map_image(floor_fixture(), "bonus11")
        output = parse_chunks(_hud_resource(template, "bonus11", silhouette))[0].children[0]
        name, at = _name(output.body)
        self.assertEqual(name, "bonus11.png")
        self.assertEqual(output.body[at:], placement)
        self.assertEqual(output.children[0].children[0].body[4:8], b"DDS ")

    def test_pixel_calibration_is_deterministic(self):
        projection = MapProjection(-100, -200, 0.25, 10, 20)
        self.assertEqual(projection.project(-80, -180), (15, 25))
        self.assertEqual(projection.project(-80, -140), (15, 35))


if __name__ == "__main__":
    unittest.main()
