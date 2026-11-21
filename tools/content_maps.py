"""Build bonus map resources from the imported stage's actual floor meshes."""
from dataclasses import dataclass
import math
import struct

from PIL import Image, ImageDraw

from p3d_convert import Chunk, ConversionError, parse_chunks, rgba_to_dds_bc2


WORLD_START_LINE = (-189.5, -188.20, -189.5, -230.08)


def _read(member):
    return member if isinstance(member, bytes) else member.read(0, member.size)


def _string(value):
    raw = value.encode("ascii") + b"\0"
    padded = (len(raw) + 3) & ~3
    return bytes((padded,)) + raw.ljust(padded, b"\0")


def _name(body, at=0):
    if len(body) <= at or at + 1 + body[at] > len(body):
        raise ConversionError("Truncated Pure3D resource name")
    end = at + 1 + body[at]
    return body[at + 1:end].rstrip(b"\0").decode("ascii"), end


def _all(chunks, kind):
    for chunk in chunks:
        if chunk.kind == kind:
            yield chunk
        yield from _all(chunk.children, kind)


@dataclass(frozen=True)
class MapProjection:
    min_x: float
    min_z: float
    scale: float
    left: float
    top: float

    def project(self, x, z):
        return self.left + (x - self.min_x) * self.scale, self.top + (z - self.min_z) * self.scale


def floor_triangles(data, level):
    """Select authored track/ground surfaces and reject steep walls/degenerates.

    Bonus 11's dedicated track meshes include the castle, forest, mountain,
    dungeon and dragon sections. Dirt-road groups also occur in combined
    scenery meshes. Bonus Arena 2 has one explicitly named ground mesh.
    Props, skyboxes and local-space animated models are never projected.
    """
    if level not in ("bonus11", "bonus2_arena"):
        raise ConversionError("No verified floor-mesh selection for this stage")
    triangles = []

    def walk(chunks, mesh=""):
        for chunk in chunks:
            local_mesh = _name(chunk.body)[0] if chunk.kind == 0x10000 else mesh
            if chunk.kind == 0x10020:
                shader = _name(chunk.body, 4)[0]
                selected = ((mesh.startswith("fairy3_track") or shader == "drt_014_m")
                            if level == "bonus11" else mesh == "groundShape")
                if selected:
                    group = chunk
                    if any(child.kind == 0x10012 for child in group.children):
                        # Only geometry is required; do not re-encode textures.
                        from p3d_convert import _convert_group
                        group = _convert_group(group)
                    positions = [c for c in group.children if c.kind == 0x10005]
                    indices = [c for c in group.children if c.kind == 0x1000a]
                    if len(positions) != 1 or len(indices) != 1:
                        raise ConversionError("Map source lacks explicit vertex/index streams")
                    vertex_data, index_data = positions[0].body, indices[0].body
                    count = struct.unpack_from("<I", vertex_data)[0]
                    index_count = struct.unpack_from("<I", index_data)[0]
                    if len(vertex_data) != 4 + count * 12 or len(index_data) != 4 + index_count * 4 or index_count % 3:
                        raise ConversionError("Invalid map geometry stream lengths")
                    vertices = list(struct.iter_unpack("<3f", vertex_data[4:]))
                    elements = struct.unpack_from(f"<{index_count}I", index_data, 4)
                    if any(i >= count for i in elements) or not all(math.isfinite(v) for p in vertices for v in p):
                        raise ConversionError("Invalid map geometry vertex/index value")
                    for at in range(0, index_count, 3):
                        a, b, c = (vertices[i] for i in elements[at:at + 3])
                        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
                        cross = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
                        length = math.sqrt(sum(n * n for n in cross))
                        if length > 0.00001 and abs(cross[1]) / length >= 0.65:
                            triangles.append((a, b, c))
            walk(chunk.children, local_mesh)

    walk(parse_chunks(data))
    if not triangles:
        raise ConversionError("No authored floor geometry found for bonus map")
    return triangles


def make_map_image(data, level, width=135, height=147, margin=6):
    """Rasterize the floor footprint with an equal X/Z scale and transparent background."""
    if width <= margin * 2 or height <= margin * 2 or margin < 0:
        raise ConversionError("Invalid map canvas")
    triangles = floor_triangles(data, level)
    vertices = [p for triangle in triangles for p in triangle]
    min_x, max_x = min(p[0] for p in vertices), max(p[0] for p in vertices)
    min_z, max_z = min(p[2] for p in vertices), max(p[2] for p in vertices)
    if max_x <= min_x or max_z <= min_z:
        raise ConversionError("Map floor has no X/Z extent")
    scale = min((width - 2 * margin) / (max_x - min_x), (height - 2 * margin) / (max_z - min_z))
    projection = MapProjection(min_x, min_z, scale,
                               (width - (max_x - min_x) * scale) / 2,
                               (height - (max_z - min_z) * scale) / 2)
    supersample = 4
    mask = Image.new("L", (width * supersample, height * supersample))
    draw = ImageDraw.Draw(mask)
    for triangle in triangles:
        draw.polygon([tuple(v * supersample for v in projection.project(p[0], p[2])) for p in triangle], fill=255)
    mask = mask.resize((width, height), Image.Resampling.LANCZOS)
    rgba = Image.new("RGBA", (width, height), (255, 255, 255, 0))
    rgba.putalpha(mask)
    return rgba, projection


def _image(template, name, rgba):
    _, at = _name(template.body)
    fields = list(struct.unpack_from("<7I", template.body, at))
    fields[1:7] = [rgba.width, rgba.height, 32, 0, 1, 8]
    dds = rgba_to_dds_bc2(rgba.width, rgba.height, rgba.tobytes())
    return Chunk(0x19001, _string(name) + struct.pack("<7I", *fields),
                 [Chunk(0x19002, struct.pack("<I", len(dds)) + dds)])


def _hud_resource(template, level, rgba):
    roots = parse_chunks(template)
    sprites = list(_all(roots, 0x19005))
    if len(sprites) != 1 or len(sprites[0].children) != 1:
        raise ConversionError("Unexpected native HUD map resource layout")
    sprite = sprites[0]
    _, at = _name(sprite.body)
    canvas = Image.new("RGBA", (256, 256), (255, 255, 255, 0))
    canvas.paste(rgba, (0, 0))
    name = level + ".png"
    sprite.body = _string(name) + sprite.body[at:]
    sprite.children = [_image(sprite.children[0], name, canvas)]
    return b"".join(root.encode() for root in roots)


def _frontend_sprite(template, level, rgba):
    _, at = _name(template.body)
    width, height, flag, logical_w, logical_h, image_count, blit = struct.unpack_from("<IIBIIII", template.body, at)
    if (logical_w, logical_h, image_count) != (135, 147, 4) or len(template.children) != 4:
        raise ConversionError("Unexpected native frontend map tile layout")
    # Original sprites tile row-major in 128px blocks, with 32px edge tiles.
    tiles = []
    for child, (x, y) in zip(template.children, ((0, 0), (128, 0), (0, 128), (128, 128))):
        _, image_at = _name(child.body)
        _, tile_w, tile_h, *_ = struct.unpack_from("<7I", child.body, image_at)
        tile = Image.new("RGBA", (tile_w, tile_h), (255, 255, 255, 0))
        tile.paste(rgba.crop((x, y, min(x + tile_w, rgba.width), min(y + tile_h, rgba.height))), (0, 0))
        tiles.append(_image(child, level + ".png", tile))
    return Chunk(0x19005, _string(level + ".png") + template.body[at:], tiles)


def build_bonus_maps(ps2_index, xbox_index, converted_tracks=None):
    """Return HUD resource files, native frontend sprites and HUD calibration.

    Indexes map disc member names to Region objects (or bytes in tests).
    Optional converted_tracks avoids decoding already converted geometry.
    """
    converted_tracks = converted_tracks or {}
    hud_template = _read(xbox_index["art/frontend/resources/maps/adventure1.p3d"])
    frontend = parse_chunks(_read(xbox_index["art/frontend/frontend.p3d"]))
    templates = [c for c in _all(frontend, 0x19005) if _name(c.body)[0] == "adventure1.png"]
    if len(templates) != 1:
        raise ConversionError("Native adventure map thumbnail template is missing")
    maps, sprites, points = {}, [], None
    for level in ("bonus11", "bonus2_arena"):
        data = converted_tracks.get(level)
        if data is None:
            data = _read(ps2_index[f"art/levels/{level}/track_english.p3d"])
        rgba, projection = make_map_image(data, level)
        sprites.append(_frontend_sprite(templates[0], level, rgba))
        if level == "bonus11":
            maps[f"art/frontend/resources/maps/{level}.p3d"] = _hud_resource(hud_template, level, rgba)
            first = projection.project(*WORLD_START_LINE[:2])
            second = projection.project(*WORLD_START_LINE[2:])
            points = (*first, *second)
            if not all(0 <= x < rgba.width and 0 <= y < rgba.height for x, y in (first, second)):
                raise ConversionError("Bonus start line lies outside the generated map")
    return maps, sprites, points
