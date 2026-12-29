"""Reader of the .vsinst files of VibeStrings (docs/PLUGIN_FILE.md of the original)."""
import struct
import zlib

import numpy as np


def load(path):
    """The arrays (numpy) and texts (str) of a file, by name."""
    d = open(path, "rb").read()
    if d[:8] != b"VibeStr\x1a":
        raise ValueError(f"{path} is not a .vsinst file")
    out = {}
    for i in range(struct.unpack_from("<I", d, 12)[0]):
        o = 64 + 128 * i
        name = d[o : o + 64].split(b"\0")[0].decode()
        kind, dim = struct.unpack_from("<II", d, o + 64)
        shape = struct.unpack_from("<4Q", d, o + 72)[:dim]
        start, size = struct.unpack_from("<QQ", d, o + 104)
        raw = d[start : start + size]
        out[name] = raw.decode() if kind == 3 else np.frombuffer(raw, "<f8" if kind == 1 else "<i8").reshape(shape)
    return out


def save(path, arrays):
    """Writes such a file. arrays: numpy arrays of floats or integers, and texts, by name."""
    table, body, at = [], [], 64 + 128 * len(arrays)
    for name in sorted(arrays):
        x = arrays[name]
        if isinstance(x, str):
            kind, shape, raw = 3, (len(x.encode()),), x.encode()
        else:
            x = np.asarray(x)
            kind = 2 if x.dtype.kind in "iu" else 1
            shape, raw = x.shape, x.astype("<i8" if kind == 2 else "<f8").tobytes()
        pad = -at % 64
        body.append(b"\0" * pad + raw)
        at += pad
        table.append(struct.pack("<64sII4QQQQ", name.encode(), kind, len(shape), *(tuple(shape) + (0,) * 4)[:4], at, len(raw), 0))
        at += len(raw)
    rest = b"".join(table + body)
    head = b"VibeStr\x1a" + struct.pack("<IIQI", 1, len(arrays), 64 + len(rest), zlib.crc32(rest))
    open(path, "wb").write(head.ljust(64, b"\0") + rest)
