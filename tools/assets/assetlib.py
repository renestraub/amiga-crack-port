"""Shared helper of the asset generators (make_*.py): writes the graphics, sounds and tables of one component
(intro2, menu, game, hiscore, coconut; v2: no intro1) to build/assets/<component>/
    data/*.json  img/*.png  sound/*.wav|mp3  bin/*.bin  stages/*.raw  manifest.json
All apps use these files: the HTML build copies them to build/web/assets, the desktop and iOS apps embed them
(port/host/embed.py), the Amiga build packs them (port/tools/amiga/make_gamedata.py). They are not in git: every
build makes them from converted/ (port/scripts/web.sh --assets).
Input: converted/ only (made by tools/convert, `make converted`): gfx/ (the pictures as indexed PNGs, gfx_bytes()),
tables/ (the sources' tables), stages/, bin/ (Bahn, Music, maske), sound/, data/. An edited copy in custom/ (same
path, e.g. custom/gfx/MenuGfx.png) is taken instead of the converted file: src(). check_custom() checks the copies.

The original version (CRACK_ORIGINAL=1, `make build ORIGINAL=1`): only converted/, the assets go to
build/original/assets. The apps' builds read the same place (the same rule in port/tools/web/build_web.py,
port/host/embed.py, port/tools/amiga/make_gamedata.py)."""
import os, json, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # tools/assets/ -> project root
CONVERTED = f'{ROOT}/converted'
CUSTOM = f'{ROOT}/custom'
ORIGINAL = os.environ.get('CRACK_ORIGINAL', '') not in ('', '0')
ASSETS = f'{ROOT}/build/original/assets' if ORIGINAL else f'{ROOT}/build/assets'   # where the assets go
_GFX = None


def src(rel):
    """the input file converted/<rel>, or its edited copy custom/<rel> if there is one (not for the original version)"""
    if not ORIGINAL and os.path.exists(f'{CUSTOM}/{rel}'):
        return f'{CUSTOM}/{rel}'
    return f'{CONVERTED}/{rel}'


def _gfx():
    global _GFX
    if _GFX is None: _GFX = json.load(open(f'{CONVERTED}/gfx/gfx.json'))
    return _GFX


def custom_files():
    """the edited copies in custom/ (paths below custom/; README.md and dot files are not copies)"""
    out = []
    for d, dirs, files in os.walk(CUSTOM):
        dirs[:] = [x for x in dirs if not x.startswith('.')]
        for f in files:
            rel = os.path.relpath(f'{d}/{f}', CUSTOM).replace(os.sep, '/')
            if not f.startswith('.') and rel != 'README.md': out.append(rel)
    return sorted(out)


def check_custom_file(rel):
    """problems of the edited copy custom/<rel> (empty list = ok). It must replace a converted file; a picture keeps
    the size, the image mode and the colour numbers the game can show, and its palette except the slots in gfx.json
    palette_editable (the other slots either come from the tables, not from the picture, or the game changes them
    while it runs: an edited colour there would look different in the game)."""
    conv, path = f'{CONVERTED}/{rel}', f'{CUSTOM}/{rel}'
    if not os.path.exists(conv): return [f'custom/{rel}: there is no converted/{rel} to replace']
    if rel.startswith('sprites/'): return [f'custom/{rel}: converted/sprites is for viewing only; the sprites come from tables/game.json']
    if rel == 'bin/Music.bin' and not all(os.path.exists(f'{CUSTOM}/sound/music_song{s}.mp3') for s in 'AB'):
        return ['custom/bin/Music.bin: the HTML pages play MP3s of it; add custom/sound/music_songA.mp3 and music_songB.mp3 '
                '(rendered like tools/convert/encode_music.py does)']
    name = rel[len('gfx/'):] if rel.startswith('gfx/') else None
    info = _gfx().get(name) if name else None
    if info and 'edit_instead' in info:
        return [f'custom/{rel}: the ports do not read this picture; edit converted/{info["edit_instead"]} instead (as a copy in custom/)']
    if rel.endswith(('.json', '.jsonc')):
        try: load_jsonc(path)
        except ValueError as e: return [f'custom/{rel}: not valid JSON: {e}']
        return []
    if not rel.endswith('.png'): return []
    import numpy as np
    from PIL import Image
    a, b = Image.open(conv), Image.open(path)
    if b.mode != a.mode: return [f'custom/{rel}: image mode {b.mode}, must be {a.mode} (indexed colours: save as an indexed / 8-bit PNG)']
    if b.size != a.size: return [f'custom/{rel}: size {b.size[0]} x {b.size[1]}, must be {a.size[0]} x {a.size[1]}']
    errs = []
    px = np.array(b)
    allowed = set(np.unique(np.array(a)).tolist()) if not info else set(range(1 << info['planes'])) | ({info['transparent']} if 'transparent' in info else set())
    if rel.startswith('data/'): allowed = set(range(32))   # frame_index.png, hi_index.png: value = colour number
    bad = sorted(set(np.unique(px).tolist()) - allowed)
    if bad: errs.append(f'custom/{rel}: colour numbers the screen does not have: {bad[:10]}')
    if a.mode == 'P' and info:
        pa, pb = a.getpalette(), b.getpalette()
        slots = 33 if 'transparent' in info else len(info.get('palette', [])) or 2
        fixed = [i for i in range(slots) if i not in info.get('palette_editable', []) and pa[3 * i:3 * i + 3] != pb[3 * i:3 * i + 3]]
        if fixed:
            errs.append(f'custom/{rel}: palette slots {fixed} changed; only {info.get("palette_editable") or "none"} may change '
                        '(see palette_editable in converted/gfx/gfx.json): use other slots for new colours or keep these')
    return errs


def check_custom():
    """problems of all edited copies (empty list = ok)"""
    return [e for rel in custom_files() for e in check_custom_file(rel)]


def gfx_bytes(name):
    """the picture converted/gfx/<name>.png (or its edited copy in custom/gfx) as the game's bitplanes, the bytes of its
    original file (amiga/data/Gfx, unpacked): the planes, for bob sheets the frames (5 colour planes + the mask plane
    from the transparent slot) at their offsets, the palette ($0RGB words) where the file has it (gfx.json
    palette_offset). The generators work on these bytes as before; an edited PNG gives the edited bytes."""
    import numpy as np
    from PIL import Image
    info = _gfx()[f'{name}.png']
    path = src(f'gfx/{name}.png')
    if path.startswith(CUSTOM):
        errs = check_custom_file(f'gfx/{name}.png')
        if errs: raise SystemExit('\n'.join(errs))
    img = Image.open(path)
    assert img.mode == 'P', f'{name}.png: not an indexed PNG'
    idx = np.array(img)
    planes = lambda a, n: b''.join(np.packbits(((a >> p) & 1).astype(np.uint8), axis=1).tobytes() for p in range(n))
    if 'frames' in info:
        tr = info['transparent']; out = bytearray()
        for f in info['frames']:
            assert f['offset'] == len(out), f'{name}: frames not back to back'
            part = idx[:f['height'], f['x']:f['x'] + f['width']]
            mask = (part != tr).astype(np.uint8)
            out += planes(np.where(mask == 1, part, 0), 5) + planes(mask, 1)
        return bytes(out)
    out = bytearray(info['offset']) + planes(idx, info['planes'])   # HiPic: its list window mask before the planes is not needed here
    if 'palette_offset' in info:
        # the PLTE colours as $0RGB words; where the colour is the one in gfx.json, its full word (some files have bits
        # above the 12 colour bits, which the Amiga ignores: e.g. BackPic1 colour 31 = $827C)
        pal = img.getpalette()[:96]
        words = []
        for i in range(32):
            w = (pal[3 * i] // 17) << 8 | (pal[3 * i + 1] // 17) << 4 | pal[3 * i + 2] // 17
            orig = int(info['palette'][i][1:], 16)
            words.append(orig if orig & 0xfff == w else w)
        out += bytes(info['palette_offset'] - len(out)) + b''.join(w.to_bytes(2, 'big') for w in words)
    return bytes(out)

def cgfx(sections):
    """the container of the C core's screen data (port/core: cg_render.c, cg_menu_render.c, ...): "CGFX", version 1 and
    the section count (16-bit big-endian), the 32-bit offsets of the sections, then the sections"""
    import struct
    head = b'CGFX' + struct.pack('>HH', 1, len(sections))
    o, offs = len(head) + 4 * len(sections), []
    for d in sections:
        offs.append(o)
        o += len(d)
    return head + b''.join(struct.pack('>I', v) for v in offs) + b''.join(sections)


def strip_jsonc(text):
    """JSONC -> JSON: removes // line comments and /* block comments */ (string aware) and trailing commas.
    Source data files with comments are *.jsonc; what goes into build/assets is always plain JSON (browsers' JSON.parse has no comments)."""
    out = []; i = 0; n = len(text); instr = False
    while i < n:
        c = text[i]
        if instr:
            out.append(c)
            if c == '\\': out.append(text[i + 1]); i += 1
            elif c == '"': instr = False
        elif c == '"': instr = True; out.append(c)
        elif text.startswith('//', i):
            while i < n and text[i] != '\n': i += 1
            continue
        elif text.startswith('/*', i):
            i = text.index('*/', i) + 2; continue
        else: out.append(c)
        i += 1
    s = re.sub(r',(\s*[\]}])', r'\1', ''.join(out))      # trailing commas
    return re.sub(r'\n[ \t]*\n', '\n', re.sub(r'[ \t]+\n', '\n', s)).lstrip('\n')   # blank lines left by removed comments

def load_jsonc(path):
    return json.loads(strip_jsonc(open(path, encoding='utf-8').read()))

def dump_json(obj):
    """JSON with one top-level entry per line (small, readable diffs)."""
    if isinstance(obj, dict):
        return '{\n' + ',\n'.join(f'{json.dumps(k)}: {json.dumps(v, separators=(",", ":"))}' for k, v in obj.items()) + '\n}\n'
    if isinstance(obj, list) and obj and all(isinstance(x, (list, dict)) for x in obj):
        return '[\n' + ',\n'.join(json.dumps(x, separators=(',', ':')) for x in obj) + '\n]\n'
    return json.dumps(obj, separators=(',', ':')) + '\n'

def same_png(path, data):
    """True if the PNG file at path has the same size, mode, palette and pixels as the PNG bytes in data."""
    if not os.path.exists(path): return False
    try:
        import io
        from PIL import Image
        a, b = Image.open(path), Image.open(io.BytesIO(data))
        return (a.size, a.mode, a.getpalette(), a.tobytes()) == (b.size, b.mode, b.getpalette(), b.tobytes())
    except Exception:
        return False

class Assets:
    """Writes the files of one component to build/assets/<component>/ and lists them in manifest.json:
    [key, kind, path below build/assets], the order in which the HTML page gets them (port/tools/web/build_web.py)."""
    def __init__(self, component):
        self.component, self.manifest = component, []
    def _w(self, sub, fn, data, component=None):
        rel = f'{component or self.component}/{sub}/{fn}'
        path = f'{ASSETS}/{rel}'
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if not (fn.endswith('.png') and same_png(path, data)):   # keep a PNG whose pixels did not change (other Pillow
            with open(path, 'wb') as f: f.write(data)            # versions compress differently: no meaningless diffs)
        return rel
    def json(self, key, obj, fn=None, raw=None):
        """raw = already serialised JSON(C) text (comments are stripped, the rest is written unchanged)."""
        txt = strip_jsonc(raw) if raw is not None else dump_json(obj)
        self.manifest.append([key, 'json', self._w('data', fn or key + '.json', txt.encode('utf-8'))])
    def png(self, key, data, fn=None):  self.manifest.append([key, 'url', self._w('img', fn or key + '.png', data)])
    def mp3(self, key, data, fn=None):  self.manifest.append([key, 'url', self._w('sound', fn or key + '.mp3', data)])
    def bin(self, key, data, fn, sub='bin', component=None):
        """component='common': a file shared by several components."""
        self.manifest.append([key, 'bin', self._w(sub, fn, data, component)])
    def write(self):
        with open(f'{ASSETS}/{self.component}/manifest.json', 'w', encoding='utf-8') as f: f.write(dump_json(self.manifest))
        return f'{os.path.relpath(ASSETS, ROOT)}/{self.component}: {len(self.manifest)} files'


def content_sums(folder):
    """'sha256  ./path' per file below folder, sorted; a PNG by its content (size, mode, palette, transparency,
    pixels), not its bytes: Pillow versions compress differently, and Assets keeps a PNG whose pixels did not change"""
    import hashlib
    from PIL import Image
    lines = []
    for d, dirs, files in os.walk(folder):
        dirs[:] = [x for x in dirs if not x.startswith('.')]
        for f in files:
            if f.startswith('.'): continue
            path = f'{d}/{f}'
            if f.endswith('.png'):
                im = Image.open(path)
                data = repr((im.size, im.mode, im.getpalette(), im.info.get('transparency'))).encode() + im.tobytes()
            else:
                data = open(path, 'rb').read()
            lines.append(f'{hashlib.sha256(data).hexdigest()}  ./{os.path.relpath(path, folder).replace(os.sep, "/")}')
    return sorted(lines, key=lambda l: l.split('  ', 1)[1])


if __name__ == '__main__':
    # assetlib.py --check-custom   the edited copies in custom/ (port/scripts/web.sh)
    # assetlib.py --sums FOLDER    content_sums (port/scripts/check_assets.sh)
    import sys
    if sys.argv[1:] == ['--check-custom']:
        errs = check_custom()
        for e in errs: print(f'error: {e}', file=sys.stderr)
        sys.exit(1 if errs else 0)
    if len(sys.argv) == 3 and sys.argv[1] == '--sums':
        print('\n'.join(content_sums(sys.argv[2])))
        sys.exit(0)
    sys.exit('usage: assetlib.py --check-custom | --sums FOLDER')
