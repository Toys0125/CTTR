"""Convert CTTR's PS2 Pure3D geometry/images into portable loader chunks.

The converter deliberately rejects unrecognised native vertex layouts.  It
does not pass PS2 DMA/VIF packets through to the Xbox renderer.
"""
from dataclasses import dataclass, field
import math
import struct


class ConversionError(ValueError):
    pass


@dataclass
class Chunk:
    kind: int
    body: bytes = b""
    children: list = field(default_factory=list)

    def encode(self):
        descendants = b"".join(child.encode() for child in self.children)
        head = 12 + len(self.body)
        return struct.pack("<III", self.kind, head, head + len(descendants)) + self.body + descendants


def parse_chunks(data):
    def parse(start, end, depth):
        if depth > 128:
            raise ConversionError("Excessive Pure3D nesting")
        result = []
        while start < end:
            if end - start < 12:
                raise ConversionError("Truncated Pure3D chunk")
            kind, head, total = struct.unpack_from("<III", data, start)
            if head < 12 or total < head or start + total > end:
                raise ConversionError("Invalid Pure3D chunk bounds")
            result.append(Chunk(kind, data[start + 12:start + head], parse(start + head, start + total, depth + 1)))
            start += total
        return result
    return parse(0, len(data), 0)


def _u32(*values):
    return struct.pack("<" + "I" * len(values), *values)


def _floats(values):
    flat = [number for vector in values for number in vector]
    if not all(math.isfinite(number) for number in flat):
        raise ConversionError("Non-finite vertex data")
    return struct.pack("<" + "f" * len(flat), *flat)


def _vif_commands(blob):
    """Yield bounded VIF commands from the Pure3D native buffer header."""
    if len(blob) < 12:
        raise ConversionError("Truncated PS2 native buffer")
    at = 12
    while at + 4 <= len(blob):
        word = struct.unpack_from("<I", blob, at)[0]
        immediate, count, command = word & 0xffff, (word >> 16) & 255, (word >> 24) & 127
        at += 4
        size = 0
        if command in (0x30, 0x31):
            size = 16
        elif command == 0x20:
            size = 4
        elif command >= 0x60:
            count = count or 256
            components, width = ((command >> 2) & 3) + 1, command & 3
            if width == 3:
                if components != 4:
                    raise ConversionError("Invalid VIF packed-5 vector")
                size = count * 2
            else:
                size = count * components * (4 >> width)
            size = (size + 3) & ~3
        elif command not in (0, 1, 2, 3, 4, 5, 6, 7, 0x10, 0x11, 0x13, 0x14, 0x15, 0x17):
            raise ConversionError(f"Unsupported VIF command {command:#x}")
        if at + size > len(blob):
            raise ConversionError("VIF payload extends beyond native buffer")
        yield command, count, immediate, blob[at:at + size]
        at += size
    if any(blob[at:]):
        raise ConversionError("Unexpected VIF trailing bytes")


def decode_ps2_vertices(blob):
    """Return one attribute dictionary per independently drawn VU strip."""
    batches, current = [], {}

    def finish():
        nonlocal current
        if current:
            if "positions" not in current:
                raise ConversionError("PS2 strip has no positions")
            count = len(current["positions"])
            if count < 3 or any(len(values) != count for values in current.values()):
                raise ConversionError("Inconsistent PS2 strip attribute counts")
            batches.append(current)
            current = {}

    for command, count, immediate, payload in _vif_commands(blob):
        # Three V4 words describe the GIF tag and local bounding sphere.
        if command == 0x6c:
            finish()
            if count != 3:
                raise ConversionError("Unrecognised PS2 VU packet header")
        elif command == 0x74:  # masked V2-32: ST
            if "uv" in current:
                raise ConversionError("Duplicate PS2 UV stream")
            # Pure3D's PS2 exporter encodes the GS ADC triangle-kick inhibit
            # bit in BOTH texture-coordinate float LSBs. These are not UV
            # rounding noise: 1.000000119 / denorm 1.4e-45 mark strip-restart
            # vertices, including in otherwise untextured primitive groups.
            pairs = list(struct.iter_unpack("<2I", payload[:count * 8]))
            if any((s ^ t) & 1 for s, t in pairs):
                raise ConversionError("PS2 texture ADC flag copies disagree")
            current["adc"] = [s & 1 for s, t in pairs]
            clean = b"".join(struct.pack("<II", s & ~1, t & ~1) for s, t in pairs)
            current["uv"] = list(struct.iter_unpack("<2f", clean))
        elif command in (0x6f, 0x6e):  # RGBA5 / RGBA8
            if "colors" in current:
                raise ConversionError("Duplicate PS2 color stream")
            if command == 0x6f:
                values = [(v & 31, (v >> 5) & 31, (v >> 10) & 31, v >> 15)
                          for (v,) in struct.iter_unpack("<H", payload[:count * 2])]
                rgba = [(min(255, r * 16), min(255, g * 16), min(255, b * 16), a * 255)
                        for r, g, b, a in values]
            else:
                rgba = [tuple(min(255, c * 2) for c in v)
                        for v in struct.iter_unpack("<4B", payload[:count * 4])]
            current["colors"] = rgba
        elif command == 0x78:  # masked V3-32: normal at4, XYZ at5
            attribute = "normals" if immediate & 0x3ff == 4 else "positions"
            if attribute in current:
                raise ConversionError(f"Duplicate PS2 {attribute} stream")
            current[attribute] = list(struct.iter_unpack("<3f", payload[:count * 12]))
        elif command == 0x7a:  # signed V3-8 normal
            current["normals"] = [tuple(max(-1.0, c / 127.0) for c in v)
                                  for v in struct.iter_unpack("<3b", payload[:count * 3])]
        elif command >= 0x60:
            raise ConversionError(f"Unsupported PS2 vertex UNPACK {command:#x}")
    finish()
    if not batches:
        raise ConversionError("Empty PS2 native geometry")
    return batches


def _convert_group(group):
    if len(group.body) < 5:
        raise ConversionError("Truncated primitive group header")
    offset = 5 + group.body[4]
    if len(group.body) != offset + 36:
        raise ConversionError("Unexpected primitive group header version")
    fields = list(struct.unpack_from("<9I", group.body, offset))
    native = [child for child in group.children if child.kind == 0x10012]
    platform = [child for child in group.children if child.kind == 0x10011]
    if not native:
        return group
    if len(native) != 1 or len(platform) != 1 or platform[0].body != b"\0":
        raise ConversionError("Expected PS2 platform-zero native primitive")
    if fields[0] != 1 or fields[3] or fields[4]:
        raise ConversionError("Only non-indexed, unskinned PS2 triangle strips are supported")
    batches = decode_ps2_vertices(native[0].body)
    count = sum(len(batch["positions"]) for batch in batches)
    if count != fields[2]:
        # VU packets carry the last two vertices into the next packet so
        # a long logical strip can continue across the 72-vertex buffer.
        overlap = all(previous["positions"][-2:] == following["positions"][:2]
                      for previous, following in zip(batches, batches[1:]))
        if not overlap or count - 2 * (len(batches) - 1) != fields[2]:
            raise ConversionError(f"Decoded {count} vertices; expected {fields[2]}")
    attributes = set(batches[0])
    if any(set(batch) != attributes for batch in batches):
        raise ConversionError("PS2 packet attribute layouts differ within a primitive")
    indices, base = [], 0
    for batch in batches:
        for i in range(2, len(batch["positions"])):
            if batch["adc"][i]:
                continue
            # Each VU packet starts its own triangle strip winding.
            indices.extend((base + i - 2 + ((i - 2) & 1), base + i - 1 - ((i - 2) & 1), base + i))
        base += len(batch["positions"])
    flatten = lambda name: [v for batch in batches for v in batch[name]]
    children = [Chunk(0x10005, _u32(count) + _floats(flatten("positions")))]
    if "normals" in attributes:
        children.append(Chunk(0x10006, _u32(count) + _floats(flatten("normals"))))
    if "uv" in attributes and fields[1] & 15:
        children.append(Chunk(0x10007, _u32(count, 0) + _floats(flatten("uv"))))
    if "colors" in attributes:
        colors = flatten("colors")
        children.append(Chunk(0x10008, _u32(count) + _u32(*(a << 24 | r << 16 | g << 8 | b for r, g, b, a in colors))))
    children.append(Chunk(0x1000a, _u32(len(indices)) + _u32(*indices)))
    # The generic indexed loader reads the source AABB/sphere into the
    # geometry object for visibility tests. Dropping these leaves zero
    # bounds even though the vertex buffer itself contains valid positions.
    children.extend(child for child in group.children if child.kind not in (0x10011, 0x10012))
    fields[0], fields[1], fields[2], fields[3] = 0, fields[1] & ~0x2000, count, len(indices)
    # Retail Xbox generic wheel meshes use [0,1,0,0] here. The second
    # boolean selects the direct PDDI buffer loader (0018F480), while zero
    # uses a retained CPU-geometry loader (0018FDE0). Both parse index lists;
    # retain the retail direct-buffer path for normal converted assets.
    fields[5:] = [0, 1, 0, 0]
    return Chunk(group.kind, group.body[:offset] + _u32(*fields), children)


def _rgb565(rgb):
    return ((rgb[0] * 31 + 127) // 255) << 11 | ((rgb[1] * 63 + 127) // 255) << 5 | ((rgb[2] * 31 + 127) // 255)


def _expand565(value):
    return ((value >> 11) * 255 // 31, ((value >> 5) & 63) * 255 // 63, (value & 31) * 255 // 31)


def rgba_to_dds_bc2(width, height, rgba):
    """Encode a standard one-level DDS DXT3 image without external tools."""
    if width < 1 or height < 1 or len(rgba) != width * height * 4:
        raise ConversionError("Invalid RGBA image dimensions")
    blocks = bytearray()
    for y in range(0, height, 4):
        for x in range(0, width, 4):
            pixels = [rgba[(min(y + yy, height - 1) * width + min(x + xx, width - 1)) * 4:(min(y + yy, height - 1) * width + min(x + xx, width - 1)) * 4 + 4]
                      for yy in range(4) for xx in range(4)]
            # A range along the block's largest color variation avoids the
            # impossible min/max-corner colors of a per-channel box fit.
            ranges = [max(p[c] for p in pixels) - min(p[c] for p in pixels) for c in range(3)]
            axis = max(range(3), key=ranges.__getitem__)
            low, high = min(pixels, key=lambda p: p[axis]), max(pixels, key=lambda p: p[axis])
            c0, c1 = _rgb565(high), _rgb565(low)
            if c0 < c1:
                c0, c1 = c1, c0
            a, b = _expand565(c0), _expand565(c1)
            palette = [a, b, tuple((2 * a[c] + b[c]) // 3 for c in range(3)), tuple((a[c] + 2 * b[c]) // 3 for c in range(3))]
            selectors, alpha = 0, 0
            for i, pixel in enumerate(pixels):
                closest = min(range(4), key=lambda k: sum((pixel[c] - palette[k][c]) ** 2 for c in range(3)))
                selectors |= closest << (2 * i)
                alpha |= ((pixel[3] + 8) // 17) << (4 * i)
            blocks += struct.pack("<QHHI", alpha, c0, c1, selectors)
    # DDS_HEADER followed by DDS_PIXELFORMAT, caps, and reserved fields.
    header = _u32(124, 0x81007, height, width, len(blocks), 0, 0) + bytes(44)
    header += _u32(32, 4) + b"DXT3" + bytes(20) + _u32(0x1000, 0, 0, 0, 0)
    return b"DDS " + header + blocks


def decode_ps2_pixels(width, height, bits, palette, pixels, has_alpha=True):
    """Undo GS indexed texture/CLUT ordering, returning conventional RGBA.

    The two layouts are distinct: PSMT8 uses 16x16 blocks and a 256-entry
    CLUT with bits 3/4 exchanged; PSMT4 uses 128x128 pages and two vertical
    samples per byte.  The latter was checked byte-exact against the PSP
    version's independently swizzled copy of mtl_038_menu.bmp.
    """
    if bits not in (4, 8) or len(palette) != (16 if bits == 4 else 256) * 4:
        raise ConversionError("Invalid indexed PS2 palette")
    if len(pixels) != (width * height * bits + 7) // 8:
        raise ConversionError("Invalid indexed PS2 image size")
    rgba = bytearray()
    for y in range(height):
        for x in range(width):
            swap = (((y + 2) >> 2) & 1) * 4
            pos_y = (((y & ~3) >> 1) + (y & 1)) & 7
            if bits == 8:
                block = (y & ~15) * width + (x & ~15) * 2
                column = pos_y * width * 2 + ((x + swap) & 7) * 4
                byte = ((y >> 1) & 1) + ((x >> 2) & 2)
                address = block + column + byte
                if address >= len(pixels):
                    raise ConversionError("PSMT8 address outside stored texture")
                color = pixels[address]
                color = (color & 0xe7) | ((color & 8) << 1) | ((color & 16) >> 1)
            else:
                page_number = (y // 128) * ((width + 127) // 128) + x // 128
                pages_vertical = (height + 127) // 128
                page_y = (page_number // pages_vertical) * 32
                page_x = (page_number % pages_vertical) * 64
                page = page_y * height * 2 + page_x * 4
                block = (((x & 127) & ~31) >> 1) * height + ((y & 127) & ~15) * 2
                column = pos_y * height * 2 + ((x + swap) & 7) * 4
                address = page + block + column + ((x >> 3) & 3)
                if address >= len(pixels):
                    raise ConversionError("PSMT4 address outside stored texture")
                color = (pixels[address] >> (((y >> 1) & 1) * 4)) & 15
            r, g, b, a = palette[color * 4:color * 4 + 4]
            rgba += bytes((r, g, b, min(255, a * 2) if has_alpha else 255))
    return bytes(rgba)


def _decode_ps2_image(image):
    offset = 1 + image.body[0]
    fields = list(struct.unpack_from("<7I", image.body, offset))
    version, width, height, depth, palettized, has_alpha, image_format = fields
    if image_format != 12:
        return image
    data_chunks = [c for c in image.children if c.kind == 0x19002]
    if len(data_chunks) != 1:
        raise ConversionError("Expected exactly one PS2 image payload")
    payload = data_chunks[0].body
    if len(payload) < 32 or struct.unpack_from("<I", payload)[0] != len(payload) - 4 or payload[4:8] != b"P3DI":
        raise ConversionError("Malformed P3DI image payload")
    fmt, stored_width, stored_height, bits, palette_bytes, data_bytes = struct.unpack_from("<6I", payload, 8)
    if (stored_width, stored_height, bits) != (width, height, depth) or bits not in (4, 8) or fmt != (13 if bits == 4 else 14):
        raise ConversionError("Unsupported PS2 P3DI image format")
    palette = payload[32:32 + palette_bytes]
    pixels = payload[32 + palette_bytes:]
    if len(palette) != (16 if bits == 4 else 256) * 4 or len(pixels) != data_bytes or data_bytes != (width * height * bits + 7) // 8:
        raise ConversionError("PS2 image palette or pixel size mismatch")
    rgba = decode_ps2_pixels(width, height, bits, palette, pixels, bool(has_alpha))
    dds = rgba_to_dds_bc2(width, height, rgba)
    fields[3], fields[4], fields[6] = 32, 0, 8
    return Chunk(image.kind, image.body[:offset] + _u32(*fields), [Chunk(0x19002, _u32(len(dds)) + dds)])


def convert_ps2_p3d(data):
    chunks = parse_chunks(data)

    def convert(chunk):
        if chunk.kind == 0x10020:
            return _convert_group(chunk)
        if chunk.kind == 0x19001:
            return _decode_ps2_image(chunk)
        native_images = [child for child in chunk.children if child.kind == 0x19001
                         and len(child.body) >= 1 + child.body[0] + 28
                         and struct.unpack_from("<I", child.body, 1 + child.body[0] + 24)[0] == 12]
        children = [convert(child) for child in chunk.children]
        body = chunk.body
        if chunk.kind == 0x19000 and native_images:
            offset = 1 + body[0]
            values = list(struct.unpack_from("<9I", body, offset))
            values[3], values[4], values[6] = 32, 8, 6
            body = body[:offset] + _u32(*values)
        return Chunk(chunk.kind, body, children)
    return b"".join(convert(chunk).encode() for chunk in chunks)


def rebuild_ps2_geometry(original_ps2, converted):
    """Refresh native PS2 groups without recompressing converted textures.

    Original portable/animated groups remain unchanged. Native groups are
    matched by file order and shader identity, then decoded again including
    their ADC flags and original visibility bounds.
    """
    def groups(chunks):
        for chunk in chunks:
            if chunk.kind == 0x10020:
                yield chunk
            yield from groups(chunk.children)

    originals = iter(groups(parse_chunks(original_ps2)))

    def rebuild(chunk):
        if chunk.kind != 0x10020:
            return Chunk(chunk.kind, chunk.body, [rebuild(c) for c in chunk.children])
        source = next(originals, None)
        if source is None or source.body[:5 + source.body[4]] != chunk.body[:5 + chunk.body[4]]:
            raise ConversionError("Source and converted primitive identities differ")
        return _convert_group(source) if any(c.kind == 0x10012 for c in source.children) else chunk

    output = b"".join(rebuild(c).encode() for c in parse_chunks(converted))
    if next(originals, None) is not None:
        raise ConversionError("Converted file lacks source primitive groups")
    return output


def expand_indexed_p3d(data):
    """Expand portable triangle-list groups into an equivalent triangle soup.

    This keeps texture bytes and metadata unchanged, and offers a controlled
    way to distinguish source topology errors from indexed-buffer upload or
    draw issues in the host runtime. Native groups and triangle strips remain
    untouched. Every emitted vertex copies all original attributes verbatim.
    """
    def expand(chunk):
        if chunk.kind != 0x10020:
            return Chunk(chunk.kind, chunk.body, [expand(c) for c in chunk.children])
        if any(c.kind == 0x10012 for c in chunk.children):
            return chunk
        offset = 5 + chunk.body[4]
        if len(chunk.body) != offset + 36:
            raise ConversionError("Unexpected portable primitive header")
        fields = list(struct.unpack_from("<9I", chunk.body, offset))
        index_chunks = [c for c in chunk.children if c.kind == 0x1000a]
        if not index_chunks or fields[0] != 0:
            return chunk
        if len(index_chunks) != 1 or fields[4]:
            raise ConversionError("Cannot expand ambiguous/skinned indexed group")
        payload = index_chunks[0].body
        index_count = struct.unpack_from("<I", payload)[0]
        if len(payload) != 4 + index_count * 4 or fields[3] != index_count or index_count % 3:
            raise ConversionError("Invalid triangle-list indices")
        indices = struct.unpack_from("<" + "I" * index_count, payload, 4)
        vertex_count = fields[2]
        if any(index >= vertex_count for index in indices):
            raise ConversionError("Triangle-list index outside vertex array")
        layout = {0x10005: (4, 12), 0x10006: (4, 12), 0x10007: (8, 8), 0x10008: (4, 4)}
        children = []
        has_positions = False
        for child in chunk.children:
            if child.kind == 0x1000a:
                continue
            if child.kind in layout:
                prefix, stride = layout[child.kind]
                if len(child.body) != prefix + vertex_count * stride or struct.unpack_from("<I", child.body)[0] != vertex_count:
                    raise ConversionError("Portable vertex attribute count mismatch")
                body = _u32(index_count) + child.body[4:prefix]
                body += b"".join(child.body[prefix + index * stride:prefix + (index + 1) * stride] for index in indices)
                children.append(Chunk(child.kind, body, child.children))
                has_positions |= child.kind == 0x10005
            else:
                children.append(child)
        if not has_positions:
            raise ConversionError("Indexed group lacks portable positions")
        fields[2], fields[3], fields[6] = index_count, 0, 0
        return Chunk(chunk.kind, chunk.body[:offset] + _u32(*fields), children)
    return b"".join(expand(chunk).encode() for chunk in parse_chunks(data))


def portable_strips(original_ps2, converted):
    """Keep the source TRISTRIP primitive for a texture-preserving probe.

    Match source/converted groups in file order and rebuild only their index
    sequences. VU packet boundaries are joined with degenerate triangles;
    an extra repeated index keeps the first real triangle of each packet at
    even winding parity. Attribute and image payloads remain byte-identical.
    """
    def groups(chunks):
        for chunk in chunks:
            if chunk.kind == 0x10020:
                yield chunk
            yield from groups(chunk.children)

    source_groups = iter(groups(parse_chunks(original_ps2)))

    def convert(chunk):
        if chunk.kind != 0x10020:
            return Chunk(chunk.kind, chunk.body, [convert(c) for c in chunk.children])
        source = next(source_groups, None)
        if source is None:
            raise ConversionError("Converted file has additional primitive groups")
        source_at, at = 5 + source.body[4], 5 + chunk.body[4]
        if source.body[:source_at] != chunk.body[:at]:
            raise ConversionError("Source/converted primitive group identity differs")
        native = next((c for c in source.children if c.kind == 0x10012), None)
        if native is None:
            return chunk
        if any(c.kind == 0x10012 for c in chunk.children):
            raise ConversionError("Expected a portable converted primitive")
        batches = decode_ps2_vertices(native.body)
        positions = next((c for c in chunk.children if c.kind == 0x10005), None)
        expected = [p for batch in batches for p in batch["positions"]]
        if positions is None or positions.body != _u32(len(expected)) + _floats(expected):
            raise ConversionError("Converted position array differs from PS2 packets")
        indices, base = [], 0
        for batch in batches:
            count = len(batch["positions"])
            for i in range(2, count):
                if batch["adc"][i]:
                    continue
                triangle = (base + i - 2 + ((i - 2) & 1),
                            base + i - 1 - ((i - 2) & 1), base + i)
                if indices:
                    # Each retained triangle starts at even strip parity.
                    odd = len(indices) & 1
                    indices.extend((indices[-1], triangle[0]))
                    if odd:
                        indices.append(triangle[0])
                indices.extend(triangle)
            base += count
        fields = list(struct.unpack_from("<9I", chunk.body, at))
        fields[0], fields[3], fields[6] = 1, len(indices), 1
        children = [c for c in chunk.children if c.kind != 0x1000a]
        children.append(Chunk(0x1000a, _u32(len(indices)) + _u32(*indices)))
        return Chunk(chunk.kind, chunk.body[:at] + _u32(*fields), children)

    result = b"".join(convert(chunk).encode() for chunk in parse_chunks(converted))
    if next(source_groups, None) is not None:
        raise ConversionError("Converted file is missing source primitive groups")
    return result
