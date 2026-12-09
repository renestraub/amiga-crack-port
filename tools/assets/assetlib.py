"""Shared helper of the asset generators (make_*.py): writes the graphics, sounds and tables of one component
(intro1, intro2, menu, game, hiscore, coconut) to port/assets/<component>/
    data/*.json  img/*.png  sound/*.wav|mp3  bin/*.bin  stages/*.raw  manifest.json
All apps use these files: the HTML build copies them to build/web/assets, the desktop and iOS apps embed them (port/host/embed.py).
Input: converted/ only (made by tools/convert, `make converted`): gfx/ (the pictures as indexed PNGs, gfx_bytes()),
tables/ (the sources' tables), stages/, bin/ (Bahn, Music, maske), sound/, data/."""
import os, json, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # tools/assets/ -> project root
ASSETS = f'{ROOT}/port/assets'
CONVERTED = f'{ROOT}/converted'
_GFX = None


def gfx_bytes(name):
    """the picture converted/gfx/<name>.png as the game's bitplanes, the bytes of its original file (amiga/data/Gfx,
    unpacked): the planes, for bob sheets the frames (5 colour planes + the mask plane from the transparent slot) at
    their offsets, the palette ($0RGB words) where the file has it (gfx.json palette_offset). The generators work on
    these bytes as before; an edited PNG (indexed, the same palette slots) gives the edited bytes."""
    import numpy as np
    from PIL import Image
    global _GFX
    if _GFX is None: _GFX = json.load(open(f'{CONVERTED}/gfx/gfx.json'))
    info = _GFX[f'{name}.png']
    img = Image.open(f'{CONVERTED}/gfx/{name}.png')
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
    Source data files with comments are *.jsonc; what goes into port/assets is always plain JSON (browsers' JSON.parse has no comments)."""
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
    """Writes the files of one component to port/assets/<component>/ and lists them in manifest.json:
    [key, kind, path below port/assets], the order in which the HTML page gets them (port/tools/web/build_web.py)."""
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
        return f'port/assets/{self.component}: {len(self.manifest)} files'
