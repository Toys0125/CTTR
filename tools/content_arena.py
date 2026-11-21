"""Validate and repair the unused Bonus2 arena's stale native spawn locations."""
import math
import re
import struct

from p3d_convert import parse_chunks


class ArenaRepairError(ValueError):
    pass


_LOCATION = re.compile(
    rb"^BeginObject[ \t]+Location[ \t]+CarLocation([0-9]+)[ \t]*\r?\n"
    rb"(.*?)^EndObject[ \t]*(?=\r?$)", re.MULTILINE | re.DOTALL)
_NUMBER = rb"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?"
_POSITION = re.compile(rb"this\.SetPosition\(\s*(" + _NUMBER + rb")\s*,\s*(" + _NUMBER + rb")\s*,\s*(" + _NUMBER + rb")\s*\)\s*;?")
_QUATERNION = re.compile(rb"this\.SetQuaternion\(\s*(" + _NUMBER + rb")\s*,\s*(" + _NUMBER + rb")\s*,\s*(" + _NUMBER + rb")\s*,\s*(" + _NUMBER + rb")\s*\)\s*;?")
_FOOTPRINT = [(x, z) for x in range(-8, 9, 2) for z in range(-8, 9, 2) if x * x + z * z <= 64]


def _locations(data):
    if not isinstance(data, bytes):
        raise ArenaRepairError("Arena object scripts must be bytes")
    locations = {}
    for match in _LOCATION.finditer(data):
        index = int(match[1])
        body = match[2]
        position, quaternion = _POSITION.findall(body), _QUATERNION.findall(body)
        if index not in range(8) or index in locations or len(position) != 1 or len(quaternion) != 1:
            raise ArenaRepairError("Expected exactly eight distinct CarLocation0..7 blocks")
        remainder = _POSITION.sub(b"", _QUATERNION.sub(b"", body))
        if remainder.strip():
            raise ArenaRepairError("Unsupported commands in arena car location")
        position = tuple(float(v) for v in position[0])
        quaternion = tuple(float(v) for v in quaternion[0])
        if not all(math.isfinite(v) for v in position + quaternion):
            raise ArenaRepairError("Non-finite arena spawn transform")
        if not 0.98 <= sum(v * v for v in quaternion) <= 1.02 or abs(quaternion[1]) > 0.001 or abs(quaternion[3]) > 0.001:
            raise ArenaRepairError("Arena spawn must have an upright unit quaternion")
        locations[index] = (match, position)
    if set(locations) != set(range(8)):
        raise ArenaRepairError("Expected exactly eight distinct CarLocation0..7 blocks")
    return locations


def _collision(track):
    def objects(chunks):
        for chunk in chunks:
            if chunk.kind == 0x7010025:
                yield chunk
            else:
                yield from objects(chunk.children)

    meshes = list(objects(parse_chunks(track)))
    if len(meshes) != 1:
        raise ArenaRepairError("Bonus2 repair requires one native collision object")
    mesh = meshes[0]
    if not mesh.body or len(mesh.body) != 1 + mesh.body[0] + 4:
        raise ArenaRepairError("Malformed native collision object")
    name = mesh.body[1:1 + mesh.body[0]].rstrip(b"\0")
    if name != b"fairy_arenaShape" or struct.unpack_from("<I", mesh.body, 1 + mesh.body[0])[0] != 1:
        raise ArenaRepairError("Unsupported Bonus2 collision identity")
    if len(mesh.children) != 1 or mesh.children[0].kind != 0x7010001 or mesh.children[0].body != bytes(12):
        raise ArenaRepairError("Unsupported transformed native collision object")
    node = mesh.children[0]
    if len(node.children) != 1 or node.children[0].kind != 0x701000a:
        raise ArenaRepairError("Unsupported native collision volume")
    volume = node.children[0]
    if len(volume.body) != 36 or struct.unpack_from("<3I", volume.body) != (5, 0, 0):
        raise ArenaRepairError("Expected an untransformed native triangle collision volume")
    bounds = struct.unpack_from("<6f", volume.body, 12)
    if not all(math.isfinite(v) for v in bounds) or any(bounds[i] > bounds[i + 3] for i in range(3)):
        raise ArenaRepairError("Invalid native collision bounds")
    children = {}
    for child in volume.children:
        if child.kind not in (0x7000003, 0x7000006, 0x7000008) or child.kind in children:
            raise ArenaRepairError("Unsupported native collision payload")
        children[child.kind] = child.body
    vertices_body, faces_body = children.get(0x7000003, b""), children.get(0x7000006, b"")
    if len(vertices_body) < 4 or len(faces_body) < 4:
        raise ArenaRepairError("Missing native collision vertices or triangles")
    vertex_count, face_count = struct.unpack_from("<I", vertices_body)[0], struct.unpack_from("<I", faces_body)[0]
    if vertex_count < 3 or face_count < 1 or len(vertices_body) != 4 + vertex_count * 12 or len(faces_body) != 4 + face_count * 8:
        raise ArenaRepairError("Malformed native collision array counts")
    vertices = list(struct.iter_unpack("<3f", vertices_body[4:]))
    if any(not math.isfinite(v) or v < bounds[i] - 0.002 or v > bounds[i + 3] + 0.002 for point in vertices for i, v in enumerate(point)):
        raise ArenaRepairError("Native collision vertex lies outside its bounds")
    triangles = []
    for a, b, c, material in struct.iter_unpack("<4H", faces_body[4:]):
        if max(a, b, c) >= vertex_count:
            raise ArenaRepairError("Native collision triangle has an invalid vertex index")
        triangles.append((vertices[a], vertices[b], vertices[c]))
    return bounds, triangles


def _ground_height(x, z, ceiling, triangles):
    height = None
    for a, b, c in triangles:
        determinant = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2])
        if abs(determinant) < 1e-8:
            continue
        u = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / determinant
        v = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / determinant
        w = 1 - u - v
        if min(u, v, w) < -1e-5:
            continue
        y = u * a[1] + v * b[1] + w * c[1]
        if y <= ceiling and (height is None or y > height):
            height = y
    return height


def repair_bonus2_spawns(objects, track, reference_fairy_objects):
    """Replace only the eight location blocks after checking the Bonus2 floor.

    Each reference spawn must have 49 ground hits within an eight-unit
    footprint, at most two units of floor variation, and 2..16 units of
    vertical clearance. The native mesh identity and zero-transform layout
    are checked explicitly; unsupported collision representations fail.
    """
    source = _locations(objects)
    reference = _locations(reference_fairy_objects)
    bounds, triangles = _collision(track)
    for index in range(8):
        x, y, z = reference[index][1]
        heights = []
        for dx, dz in _FOOTPRINT:
            px, pz = x + dx, z + dz
            if px < bounds[0] - 0.002 or px > bounds[3] + 0.002 or pz < bounds[2] - 0.002 or pz > bounds[5] + 0.002:
                raise ArenaRepairError(f"CarLocation{index} footprint is outside collision bounds")
            ground = _ground_height(px, pz, y, triangles)
            if ground is None:
                raise ArenaRepairError(f"CarLocation{index} footprint has no ground collision")
            heights.append(ground)
        if max(heights) - min(heights) > 2:
            raise ArenaRepairError(f"CarLocation{index} footprint has uneven ground")
        if y - max(heights) < 2 or y - min(heights) > 16:
            raise ArenaRepairError(f"CarLocation{index} has unsafe vertical clearance")
    newline = b"\r\n" if b"\r\n" in objects else b"\n"
    replacements = {index: reference[index][0][0].replace(b"\r\n", b"\n").replace(b"\n", newline) for index in range(8)}
    return _LOCATION.sub(lambda match: replacements[int(match[1])], objects)
