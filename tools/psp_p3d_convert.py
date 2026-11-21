"""Convert CTTR PSP GE vertices and swizzled P3DI images to portable P3D.

The input is the asset data supplied by the user's PSP disc. No PSP code is
executed. Unknown native layouts fail instead of producing partial geometry.
"""
import math
import struct

from p3d_convert import Chunk, ConversionError, parse_chunks, rgba_to_dds_bc2


def _u32(*values):
    return struct.pack("<" + "I" * len(values), *values)


def _floats(vectors):
    values = [v for vector in vectors for v in vector]
    if not all(math.isfinite(v) for v in values):
        raise ConversionError("Non-finite PSP vertex attribute")
    return struct.pack("<" + "f" * len(values), *values)


def decode_psp_vertices(blob):
    """Decode the observed PSP GE T16/C8888/Vfloat and T16/N8/Vfloat layouts."""
    if len(blob) < 208:
        raise ConversionError("Truncated PSP native primitive")
    version, allocated, used = struct.unpack_from("<3I", blob)
    primitive, vtype, triangles, count, indices, matrices, stride = struct.unpack_from("<7I", blob, 12)
    weight_at, uv_at, color_at, normal_at, position_at = struct.unpack_from("<5I", blob, 40)
    vertices_at, indices_at = struct.unpack_from("<2I", blob, 200)
    if version != 0x40001 or allocated != used or used + 12 != len(blob):
        raise ConversionError("Unrecognised PSP native buffer header")
    if primitive not in (3, 4) or indices or matrices or indices_at:
        raise ConversionError("Only unindexed, unskinned PSP triangle primitives are supported")
    expected_triangles = count // 3 if primitive == 3 else max(0, count - 2)
    if count < 3 or triangles != expected_triangles or (primitive == 3 and count % 3):
        raise ConversionError("Inconsistent PSP triangle count")
    if vtype not in (0x19e, 0x1a2) or stride != 20 or weight_at or uv_at or position_at != 8:
        raise ConversionError(f"Unsupported PSP vertex layout {vtype:#x}/{stride}")
    if (color_at, normal_at) != ((4, 0) if vtype == 0x19e else (0, 4)):
        raise ConversionError("Unexpected PSP attribute offsets")
    start = vertices_at + 12
    if start != 208 or start + count * stride != len(blob):
        raise ConversionError("PSP vertex buffer bounds mismatch")
    attributes = {"positions": [], "uv": []}
    attributes["colors" if vtype == 0x19e else "normals"] = []
    for i in range(count):
        at = start + i * stride
        attributes["uv"].append(tuple(v / 32768.0 for v in struct.unpack_from("<2H", blob, at)))
        attributes["positions"].append(struct.unpack_from("<3f", blob, at + position_at))
        if vtype == 0x19e:
            # GE COLOR_8888 is little-endian ABGR, i.e. RGBA bytes.
            attributes["colors"].append(tuple(blob[at + 4:at + 8]))
        else:
            attributes["normals"].append(tuple(max(-1.0, v / 127.0)
                                               for v in struct.unpack_from("<3b", blob, at + 4)))
    corners = list(struct.iter_unpack("<3f", blob[104:200]))
    for axis in range(3):
        lo, hi = min(v[axis] for v in corners), max(v[axis] for v in corners)
        tolerance = max(0.01, abs(hi - lo) * 0.00001)
        if not math.isfinite(lo + hi) or any(not lo - tolerance <= v[axis] <= hi + tolerance
                                             for v in attributes["positions"]):
            raise ConversionError("Decoded PSP position outside native bounds")
    return primitive, attributes


def _convert_group(group):
    if len(group.body) < 5:
        raise ConversionError("Truncated PSP primitive group header")
    at = 5 + group.body[4]
    if len(group.body) != at + 36:
        raise ConversionError("Unexpected PSP primitive group header")
    fields = list(struct.unpack_from("<9I", group.body, at))
    native = [child for child in group.children if child.kind == 0x10012]
    if not native:
        return group
    platform = [child for child in group.children if child.kind == 0x10011]
    if len(native) != 1 or len(platform) != 1 or platform[0].body != b"\0":
        raise ConversionError("Expected one PSP platform-zero native primitive")
    primitive, attributes = decode_psp_vertices(native[0].body)
    count = len(attributes["positions"])
    if fields[0] != primitive - 3 or fields[2] != count or fields[3] or fields[4]:
        raise ConversionError("PSP group and native primitive declarations disagree")
    if primitive == 3:
        indices = list(range(count))
    else:
        indices = [v for i in range(2, count)
                   for v in (i - 2 + ((i - 2) & 1), i - 1 - ((i - 2) & 1), i)]
    children = [Chunk(0x10005, _u32(count) + _floats(attributes["positions"])),
                Chunk(0x10007, _u32(count, 0) + _floats(attributes["uv"]))]
    if "colors" in attributes:
        colors = [a << 24 | r << 16 | g << 8 | b for r, g, b, a in attributes["colors"]]
        children.append(Chunk(0x10008, _u32(count) + _u32(*colors)))
    else:
        children.append(Chunk(0x10006, _u32(count) + _floats(attributes["normals"])))
    children.append(Chunk(0x1000a, _u32(len(indices)) + _u32(*indices)))
    # Bounds and other generic metadata are consumed by the native culling
    # path. Replace only platform buffers and attribute streams.
    replaced = {0x10005, 0x10006, 0x10007, 0x10008, 0x10009, 0x1000a,
                0x1000b, 0x1000c, 0x10011, 0x10012}
    children.extend(child for child in group.children if child.kind not in replaced)
    fields[0], fields[1], fields[3] = 0, fields[1] & ~0x2000, len(indices)
    # The native generic loader selects its indexed path with field 6.
    # Leaving it zero makes it ignore 1000A and connect strip vertices as
    # unrelated triangle-list triples.
    fields[5:] = [0, 1, 0, 0]
    return Chunk(group.kind, group.body[:at] + _u32(*fields), children)


def unswizzle_psp(pixels, row_bytes, height):
    """Reverse the GE's 16-byte by 8-row texture memory tiles."""
    if row_bytes < 16 or row_bytes % 16 or height % 8 or len(pixels) != row_bytes * height:
        raise ConversionError("Unsupported PSP swizzled image dimensions")
    result = bytearray(len(pixels))
    blocks_wide = row_bytes // 16
    for y in range(height):
        for x in range(row_bytes):
            source = ((y // 8) * blocks_wide + x // 16) * 128 + (y % 8) * 16 + x % 16
            result[y * row_bytes + x] = pixels[source]
    return bytes(result)


def decode_psp_image(image):
    """Return width, height, RGBA for a PSP 4-bit CLUT P3DI image."""
    if not image.body:
        raise ConversionError("Empty PSP image header")
    at = 1 + image.body[0]
    if len(image.body) != at + 28:
        raise ConversionError("Unexpected PSP image header")
    version, width, height, depth, palettized, has_alpha, image_format = struct.unpack_from("<7I", image.body, at)
    data = [c for c in image.children if c.kind == 0x19002]
    if image_format != 25 or depth != 4 or palettized != 1 or len(data) != 1:
        raise ConversionError("Unsupported PSP image declaration")
    body = data[0].body
    if len(body) < 32 or body[4:8] != b"P3DI" or struct.unpack_from("<I", body)[0] != len(body) - 4:
        raise ConversionError("Malformed PSP P3DI payload")
    fmt, w, h, bits, palette_bytes, pixel_bytes = struct.unpack_from("<6I", body, 8)
    if fmt or (w, h, bits) != (width, height, depth) or palette_bytes != 64 or pixel_bytes != width * height // 2:
        raise ConversionError("PSP P3DI sizes disagree with image header")
    if width < 1 or height < 1 or width * height > 16777216 or len(body) != 32 + palette_bytes + pixel_bytes:
        raise ConversionError("Invalid PSP image dimensions or data length")
    palette = body[32:96]
    pixels = unswizzle_psp(body[96:], width // 2, height)
    rgba = bytearray()
    for i in range(width * height):
        index = (pixels[i // 2] >> (4 * (i & 1))) & 15
        r, g, b, a = palette[index * 4:index * 4 + 4]
        rgba.extend((r, g, b, a if has_alpha else 255))
    return width, height, bytes(rgba)


def _convert_image(image):
    width, height, rgba = decode_psp_image(image)
    at = 1 + image.body[0]
    fields = list(struct.unpack_from("<7I", image.body, at))
    fields[3], fields[4], fields[6] = 32, 0, 8
    dds = rgba_to_dds_bc2(width, height, rgba)
    return Chunk(image.kind, image.body[:at] + _u32(*fields), [Chunk(0x19002, _u32(len(dds)) + dds)])


def convert_psp_p3d(data):
    """Return a complete platform-neutral Pure3D stream, rejecting unknown GE data."""
    def convert(chunk):
        if chunk.kind == 0x10020:
            return _convert_group(chunk)
        if chunk.kind == 0x19001:
            return _convert_image(chunk)
        children = [convert(child) for child in chunk.children]
        body = chunk.body
        if chunk.kind == 0x19000 and any(child.kind == 0x19001 for child in children):
            at = 1 + body[0]
            if len(body) != at + 36:
                raise ConversionError("Unexpected PSP texture header")
            fields = list(struct.unpack_from("<9I", body, at))
            fields[3], fields[4], fields[6] = 32, 8, 6
            body = body[:at] + _u32(*fields)
        return Chunk(chunk.kind, body, children)

    return b"".join(convert(chunk).encode() for chunk in parse_chunks(data))
