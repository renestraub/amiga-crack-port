#!/usr/bin/env python3
"""Faked read errors in the whole game (make amiga-faulttest, v2): per case a fault build of the game disk
(FAULT= port/scripts/amiga.sh: rawdisk.c fails chosen tracks), run in the vAmiga core at real drive speed (vplay), then
checked: the loader's counters (raw_ok / raw_fail / raw_retries, faked errors rd_faults, read from the map) and the
screen at the end: the error screen (hw.c disk_fail: READ ERROR TRACK n in the loading screen's font and place, the bar
red, the music stopped) or none. Recoverable cases must go on (the menu, the game), fatal ones must show the error
screen with the right track. The tracks come from the disk layout (disk.h: byte offset / 5632).
  faulttest.py [kick13.rom] [case ...]     exit code 0 = all passed; pictures in build/work/faulttest/<case>.ppm"""
import os, re, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../..'))
W = f'{ROOT}/build/work/faulttest'
FW = f'{ROOT}/build/work/amiga-fault'   # the fault build's work folder (amiga.sh)
TRACK = 5632
SKIP, START = '1000:key:0x40', '1500:key:0x44'   # Space: intro 2 ends; Return: the menu starts the game

# name: FAULT (tracks as expressions of disk.h names), vplay script, frames, expected end:
#   ('error', track or None) = the error screen; ('run', min raw_ok) = no error screen, at least that many loads done;
#   and the counters raw_fail, raw_retries, rd_faults
CASES = [
    ('start-track',  'T(HILIST_DISK):3',          '',               1100, ('run', 3), 0, 0, 3),    # the track's own retries
    ('start-load',   'T(MUSIC_DISK):6:sync',      '',               1100, ('run', 3), 1, 1, 6),    # the load's second try
    ('start-fatal',  'T(HILIST_DISK):always',     '',               900,  ('error', 'T(HILIST_DISK)'), 4, 3, 16),
    ('intro2-fatal', 'T(INTRO2_DISK)+5:always:sync', '',            1500, ('error', 'T(INTRO2_DISK)+5'), 4, 3, 16),   # read ahead
    ('menu-fatal',   'T(MENU_DISK)+1:always',     SKIP,             1700, ('error', 'T(MENU_DISK)+1'), 4, 3, 16),     # music on
    ('pic-recover',  'T(PIC0)+1:6',               f'{SKIP},{START}', 2300, ('run', 7), 1, 0, 6),   # background load fails, the blocking one not
    ('pic-fatal',    'T(PIC0)+1:always',          f'{SKIP},{START}', 2900, ('error', 'T(PIC0)+1'), 5, 3, 20),
]

TXTY, BARY, X0 = 0x8d, 0x9c, 692   # boot.s: the text's first line, the bar's; the picture's x of lores pixel 80 in vplay's texture
ERR_TEXT = 'READ ERROR TRACK'


def disk_names():
    h = open(f'{FW}/disk.h').read()
    d = {k: int(v, 16) for k, v in re.findall(r'#define (\w+) (0x[0-9a-f]+)', h)}
    d['PIC0'] = int(re.search(r'#define PIC_DISK \{(0x[0-9a-f]+)', h).group(1), 16)
    return d


def ev(expr, d):
    return eval(expr, {'T': lambda o: o // TRACK, **d})


def symbols():
    mp = open(f'{FW}/crack.map').read()
    return {n: int(a, 16) for a, n in re.findall(r'^\s+0x([0-9a-f]+) _(\w+): global', mp, re.M)}


def expected_text(track):
    """the error screen's 7 text rows as 160 booleans each (hw.c disk_fail: centred, 8 pixels per character)"""
    font = open(f'{ROOT}/build/assets/common/bin/font.bin', 'rb').read()
    s = ERR_TEXT + ('' if track is None else f' {track}')
    x0 = (20 - len(s)) // 2 * 8
    rows = [[False] * 160 for _ in range(7)]
    for i, ch in enumerate(s):
        g = font[(ord(ch) - 32) * 10 + 1:(ord(ch) - 32) * 10 + 8]
        for r, bits in enumerate(g):
            for c in range(8):
                if bits >> (7 - c) & 1:
                    rows[r][x0 + 8 * i + c] = True
    return rows


def read_ppm(path):
    data = open(path, 'rb').read()
    m = re.match(rb'P6\s+(\d+)\s+(\d+)\s+255\s', data)
    w = int(m.group(1))
    px = data[m.end():]
    return lambda x, y: tuple(px[3 * (y * w + x):3 * (y * w + x) + 3])


def screen(path, track):
    """'error' (the right text), 'error-text' (the error screen with another text) or 'none'"""
    p = read_ppm(path)
    red = all(p(X0 + 4 * k + 2, BARY + 1)[0] > 150 and p(X0 + 4 * k + 2, BARY + 1)[1] < 60 for k in range(160))
    if not red:
        return 'none'
    got = [[sum(p(X0 + 4 * k + 2, TXTY + r)) > 150 for k in range(160)] for r in range(7)]
    return 'error' if got == expected_text(track) else 'error-text'


def main():
    args = sys.argv[1:]
    kick = args.pop(0) if args and args[0].endswith('.rom') else f'{ROOT}/Kickstarts/kick13.rom'
    names = set(args)
    vplay = subprocess.run(['port/scripts/vamiga.sh'], cwd=ROOT, check=True, capture_output=True,
                           text=True).stdout.strip().splitlines()[-1].split()[0].replace('/vbench', '/vplay')
    os.makedirs(W, exist_ok=True)
    fails = 0
    for name, fault, script, frames, end, e_fail, e_retries, e_faults in CASES:
        if names and name not in names:
            continue
        if not os.path.exists(f'{FW}/disk.h'):   # the layout before the first fault build: from a plain one
            subprocess.run(['port/scripts/amiga.sh'], cwd=ROOT, check=True, capture_output=True)
            os.makedirs(FW, exist_ok=True)
            subprocess.run(['cp', f'{ROOT}/build/work/amiga/disk.h', FW], check=True)
        d = disk_names()
        f = ','.join(':'.join([str(ev(p[0], d))] + p[1:]) for p in (e.split(':') for e in fault.split(',')))
        r = subprocess.run(['port/scripts/amiga.sh'], cwd=ROOT, env={**os.environ, 'FAULT': f}, capture_output=True, text=True)
        if r.returncode:
            print(r.stdout[-2000:], r.stderr[-2000:])
            sys.exit(f'{name}: the fault build failed')
        sy = symbols()
        peek = [sy['raw_ok'], sy['raw_fail'], sy['raw_retries'], sy['rd_faults'] + 2, 0xdff002, 0xdff01c]
        out = subprocess.run([vplay, kick, f'{ROOT}/build/amiga/crack_fault.adf', str(frames), W, script, str(frames - 1),
                              ','.join(f'{a:x}' for a in peek)], cwd=ROOT, check=True, capture_output=True, text=True).stdout
        v = [int(x) for x in re.findall(r'^\$[0-9a-f]+: (\d+)$', out, re.M)]
        ok_n, n_fail, n_retries, n_faults, dmacon, intena = v
        os.replace(f'{W}/snap{frames - 1}.ppm', f'{W}/{name}.ppm')
        problems = []
        if end[0] == 'error':
            track = None if end[1] is None else ev(end[1], d)
            s = screen(f'{W}/{name}.ppm', track)
            if s != 'error':
                problems.append(f'screen {s}, expected the error screen with track {track}')
            if dmacon & 0x006f or intena & 0x7fff:   # audio, blitter, sprites; any interrupt
                problems.append(f'DMACON ${dmacon:04x} / INTENA ${intena:04x}: sound, blitter, sprites or interrupts still on')
        else:
            if screen(f'{W}/{name}.ppm', None) != 'none':
                problems.append('the error screen')
            if ok_n < end[1]:
                problems.append(f'raw_ok {ok_n} < {end[1]}')
        for what, got, want in (('raw_fail', n_fail, e_fail), ('raw_retries', n_retries, e_retries), ('rd_faults', n_faults, e_faults)):
            if got != want:
                problems.append(f'{what} {got}, expected {want}')
        print(f'{name:13} FAULT={f:22} raw_ok {ok_n:2} raw_fail {n_fail} raw_retries {n_retries} faults {n_faults:2}  '
              + ('ok' if not problems else 'FAILED: ' + '; '.join(problems)))
        fails += bool(problems)
    print('ALL PASSED' if not fails else f'{fails} FAILED')
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
