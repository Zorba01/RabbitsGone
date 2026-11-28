#!/usr/bin/env python3
"""Finds the pictures in a game's bigfile archives and writes them as a texture dump.

    python3 extract_textures.py <disc image or RGH.BF> <dump folder>
    python3 make_texture_pack.py <dump folder> <pack folder> --scale 2
    WII_RECOMP_TEXTURE_PACK=<pack folder> RabbitsGone ...

The game keeps its pictures in the Wii's own picture format, one after another inside
larger files, each behind a small header. This reads those headers and names every picture
the way the console names the ones it draws (width x height, format, a hash of the bytes,
see gx_texture_pack.c), so no play-through is needed. The dump holds the game's pictures:
keep it outside the repo.

Needs numpy and Pillow (pip install numpy pillow). A header with a format that can't be
told from its size (16 bits a pixel) is written once for each possible format.
"""
import argparse
import os
import re
import struct
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract_bf  # noqa: E402

HEADER = re.compile(rb"(?s)(....)\1(....)(....)\x01\x00\x00\x00(.)\x01\x00\x00(..)(..)")
M64 = (1 << 64) - 1

# Header flag and bytes per pixel -> the console's picture formats it could be.
FORMATS = {(9, 0.5): (14,), (27, 0.5): (14,), (17, 1.0): (1,), (19, 2.0): (4, 5, 3), (0, 4.0): (6,)}


def pack_hash(data, fmt, width, height):
    """Same as gx_texture_pack_hash: FNV-1a over the bytes, then format, size and palette."""
    value = 1469598103934665603
    prime = 1099511628211
    for byte in data:
        value = ((value ^ byte) * prime) & M64
    value = ((value ^ fmt) * prime) & M64
    value = ((value ^ (width << 16 | height)) * prime) & M64
    return ((value ^ 0) * prime) & M64


def tiles(data, width, height, bw, bh, unit, dtype):
    """Rearranges tiled big-endian data into rows: (height, width, unit)."""
    tx, ty = -(-width // bw), -(-height // bh)
    a = np.frombuffer(data, dtype=dtype, count=tx * ty * bw * bh * unit)
    a = a.reshape(ty, tx, bh, bw, unit) if unit > 1 else a.reshape(ty, tx, bh, bw)
    a = a.transpose(0, 2, 1, 3, 4) if unit > 1 else a.transpose(0, 2, 1, 3)
    shape = (ty * bh, tx * bw, unit) if unit > 1 else (ty * bh, tx * bw)
    return a.reshape(shape)[:height, :width]


def e565(v):
    v = v.astype(np.uint16)
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, np.full(v.shape, 255)], -1).astype(np.uint8)


def decode(data, fmt, width, height):
    be16 = ">u2"
    if fmt == 1:  # I8
        i = tiles(data, width, height, 8, 4, 1, np.uint8)
        return np.stack([i, i, i, i], -1)
    if fmt == 3:  # IA8: alpha first
        t = tiles(data, width, height, 4, 4, 2, np.uint8)
        return np.stack([t[..., 1], t[..., 1], t[..., 1], t[..., 0]], -1)
    if fmt == 4:
        return e565(tiles(data, width, height, 4, 4, 1, be16))
    if fmt == 5:  # RGB5A3
        v = tiles(data, width, height, 4, 4, 1, be16).astype(np.uint16)
        opaque = (v & 0x8000) != 0
        r5, g5, b5 = (v >> 10) & 31, (v >> 5) & 31, v & 31
        a3, r4, g4, b4 = (v >> 12) & 7, (v >> 8) & 15, (v >> 4) & 15, v & 15
        r = np.where(opaque, r5 << 3 | r5 >> 2, r4 * 17)
        g = np.where(opaque, g5 << 3 | g5 >> 2, g4 * 17)
        b = np.where(opaque, b5 << 3 | b5 >> 2, b4 * 17)
        a = np.where(opaque, 255, a3 * 255 // 7)
        return np.stack([r, g, b, a], -1).astype(np.uint8)
    if fmt == 6:  # RGBA8: a block holds 16 AR pairs then 16 GB pairs
        tx, ty = -(-width // 4), -(-height // 4)
        a = np.frombuffer(data, dtype=np.uint8, count=tx * ty * 64).reshape(ty, tx, 2, 4, 4, 2)
        ar, gb = a[:, :, 0], a[:, :, 1]
        out = np.stack([ar[..., 1], gb[..., 0], gb[..., 1], ar[..., 0]], -1)  # ty,tx,4,4,4
        out = out.transpose(0, 2, 1, 3, 4).reshape(ty * 4, tx * 4, 4)
        return out[:height, :width]
    if fmt == 14:  # CMPR: 8x8 blocks of four 4x4 DXT-style blocks
        tx, ty = -(-width // 8), -(-height // 8)
        blocks = np.frombuffer(data, dtype=np.uint8, count=tx * ty * 32).reshape(ty, tx, 4, 8)
        c0 = (blocks[..., 0].astype(np.uint16) << 8) | blocks[..., 1]
        c1 = (blocks[..., 2].astype(np.uint16) << 8) | blocks[..., 3]
        p0, p1 = e565(c0).astype(np.int32), e565(c1).astype(np.int32)
        four = (c0 > c1)[..., None]
        pal = np.stack([
            p0,
            p1,
            np.where(four, (5 * p0 + 3 * p1) // 8, (p0 + p1) // 2),
            np.where(four, (3 * p0 + 5 * p1) // 8, 0),
        ], axis=-2)  # ty, tx, sub, entry, channel
        pal[..., 3, 3] = np.where(four[..., 0], 255, 0)
        bits = blocks[..., 4:8].astype(np.uint32)
        shifts = np.array([6, 4, 2, 0], dtype=np.uint32)
        idx = ((bits[..., :, None] >> shifts) & 3).reshape(ty, tx, 4, 16)
        colors = np.take_along_axis(pal, idx[..., None].repeat(4, -1), axis=3)  # ty, tx, sub, 16, 4
        out = colors.reshape(ty, tx, 2, 2, 4, 4, 4).transpose(0, 2, 4, 1, 3, 5, 6)
        return out.reshape(ty * 8, tx * 8, 4).astype(np.uint8)[:height, :width]
    raise ValueError("format %d" % fmt)


def scan(blob):
    for m in HEADER.finditer(blob):
        a, b = struct.unpack("<II", m.group(2) + m.group(3))
        if a - b != 3:
            continue
        size = b - 13
        flag = m.group(4)[0]
        width, height = struct.unpack("<HH", m.group(5) + m.group(6))
        if not (0 < width <= 2048 and 0 < height <= 2048) or size <= 0:
            continue
        start = m.end()
        if start + size > len(blob):
            continue
        key = (flag, round(size / (width * height), 2))
        if key in FORMATS:
            yield width, height, FORMATS[key], blob[start:start + size]


def write_from_bf(path, dump, seen, state):
    with open(path, "rb") as f:
        entries = list(extract_bf.read_table(f))
        for number, e in enumerate(entries):
            if number % 50 == 0:
                print(f"@@ {number * 100 // len(entries)} Finding pictures in {os.path.basename(path)}: {number} of {len(entries)}", flush=True)
            try:
                blob = extract_bf.read_file(f, e)
            except Exception:
                continue
            if not blob or len(blob) < 64:
                continue
            for width, height, formats, data in scan(blob):
                if (width, height, data) in seen:
                    continue
                seen.add((width, height, data))
                for fmt in formats:
                    name = "%dx%d_%d_%016x" % (width, height, fmt, pack_hash(data, fmt, width, height))
                    target = os.path.join(dump, name + ".png")
                    if os.path.exists(target):
                        continue
                    try:
                        rgba = decode(data, fmt, width, height)
                    except Exception as ex:
                        print("skip", name, ex, file=sys.stderr)
                        continue
                    Image.fromarray(np.ascontiguousarray(rgba), "RGBA").save(target)
                    state["written"] += 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", help="a disc image (ISO, RVZ, WBFS ...) or one extracted .BF archive")
    ap.add_argument("dump")
    a = ap.parse_args()
    os.makedirs(a.dump, exist_ok=True)
    state = {"written": 0}
    seen = set()
    with open(a.source, "rb") as f:
        is_bf = f.read(3) == b"ABE"
    if is_bf:
        write_from_bf(a.source, a.dump, seen, state)
    else:
        import extract_disc
        with tempfile.TemporaryDirectory(prefix="rabbitsgone-disc-") as temp:
            into = Path(temp) / "disc"
            print("@@ 0 Reading the disc image (this takes a minute)", flush=True)
            extract_disc.extract_disc(Path(a.source).resolve(), into)
            for bf in sorted(into.rglob("*")):
                low = bf.name.lower()
                if low.endswith(".bf") and ".sns." not in low and ".bik." not in low:
                    print("looking through", bf.name, flush=True)
                    write_from_bf(str(bf), a.dump, seen, state)
    print(state["written"], "pictures written to", a.dump)
    return 0

if __name__ == "__main__":
    sys.exit(main())
