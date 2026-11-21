"""Read-only ISO9660 and Radical Cement archive inspection helpers."""
from pathlib import Path
import struct


class Region:
    def __init__(self, path, offset=0, size=None):
        self.path = Path(path)
        self.offset = offset
        self.size = self.path.stat().st_size - offset if size is None else size

    def read(self, offset, size):
        if offset < 0 or size < 0 or offset + size > self.size:
            raise ValueError("Read outside source region")
        with self.path.open("rb") as f:
            f.seek(self.offset + offset)
            data = f.read(size)
        if len(data) != size:
            raise ValueError("Truncated source")
        return data


def iso_files(path):
    iso = Region(path)
    pvd = iso.read(16 * 2048, 2048)
    if pvd[:7] != b"\x01CD001\x01":
        raise ValueError("Expected ISO9660 primary volume descriptor")
    files = {}

    def directory(record, parent):
        sector, size = struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]
        data = iso.read(sector * 2048, size)
        at = 0
        while at < size:
            length = data[at]
            if not length:
                at = (at // 2048 + 1) * 2048
                continue
            item = data[at:at + length]
            if len(item) < 34:
                raise ValueError("Malformed ISO directory record")
            name = item[33:33 + item[32]]
            if name not in (b"\0", b"\1"):
                name = name.decode("ascii").split(";")[0]
                full = parent + name
                if item[25] & 2:
                    directory(item, full + "/")
                else:
                    start = struct.unpack_from("<I", item, 2)[0] * 2048
                    size_file = struct.unpack_from("<I", item, 10)[0]
                    if start + size_file > iso.size:
                        raise ValueError("ISO file outside image")
                    files[full.lower()] = Region(path, start, size_file)
            at += length

    directory(pvd[156:190], "")
    return files


def cement_key(name):
    """Retail radFile hash (0013CCF0 / 0013B7F0), including punctuation folding."""
    name = name.replace("/", "\\").lstrip("\\")
    key = 0
    for value in name.encode("ascii"):
        if value < 0x61:
            value += 0x20
        key = (key * 31 + value) & 0xffffffff
    return key


def rcf_members(region):
    inventory = rcf_inventory(region)
    entries = {key: (offset, size) for key, offset, size in inventory["entries"]}
    if len(entries) != inventory["count"]:
        raise ValueError("Ambiguous Cement hash collision")
    members = {}
    for name in inventory["names"]:
        key = cement_key(name)
        if key not in entries or name in members:
            raise ValueError(f"Cement filename/hash mismatch: {name}")
        offset, size = entries[key]
        members[name] = Region(region.path, region.offset + offset, size)
    return members


def rcf_inventory(region):
    header = region.read(0, 60)
    if not header.startswith(b"ATG CORE CEMENT LIBRARY\0"):
        raise ValueError("Not a Radical Cement archive")
    table, table_size, names_at, names_size, reserved, count = struct.unpack_from("<6I", header, 36)
    if table_size != count * 12:
        raise ValueError("Unexpected Cement table size")
    entries = list(struct.iter_unpack("<III", region.read(table, table_size)))
    for key, offset, size in entries:
        if offset + size > region.size:
            raise ValueError("Cement entry outside archive")
    names_data = region.read(names_at, names_size)
    names = []
    at = 8
    while len(names) < count:
        timestamp, alignment, flags, length = struct.unpack_from("<IIII", names_data, at)
        if not 0 < length < 1024:
            raise ValueError(f"Unexpected Cement name length {length} at {at:#x}")
        raw = names_data[at + 16:at + 16 + length]
        names.append(raw.rstrip(b"\0").decode("ascii").replace("\\", "/").lower())
        at += 16 + length + 3
    return {"count": count, "names": names, "entries": entries}


def write_rcf(path, files):
    """Build a little-endian retail-compatible Cement archive from named bytes."""
    if not files:
        raise ValueError("Empty content archive")
    names = sorted(files)
    keys = [cement_key(name) for name in names]
    if len(set(keys)) != len(keys):
        raise ValueError("Cement hash collision")
    names_data = bytearray(struct.pack("<II", 2048, 0))
    for name in names:
        if name.startswith(("/", "\\")) or any(part in ("", ".", "..") for part in name.replace("\\", "/").split("/")):
            raise ValueError("Unsafe archive member name")
        encoded = name.replace("/", "\\").encode("ascii") + b"\0"
        names_data += struct.pack("<IIII", 0, 2048, 0, len(encoded)) + encoded + b"\0\0\0"
    names_offset = (60 + len(names) * 12 + 2047) & ~2047
    data_offset = (names_offset + len(names_data) + 2047) & ~2047
    entries = []
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as f:
        f.seek(data_offset)
        for name in names:
            value = files[name]
            offset = f.tell()
            f.write(value)
            entries.append((cement_key(name), offset, len(value)))
            f.write(b"\0" * ((-f.tell()) % 2048))
        header = b"ATG CORE CEMENT LIBRARY\0".ljust(32, b"\0")
        header += bytes((2, 1, 0, 1))
        header += struct.pack("<6I", 60, len(names) * 12, names_offset, len(names_data), 0, len(names))
        f.seek(0)
        f.write(header)
        for entry in sorted(entries):
            f.write(struct.pack("<III", *entry))
        f.seek(names_offset)
        f.write(names_data)
