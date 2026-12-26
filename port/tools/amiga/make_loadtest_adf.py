#!/usr/bin/env python3
"""Disk of the loader test (port/amiga/test/loadtest.c): the program as on the game disk, plus a pattern from $10000
to the end of the disk: sector n (n = byte offset / 512) holds 128 longs of a xorshift sequence seeded by n
(the same as loadtest.c).
v2: --check <loadtest.adf> <exported.adf>: the disk vload exported after the write tests (WRITTEN)."""
import subprocess, sys

DISK, BASE = 901120, 0x10000
M = 0xFFFFFFFF


def pattern():
    out = bytearray()
    for n in range(BASE // 512, DISK // 512):
        x = (((n << 16) | n) ^ 0x9E3779B9) & M
        for _ in range(128):
            x ^= (x << 13) & M
            x ^= x >> 17
            x ^= (x << 5) & M
            out += x.to_bytes(4, 'big')
    return out


def wpattern(track, salt):
    """loadtest.c wfill: the pattern a write test puts on a track"""
    x = ((track << 20) ^ (salt * 0x01000193) ^ 0x5BD1E995) & M
    out = bytearray()
    for _ in range(1408):
        x ^= (x << 13) & M
        x ^= x >> 17
        x ^= (x << 5) & M
        out += x.to_bytes(4, 'big')
    return out


# v2: the tracks the write tests leave on the disk when vload exports it (checkpoint 7): track -> pattern salt
WRITTEN = {150: 8, 151: 2, 20: 3}


def check(orig, exported):
    """the exported disk = the original one, but the written tracks with their patterns (vAmiga's own MFM decoder
    read them: the encoder's format is what AmigaDOS expects)"""
    a, b = open(orig, 'rb').read(), open(exported, 'rb').read()
    assert len(a) == len(b) == DISK, (len(a), len(b))
    bad = []
    for t in range(160):
        want = wpattern(t, WRITTEN[t]) if t in WRITTEN else a[t * 5632:(t + 1) * 5632]
        if b[t * 5632:(t + 1) * 5632] != want:
            bad.append(t)
    print('exported disk: ' + ('written tracks ' + ', '.join(map(str, sorted(WRITTEN))) + ' right, the others unchanged'
                               if not bad else f'WRONG tracks {bad}'))
    return not bad


if __name__ == '__main__':
    if sys.argv[1] == '--check':
        sys.exit(0 if check(sys.argv[2], sys.argv[3]) else 1)
    prog, adf, blob = sys.argv[1:4]
    open(blob, 'wb').write(pattern())
    subprocess.check_call([sys.executable, 'port/tools/amiga/make_adf.py', '--program', prog, '--out', adf,
                           '--blob', f'{blob}@{BASE:#x}'])
