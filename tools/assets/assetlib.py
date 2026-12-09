"""Shared helper of the asset generators (make_*.py): writes the graphics, sounds and tables of one component
(intro1, intro2, menu, game, hiscore, coconut) to port/assets/<component>/
    data/*.json  img/*.png  sound/*.wav|mp3  bin/*.bin  stages/*.raw  manifest.json
All apps use these files: the HTML build copies them to build/web/assets, the desktop and iOS apps embed them (port/host/embed.py).
Input: converted/ (tables/*.json = the sources' tables, data/, sound/, bin/maske.bin) and, until step 5 of the plan in
docs/TODO.md, the original data files amiga/data/... through amiga_load() (unpacked, tools/convert/amiga_data.py)."""
import os, sys, json, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # tools/assets/ -> project root
ASSETS = f'{ROOT}/port/assets'
sys.path.insert(0, f'{ROOT}/tools/convert')
from amiga_data import load as amiga_load   # amiga_load('Gfx/BackPic1'): amiga/data/Gfx/BackPic1, unpacked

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
