#!/usr/bin/env python3
"""Faked read errors in the whole game (make amiga-faulttest, v2): per case a fault build of the game disk
(FAULT= port/scripts/amiga.sh: rawdisk.c fails chosen tracks), run in the vAmiga core at real drive speed (vplay), then
checked: the loader's counters (raw_ok / raw_fail / raw_retries, faked errors rd_faults, read from the map) and the
screen at the end: the error screen (hw.c disk_fail: READ ERROR TRACK n in the loading screen's font and place, the bar
red, the music stopped) or none. Recoverable cases must go on (the menu, the game), fatal ones must show the error
screen with the right track. The tracks come from the disk layout (disk.h: byte offset / 5632). The damage cases
change a byte of a packed file on the disk instead (its checksum, lzpack.py lz_sum, must catch it: the error screen).
v2, the hall of fame's save (SAVE_CASES): a name entered (the menu's N: place 99), the list closed, the save checked:
the write counters (wr_ok / wr_fail / wr_err), the disk vplay exports at the end (the two copies: hilist.h), the screen
(none, the error screen with WRITE ERROR AT n / READ ERROR TRACK n, the write protect notice); faked write errors
(FAULT kinds wprot, change, wdma, wbad, wskip) and real ones (a write protected disk, the disk taken out); then boots of
the exported disks, also with copies destroyed or a newer copy 2: which copy was loaded (hl_from) and the name in
place 99 (hilist).
  faulttest.py [kick13.rom] [case ...]     exit code 0 = all passed; pictures in build/work/faulttest/<case>.ppm"""
import os, re, struct, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../..'))
W = f'{ROOT}/build/work/faulttest'
FW = f'{ROOT}/build/work/amiga-fault'   # the fault build's work folder (amiga.sh)
TRACK = 5632
SKIP, START = '1300:key:0x40', '1800:key:0x44'   # Space: intro 2 ends; Return: the menu starts the game

# name: FAULT (tracks as expressions of disk.h names), vplay script, frames, expected end:
#   ('error', track or None) = the error screen; ('run', min raw_ok) = no error screen, at least that many loads done;
#   and the counters raw_fail, raw_retries, rd_faults
CASES = [
    ('start-track',  'HL1:3',                     '',               1400, ('run', 4), 0, 0, 3),    # the track's own retries
    ('start-load',   'T(MUSIC_DISK):6:sync',      '',               1400, ('run', 4), 1, 1, 6),    # the load's second try
    ('start-copy1',  'HL1:always',                '',               1800, ('run', 3), 4, 3, 16),   # v2: copy 1 unreadable: copy 2, no error
    # (4 failed loads of track 159, each with a recalibration: the third load ends at frame ~1550, 2026-12-27)
    ('intro2-fatal', 'T(INTRO2_DISK)+5:always:sync', '',            1800, ('error', 'T(INTRO2_DISK)+5'), 4, 3, 16),   # read ahead
    ('menu-fatal',   'T(MENU_DISK)+1:always',     SKIP,             2000, ('error', 'T(MENU_DISK)+1'), 4, 3, 16),     # music on
    ('pic-recover',  'T(PIC0)+1:6',               f'{SKIP},{START}', 2600, ('run', 8), 1, 0, 6),   # background load fails, the blocking one not
    ('pic-fatal',    'T(PIC0)+1:always',          f'{SKIP},{START}', 3200, ('error', 'T(PIC0)+1'), 5, 3, 20),
    # code review 2026-12-26 L14: a packed file damaged on the disk (one byte of its data changed, the sectors' own
    # checksums good): its checksum (lzpack.py lz_sum) fails every try, READ ERROR TRACK without a number, no crash
    ('menu-damaged', 'damage:MENU_DISK+1000',     SKIP,             2000, ('error', None), 4, 3, 0),
    ('pic-damaged',  'damage:PIC0+1000',          f'{SKIP},{START}', 3200, ('error', None), 5, 3, 0),   # + the background load
]

TXTY, BARY, X0 = 0x8d, 0x9c, 692   # boot.s: the text's first line, the bar's; the picture's x of lores pixel 80 in vplay's texture
ERR_TEXT = 'READ ERROR TRACK'


def disk_names():
    h = open(f'{FW}/disk.h').read()
    d = {k: int(v, 16) for k, v in re.findall(r'#define (\w+) (0x[0-9a-f]+)', h)}
    d['PIC0'] = int(re.search(r'#define PIC_DISK \{(0x[0-9a-f]+)', h).group(1), 16)
    return d


def ev(expr, d):
    return eval(expr, {'T': lambda o: o // TRACK, 'HL1': 159, 'HL2': 158, **d})


def symbols():
    mp = open(f'{FW}/crack.map').read()
    return {n: int(a, 16) for a, n in re.findall(r'^\s+0x([0-9a-f]+) _(\w+): global', mp, re.M)}


def expected_text(track, text=ERR_TEXT):
    """the error screen's 7 text rows as 160 booleans each (hw.c msg_text: centred, 8 pixels per character)"""
    font = open(f'{ROOT}/build/assets/common/bin/font.bin', 'rb').read()
    s = text + ('' if track is None else f' {track}')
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


def screen(path, track, text=ERR_TEXT):
    """'error' (the right text), 'error-text' (the error screen with another text) or 'none'"""
    p = read_ppm(path)
    red = all(p(X0 + 4 * k + 2, BARY + 1)[0] > 150 and p(X0 + 4 * k + 2, BARY + 1)[1] < 60 for k in range(160))
    if not red:
        return 'none'
    got = [[sum(p(X0 + 4 * k + 2, TXTY + r)) > 150 for k in range(160)] for r in range(7)]
    return 'error' if got == expected_text(track, text) else 'error-text'


# v2: the hall of fame's save. Space, the menu's N (the name entry for place 99), T E S T Return, Esc after Herby's
# hammering: the list closes, the save runs
SAVE = ('1300:key:0x40,1800:key:0x36,2100:key:0x14,2120:key:0x12,2140:key:0x21,2160:key:0x14,2200:key:0x44,'
        '3000:key:0x45')
NOFAULT = '0:1:wskip'   # a fault build without a fault that matters (track 0 is never written)
# name: FAULT, disk ('build' or 'from:<case>[:edit...]': that case's exported disk, edits zero159 / zero158 (the track
# 0) or newer158 (copy 2 with sequence 5 and NEWER in place 99)), extra environment, script, frames, checks:
#   screen: None (no error screen) or (text, track); wr: (wr_ok, wr_fail, wr_err); copies: the exported disk's copy 1
#   and copy 2 as (sequence, name in place 99) or None (not good); from: hl_from; name98: hilist's place 99 starts so;
#   notice: a frame with the write protect notice
SAVE_CASES = [
    ('save',             NOFAULT,      'build',                  {}, SAVE, 3400,
     dict(screen=None, wr=(2, 0, 0), copies=((1, 'TEST'), (1, 'TEST')))),
    ('boot-saved',       NOFAULT,      'from:save',              {}, '', 1200, dict(screen=None, frm=1, name98='TEST')),
    ('boot-copy1-bad',   NOFAULT,      'from:save:zero159',      {}, '', 1200, dict(screen=None, frm=0x102, name98='TEST')),
    ('boot-newer2',      NOFAULT,      'from:save:newer158',     {}, '', 1200, dict(screen=None, frm=2, name98='NEWER')),
    ('boot-both-bad',    NOFAULT,      'from:save:zero159:zero158', {}, '', 1200, dict(screen=None, frm=0x300, name98=' CRACK')),
    ('save-again',       NOFAULT,      'from:save',              {}, SAVE.replace('0x14,2120', '0x20,2120'), 3400,   # A E S T
     dict(screen=None, wr=(2, 0, 0), copies=((2, 'AEST'), (2, 'AEST')))),
    ('save-wprot',       NOFAULT,      'build',                  {'VPLAY_WP': '1'}, SAVE + ',3400:click', 3800,
     dict(screen=None, wr=(0, 1, 5), notice=3300, copies=((0, ' CRACK'), (0, ' CRACK')))),
    ('save-eject',       NOFAULT,      'build',                  {}, SAVE + ',2900:eject', 3400,
     dict(screen=('WRITE ERROR AT', 159), wr=(0, 1, 6))),
    ('save-change',      '159:1:change', 'build',                {}, SAVE, 3400, dict(screen=('WRITE ERROR AT', 159), wr=(0, 1, 6))),
    ('save-wdma',        '159:1:wdma', 'build',                  {}, SAVE, 3500, dict(screen=('WRITE ERROR AT', 159), wr=(0, 1, 7))),
    ('save-wprot2',      '158:1:wprot', 'build',                 {}, SAVE + ',3500:click', 3900,   # copy 1 written, copy 2 not
     dict(screen=None, wr=(1, 1, 5), notice=3400, copies=((1, 'TEST'), (0, ' CRACK')))),
    ('save-verify',      '159:1:wskip', 'build',                 {}, SAVE, 3500,
     dict(screen=('READ ERROR TRACK', 159), wr=(1, 0, 0), copies=((0, ' CRACK'), (0, ' CRACK')))),
    ('save-wbad2',       '158:1:wbad', 'build',                  {}, SAVE, 3900,
     dict(screen=('READ ERROR TRACK', 158), wr=(2, 0, 0), copies=((1, 'TEST'), None))),
    ('boot-after-wbad2', NOFAULT,      'from:save-wbad2',        {}, '', 1600, dict(screen=None, frm=0x201, name98='TEST')),
]
NOTICES = ('DISK WRITE PROTECTED', 'CLICK TO CONTINUE')


def hl_copy(adf, track):
    """a copy of the hall of fame on an exported disk (hilist.c hl_check, without the plausibility checks):
    (sequence, the name in place 99 without trailing spaces) or None"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from make_gamedata import hl_sum
    c = open(adf, 'rb').read()[track * TRACK:track * TRACK + 1552]
    magic, seq, n, cs = struct.unpack('>4sIII', c[:16])
    if magic != b'CRH1' or n != 1536 or cs != hl_sum(c):
        return None
    return seq, c[16 + 98 * 12:16 + 98 * 12 + 8].decode('latin-1').rstrip(' ')


def edit_disk(src, dst, edits):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from make_gamedata import hl_image
    d = bytearray(open(src, 'rb').read())
    for e in edits:
        t = int(e[-3:])
        if e.startswith('zero'):
            d[t * TRACK:(t + 1) * TRACK] = bytes(TRACK)
        elif e.startswith('newer'):
            lst = bytearray(d[159 * TRACK + 16:159 * TRACK + 16 + 1536])
            lst[98 * 12:98 * 12 + 8] = b'NEWER   '
            d[t * TRACK:(t + 1) * TRACK] = hl_image(bytes(lst), 5).ljust(TRACK, b'\0')
    open(dst, 'wb').write(d)


def notice_shown(path):
    p = read_ppm(path)
    if p(X0 + 4 * 80 + 2, BARY + 1)[0] > 150 and p(X0 + 4 * 80 + 2, BARY + 1)[1] < 60:
        return False   # red: the error screen
    got = [[sum(p(X0 + 4 * k + 2, TXTY + r)) > 150 for k in range(160)] for r in range(7)]
    return any(got == expected_text(None, t) for t in NOTICES)


def fault_build(name, fault):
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
    return d, f


def run_save_case(vplay, kick, case):
    name, fault, disk, env, script, frames, ck = case
    d, f = fault_build(name, fault)
    sy = symbols()
    adf = f'{ROOT}/build/amiga/crack_fault.adf'
    if disk.startswith('from:'):
        parts = disk.split(':')
        src = f'{W}/{parts[1]}.adf'
        if not os.path.exists(src):
            return f'{name:16} needs the disk of case {parts[1]} (run it first)', True
        adf = f'{W}/{name}-in.adf'
        edit_disk(src, adf, parts[2:])
    snaps = sorted({frames - 1} | ({ck['notice']} if 'notice' in ck else set()))
    peek = [sy['hl_from'], sy['wr_ok'], sy['wr_fail'], sy['wr_err'], sy['hilist'] + 98 * 12, sy['hilist'] + 98 * 12 + 2,
            sy['hilist'] + 98 * 12 + 4, 0xdff002, 0xdff01c]
    exp = f'{W}/{name}.adf'
    if os.path.exists(exp):
        os.remove(exp)
    out = subprocess.run([vplay, kick, adf, str(frames), W, script, ','.join(map(str, snaps)), ','.join(f'{a:x}' for a in peek)],
                         cwd=ROOT, check=True, capture_output=True, text=True, env={**os.environ, **env, 'VPLAY_EXPORT': exp}).stdout
    v = [int(x) for x in re.findall(r'^\$[0-9a-f]+: (\d+)$', out, re.M)]
    frm, w_ok, w_fail, w_err, n0, n1, n2, dmacon, intena = v
    name98 = struct.pack('>HHH', n0, n1, n2).decode('latin-1')
    os.replace(f'{W}/snap{frames - 1}.ppm', f'{W}/{name}.ppm')
    problems = []
    if ck['screen'] is None:
        if screen(f'{W}/{name}.ppm', None) != 'none':
            problems.append('the error screen')
    else:
        text, track = ck['screen']
        sc = screen(f'{W}/{name}.ppm', track, text)
        if sc != 'error':
            problems.append(f'screen {sc}, expected the error screen with {text} {track}')
        if dmacon & 0x006f or intena & 0x7fff:
            problems.append(f'DMACON ${dmacon:04x} / INTENA ${intena:04x}: sound, blitter, sprites or interrupts still on')
    if 'notice' in ck:
        nf = ck['notice']
        if not notice_shown(f'{W}/snap{nf}.ppm'):
            problems.append(f'no write protect notice at frame {nf}')
        os.replace(f'{W}/snap{nf}.ppm', f'{W}/{name}-notice.ppm')
    if 'wr' in ck and (w_ok, w_fail, w_err) != ck['wr']:
        problems.append(f'wr_ok/fail/err {w_ok}/{w_fail}/{w_err}, expected {"/".join(map(str, ck["wr"]))}')
    if 'copies' in ck:
        if not os.path.exists(exp):
            problems.append('no exported disk')
        else:
            got = (hl_copy(exp, 159), hl_copy(exp, 158))
            if got != tuple(ck['copies']):
                problems.append(f'copies {got}, expected {ck["copies"]}')
    if 'frm' in ck and frm != ck['frm']:
        problems.append(f'hl_from ${frm:x}, expected ${ck["frm"]:x}')
    if 'name98' in ck and not name98.startswith(ck['name98']):
        problems.append(f'place 99 {name98!r}, expected {ck["name98"]!r}')
    line = (f'{name:16} FAULT={f:14} {disk:26} hl_from ${frm:03x} wr {w_ok}/{w_fail}/{w_err} place 99 {name98!r}  '
            + ('ok' if not problems else 'FAILED: ' + '; '.join(problems)))
    return line, bool(problems)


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
        if fault.startswith('damage:'):   # a fault build without a fault that matters, then a byte of the disk changed
            d, f = fault_build(name, NOFAULT)
            at = ev(fault[len('damage:'):], d)
            adf = bytearray(open(f'{ROOT}/build/amiga/crack_fault.adf', 'rb').read())
            adf[at] ^= 0x55
            open(f'{ROOT}/build/amiga/crack_fault.adf', 'wb').write(adf)
            f = fault
        else:
            d, f = fault_build(name, fault)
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
    for case in SAVE_CASES:
        if names and case[0] not in names:
            continue
        line, bad = run_save_case(vplay, kick, case)
        print(line)
        fails += bad
    print('ALL PASSED' if not fails else f'{fails} FAILED')
    sys.exit(1 if fails else 0)


if __name__ == '__main__':
    main()
