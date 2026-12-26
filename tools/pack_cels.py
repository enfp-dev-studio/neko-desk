#!/usr/bin/env python3
"""Puts the pictures the Mac app opens while the cats move into one file that it maps into memory: a PNG takes twice as long.
Usage: pack_cels.py <the app's own copy of assets/>    Writes scene.cels there and removes the PNGs it stands for. Needs a Mac.
  UInt32 how many | for each: UInt32 where, how long, width, height | for each: 256 colours, BGRA with the alpha multiplied in, and LZ4 of a byte a pixel"""
import ctypes, json, struct, sys, zlib
from pathlib import Path

LZ4 = 0x100
library = ctypes.CDLL("/usr/lib/libcompression.dylib")
library.compression_encode_buffer.restype = ctypes.c_size_t
library.compression_encode_buffer.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_int]


def packed(path):
    data, at, body, colours, alphas = path.read_bytes(), 8, b"", b"", b""
    w, h = struct.unpack(">II", data[16:24])
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        part = data[at + 8:at + 8 + n]
        body += part if kind == b"IDAT" else b""
        colours = part if kind == b"PLTE" else colours
        alphas = part if kind == b"tRNS" else alphas
        at += n + 12
    rows = zlib.decompress(body)  # each after a byte that says how it is stored; tools/gen_motion.py makes sure that is as it is
    pixels = b"".join(rows[y * (w + 1) + 1:(y + 1) * (w + 1)] for y in range(h))
    palette = bytearray(1024)
    for i in range(len(colours) // 3):
        a = alphas[i] if i < len(alphas) else 255
        r, g, b = ((c * a + 127) // 255 for c in colours[i * 3:i * 3 + 3])
        palette[i * 4:i * 4 + 4] = bytes((b, g, r, a))
    room = ctypes.create_string_buffer(len(pixels) + 4096)
    n = library.compression_encode_buffer(room, len(room), pixels, len(pixels), None, LZ4)
    assert n, path
    return w, h, bytes(palette) + room.raw[:n]


assets = Path(sys.argv[1])
motion = json.load(open(assets / "motion.json", encoding="utf-8"))
files = [assets / f"{picture}.png" for picture in motion["pictures"][motion["shapes"]:]]
cels = [packed(file) for file in files]
at = 4 + 16 * len(cels)
with open(assets / "scene.cels", "wb") as out:
    out.write(struct.pack("<I", len(cels)))
    for w, h, data in cels:
        out.write(struct.pack("<4I", at, len(data), w, h))
        at += len(data)
    for _, _, data in cels:
        out.write(data)
for file in [*files, assets / "motion.json"]:
    file.unlink()
