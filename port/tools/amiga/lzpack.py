#!/usr/bin/env python3
"""LZ packing for the new Amiga version (unpacked by port/amiga/game/hw.c, lz_unpack).

Format (LZ4-like, byte oriented, fast to unpack on the 68000): a sequence of
    token: high nibble = literal count, low nibble = match length - 4 (15 = more bytes follow: 255, ..., < 255)
    [extra literal count bytes] literals [offset: 2 bytes big-endian, 1..65535] [extra match length bytes]
The last sequence has literals only (it ends exactly at the unpacked size). Packed file on disk:
    unpacked size (32 bit), packed size (32 bit), need (32 bit), checksum (32 bit), packed data
The packed data is padded with zeros to a multiple of 4 (the unpacker never reads past the last sequence); checksum =
the sum of its big-endian longs (mod 2^32), checked before unpacking (hw.c lz_sum: code review 2026-12-26 L14, a
damaged file gives a read error, not a crash).
need = the distance the packed data must lie above the destination for unpacking in place: the program reads the
packed file to the top of the memory and unpacks it downwards-overlapping into its place (hw.c load_block).
"""
import struct

MINM, WIN = 4, 65535
HEAD = 16   # the packed file's header (hw.c LZ_HEAD)


def pack(d):
    n = len(d)
    out = bytearray()
    heads = {}
    lit = 0                # start of the pending literals
    i = 0

    def emit(lit_end, mlen, off):
        nl = lit_end - lit
        tok_l = min(nl, 15)
        tok_m = 0 if mlen is None else min(mlen - MINM, 15)
        out.append(tok_l << 4 | tok_m)
        if nl >= 15:
            r = nl - 15
            while r >= 255:
                out.append(255); r -= 255
            out.append(r)
        out.extend(d[lit:lit_end])
        if mlen is not None:
            out.extend(struct.pack('>H', off))
            if mlen - MINM >= 15:
                r = mlen - MINM - 15
                while r >= 255:
                    out.append(255); r -= 255
                out.append(r)

    while i + MINM <= n:
        key = bytes(d[i:i + MINM])
        best, boff = 0, 0
        for c in heads.get(key, ())[-16:][::-1]:   # the 16 nearest candidates
            if i - c > WIN:
                continue
            m = MINM
            while i + m < n and d[c + m] == d[i + m] and m < 65535:
                m += 1
            if m > best:
                best, boff = m, i - c
        heads.setdefault(key, []).append(i)
        if best >= MINM:
            emit(i, best, boff)
            for k in range(i + 1, min(i + best, n - MINM + 1)):
                heads.setdefault(bytes(d[k:k + MINM]), []).append(k)
            i += best
            lit = i
        else:
            i += 1
    emit(n, None, 0)
    return bytes(out)


def unpack(p, n):
    """returns the data and `need` (max of write position - next unread input position + 1)"""
    o, i, need = bytearray(), 0, 0
    while True:
        t = p[i]; i += 1
        nl = t >> 4
        if nl == 15:
            while True:
                b = p[i]; i += 1; nl += b
                if b != 255:
                    break
        for _ in range(nl):
            need = max(need, len(o) - (i + 1) + 1)
            o.append(p[i]); i += 1
        if len(o) >= n:
            break
        off = p[i] << 8 | p[i + 1]; i += 2
        m = (t & 15) + MINM
        if t & 15 == 15:
            while True:
                b = p[i]; i += 1; m += b
                if b != 255:
                    break
        for _ in range(m):
            need = max(need, len(o) - i + 1)
            o.append(o[-off])
    return bytes(o), need


def packed_file(d):
    p = pack(d)
    u, need = unpack(p, len(d))
    assert u == d, 'lz pack/unpack mismatch'
    p += bytes(-len(p) % 4)        # padded to longs (for the checksum)
    need = (need + HEAD + 3) & ~3   # + the header, rounded
    return struct.pack('>IIII', len(d), len(p), need, lz_sum(p)) + p


def lz_sum(p):
    """the checksum of the packed data (a multiple of 4 bytes): the sum of its big-endian longs, mod 2^32"""
    return sum(v for (v,) in struct.iter_unpack('>I', p)) & 0xFFFFFFFF


if __name__ == '__main__':
    import sys
    d = open(sys.argv[1], 'rb').read()
    f = packed_file(d)
    print(len(d), '->', len(f))
