"""Extend the original Scrooby level menu and its own localized text bible."""
import struct
from p3d_convert import Chunk, parse_chunks

EXTRA_LABELS = {"bonus11": "Bonus 11", "bonus2_arena": "Bonus Arena 2"}


def pstring(text):
    raw = text.encode("ascii")
    raw += b"\0" * ((-len(raw)) % 4)
    if not raw or len(raw) > 252:
        raise ValueError("Unsupported Scrooby string")
    return bytes((len(raw),)) + raw


def string_at(body, at=0):
    end = at + 1 + body[at]
    return body[at + 1:end].rstrip(b"\0").decode("ascii"), end


def bible_key(text, modulus):
    value = 0
    for byte in text.encode("ascii"):
        value = (((value << 6) + byte) & 0xffffffff) % modulus
    return value


def extend_language(body, labels):
    _, at = string_at(body)
    at += 1  # language code
    count, modulus, pool_size = struct.unpack_from("<III", body, at)
    head = body[:at]
    at += 12
    hashes = struct.unpack_from(f"<{count}I", body, at)
    offsets = struct.unpack_from(f"<{count}I", body, at + count * 4)
    pool = bytearray(body[at + count * 8:])
    if len(pool) != pool_size or tuple(sorted(hashes)) != hashes:
        raise ValueError("Malformed Scrooby language table")
    pairs = dict(zip(hashes, offsets))
    for key, text in labels.items():
        hashed = bible_key(key, modulus)
        if hashed in pairs:
            raise ValueError(f"Existing/colliding text key: {key}")
        pairs[hashed] = len(pool)
        pool += text.encode("utf-16le") + b"\0\0"
    pairs = sorted(pairs.items())
    return (head + struct.pack("<III", len(pairs), modulus, len(pool))
            + b"".join(struct.pack("<I", key) for key, _ in pairs)
            + b"".join(struct.pack("<I", offset) for _, offset in pairs) + pool)


def extend_ingame(data):
    """Add track names used dynamically by the native start/results screens."""
    roots = parse_chunks(data)
    changed = 0

    def visit(chunk, bible=None):
        nonlocal changed
        if chunk.kind == 0x1800d:
            bible = string_at(chunk.body)[0]
        if chunk.kind == 0x1800e and bible == "ingame":
            chunk.body = extend_language(chunk.body, EXTRA_LABELS)
            changed += 1
        for child in chunk.children:
            visit(child, bible)

    for root in roots:
        visit(root)
    if changed != 6:
        raise ValueError(f"Expected six in-game languages, got {changed}")
    return b"".join(root.encode() for root in roots)


def extend_frontend(data, images=()):
    roots = parse_chunks(data)
    changed = {"languages": 0, "menu": 0, "maps": 0}

    def visit(chunk, page=None, bible=None):
        if chunk.kind == 0x1800d:
            bible = string_at(chunk.body)[0]
        if chunk.kind == 0x1800e and bible == "frontend":
            chunk.body = extend_language(chunk.body, EXTRA_LABELS)
            changed["languages"] += 1
        if chunk.kind == 0x18002:
            page = string_at(chunk.body)[0]
        if page == "level.pag" and chunk.kind == 0x18023 and string_at(chunk.body)[0] == "level":
            refs = [child for child in chunk.children if child.kind == 0x1800b]
            if len(refs) != 21:
                raise ValueError("Expected original 21-stage menu")
            chunk.children += [Chunk(0x1800b, pstring("frontend") + pstring(key)) for key in EXTRA_LABELS]
            changed["menu"] += 1
        if page == "level.pag" and chunk.kind == 0x18022 and string_at(chunk.body)[0] == "maps":
            start = chunk.body.find(pstring("adventure1.png"))
            if start < 4 or struct.unpack_from("<I", chunk.body, start - 4)[0] != 21:
                raise ValueError("Expected original map frame list")
            at = start
            for _ in range(21):
                _, at = string_at(chunk.body, at)
            # Preserve any remaining authored sprite fields.
            chunk.body = (chunk.body[:start - 4] + struct.pack("<I", 23) + chunk.body[start:at]
                          + b"".join(pstring(key + ".png") for key in EXTRA_LABELS) + chunk.body[at:])
            changed["maps"] += 1
        for child in chunk.children:
            visit(child, page, bible)

    for root in roots:
        visit(root)
    if changed != {"languages": 6, "menu": 1, "maps": 1}:
        raise ValueError(f"Unexpected frontend layout: {changed}")
    # Resolve image resources before the Scrooby project binds its sprites.
    project_at = next(i for i, child in enumerate(roots[0].children) if child.kind == 0x18000)
    roots[0].children[project_at:project_at] = list(images)
    return b"".join(root.encode() for root in roots)
