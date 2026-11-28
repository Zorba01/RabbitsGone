#!/usr/bin/env python3
"""List or extract files from a Ubisoft "ABE" bigfile (RGH.BF and friends).

    python3 extract_bf.py RGH.BF --list
    python3 extract_bf.py RGH.BF OUT_DIR [--only .tpl,.bik]

Layout follows the community QuickBMS script for this format: a header with
a pointer to the first file table, tables of 200-byte entries, and per-file
chunked LZO or LZMA packing. Everything is little-endian. Files are written
under OUT_DIR with "_" in a stored name turned into a folder separator.
"""
import argparse
import lzma
import os
import struct
import sys

CHUNK = 0x40000
ENTRY = 0xC8


def lzo1x_decompress(src, out_len):
    """LZO1X decompress; uses `pip install lzallright` when present."""
    try:
        from lzallright import LZOCompressor
        return LZOCompressor().decompress(bytes(src), out_len)
    except ImportError:
        pass
    out = bytearray()
    ip = 0
    n = len(src)
    state = 0
    if n and src[0] > 17:
        t = src[0] - 17
        ip = 1
        if t < 4:
            state = t
            out += src[ip:ip + t]
            ip += t
            t = -1
        else:
            out += src[ip:ip + t]
            ip += t
            state = 4
            t = -1
    first = state == 0 and ip == 0
    while ip < n:
        if first or state == 0 and False:
            pass
        t = src[ip]
        ip += 1
        if t < 16:
            if state == 0:
                if t == 0:
                    while src[ip] == 0:
                        t += 255
                        ip += 1
                    t += 15 + src[ip]
                    ip += 1
                t += 3
                out += src[ip:ip + t]
                ip += t
                state = 4
                continue
            if state < 4:
                m_pos = len(out) - 1 - (t >> 2) - (src[ip] << 2)
                ip += 1
                ln = 2
            else:
                m_pos = len(out) - (1 << 11) - (t >> 2) - (src[ip] << 2) - 1 + 0
                ip += 1
                m_pos = len(out) - 2049 - (t >> 2) - ((src[ip - 1]) << 2) + 0
                ln = 3
            s = t & 3
        else:
            if t >= 64:
                m_pos = len(out) - 1 - ((t >> 2) & 7) - (src[ip] << 3)
                ip += 1
                ln = (t >> 5) - 1 + 2
                s = t & 3
            elif t >= 32:
                ln = t & 31
                if ln == 0:
                    while src[ip] == 0:
                        ln += 255
                        ip += 1
                    ln += 31 + src[ip]
                    ip += 1
                ln += 2
                v = src[ip] | (src[ip + 1] << 8)
                ip += 2
                m_pos = len(out) - 1 - (v >> 2)
                s = v & 3
            else:
                ln = t & 7
                if ln == 0:
                    while src[ip] == 0:
                        ln += 255
                        ip += 1
                    ln += 7 + src[ip]
                    ip += 1
                ln += 2
                v = src[ip] | (src[ip + 1] << 8)
                ip += 2
                m_pos = len(out) - ((t & 8) << 11) - (v >> 2)
                if m_pos == len(out):
                    break
                m_pos -= 16384
                m_pos = len(out) - (((t & 8) << 11) + (v >> 2)) - 16384
                s = v & 3
        for _ in range(ln):
            out.append(out[m_pos])
            m_pos += 1
        if s:
            out += src[ip:ip + s]
            ip += s
        state = s
    return bytes(out)


def unlzma86(buf, size):
    flt = buf[0]
    d = lzma.LZMADecompressor(lzma.FORMAT_ALONE)
    data = d.decompress(buf[1:], max_length=size)
    if flt == 1:
        raise ValueError("BCJ-filtered LZMA is not supported")
    return data


class Entry:
    def __init__(self, name, off, zsize, size, flags):
        self.name, self.off, self.zsize, self.size, self.flags = name, off, zsize, size, flags


def read_table(f):
    f.seek(0)
    head = f.read(0x30)
    if head[:3] != b"ABE":
        raise ValueError("not an ABE bigfile")
    nxt = struct.unpack_from("<I", head, 24)[0]
    entries = []
    while nxt not in (0xFFFFFFFF, 0xAAAAAAAA, 0x7F7F7F7F, 0):
        f.seek(nxt)
        files, _prev, nxt2 = struct.unpack("<III", f.read(12))
        for _ in range(files):
            raw = f.read(ENTRY)
            if len(raw) < ENTRY:
                break
            name = raw[:0x50].split(b"\0")[0].decode("latin-1")
            if not name:
                break
            zero, _pf, zsize = struct.unpack_from("<III", raw, 0x50)
            if zero == 0xFAFAFAFA:
                break
            _crc, _z, off, flags, size = struct.unpack_from("<IIIII", raw, 0x64)
            entries.append(Entry(name, off, zsize, size, flags))
        nxt = nxt2
    return entries


def read_file(f, e):
    """Return the bytes of one entry, or None when it can't be unpacked."""
    if e.flags == 0:
        f.seek(e.off)
        return f.read(e.size)
    f.seek(e.off)
    zsize, size, _flags, test = struct.unpack("<IIII", f.read(16))
    off = e.off + 0x20
    if test == 3:
        size = zsize
    if size == 0:
        size = zsize
    if size == 0:
        return b""
    if zsize == size:
        f.seek(off)
        data = f.read(size)
        if data[:4] == b"LySE":
            data = data[0x14:]
        return data
    if test == 0:
        f.seek(off)
        return lzo1x_decompress(f.read(zsize), size)
    f.seek(off)
    if test >= 5:
        f.read(4)
    (chunks,) = struct.unpack("<I", f.read(4))
    zs = struct.unpack("<%dI" % chunks, f.read(4 * chunks))
    out = bytearray()
    if test >= 6:
        for _ in range(chunks):
            csize, czsize = struct.unpack("<II", f.read(8))
            out += unlzma86(f.read(czsize), csize)
    elif test >= 4:
        for z in zs:
            out += lzo1x_decompress(f.read(z), CHUNK)
    else:
        return None
    return bytes(out[:size] if size else out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bf")
    ap.add_argument("out", nargs="?")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--only", default="", help="comma list of extensions, e.g. .tpl,.bik")
    a = ap.parse_args()
    only = tuple(x.lower() for x in a.only.split(",") if x)
    with open(a.bf, "rb") as f:
        entries = read_table(f)
        if a.list or not a.out:
            for e in entries:
                print("%10d %10d %s" % (e.size, e.zsize, e.name))
            print(len(entries), "files", file=sys.stderr)
            return 0
        done = bad = 0
        for e in entries:
            if only and not e.name.lower().endswith(only):
                continue
            try:
                data = read_file(f, e)
            except Exception as ex:  # keep going; report at the end
                data = None
                print("fail", e.name, ex, file=sys.stderr)
            if data is None:
                bad += 1
                continue
            path = os.path.join(a.out, *e.name.replace("_", "/").split("/"))
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as o:
                o.write(data)
            done += 1
        print("extracted", done, "failed", bad, file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
