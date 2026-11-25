"""Shared helper of the make_*_web.py generators: writes a page as
    <page>.html   small shell + asset loader
    <page>.js     the page code (the template's <script> body, placeholders resolved)
    assets/       data/*.json, img/*.png, sound/*.wav|mp3, bin/*.bin|*.raw  (one file per former embedded blob)
so code, data, images and sounds are tracked separately.  The loader fetches the assets (cache: no-store),
fills the global `ASSET` object and then starts the page code.  Needs an http server (python3 -m http.server -d web)."""
import os, json, re

def strip_jsonc(text):
    """JSONC -> JSON: removes // line comments and /* block comments */ (string aware) and trailing commas.
    Source data files with comments are *.jsonc; what goes into web/ is always plain JSON (browsers' JSON.parse has no comments)."""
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

class Page:
    def __init__(self, outdir, name='index'):
        self.outdir, self.name, self.manifest = outdir, name, []
        os.makedirs(f'{outdir}/assets', exist_ok=True)
    def _w(self, sub, fn, data):
        os.makedirs(f'{self.outdir}/assets/{sub}', exist_ok=True)
        path = f'{self.outdir}/assets/{sub}/{fn}'
        if not (fn.endswith('.png') and same_png(path, data)):   # keep a PNG whose pixels did not change (other Pillow
            with open(path, 'wb') as f: f.write(data)            # versions compress differently: no meaningless diffs)
        return f'assets/{sub}/{fn}'
    def json(self, key, obj, fn=None, raw=None):
        """raw = already serialised JSON(C) text (comments are stripped, the rest is written unchanged)."""
        txt = strip_jsonc(raw) if raw is not None else dump_json(obj)
        self.manifest.append([key, 'json', self._w('data', fn or key + '.json', txt.encode('utf-8'))])
    def png(self, key, data, fn=None):  self.manifest.append([key, 'url', self._w('img', fn or key + '.png', data)])
    def mp3(self, key, data, fn=None):  self.manifest.append([key, 'url', self._w('sound', fn or key + '.mp3', data)])
    def bin(self, key, data, fn, sub='bin'): self.manifest.append([key, 'bin', self._w(sub, fn, data)])
    def write(self, template):
        """template: full HTML text with one <script>...</script> at the end"""
        i = template.rindex('<script>'); j = template.index('</script>', i)
        head, js, tail = template[:i], template[i + 8:j], template[j + 9:]
        js = js.lstrip('\n')
        open(f'{self.outdir}/{self.name}.js', 'w', encoding='utf-8').write(js)
        man = ',\n'.join('  ' + json.dumps(m) for m in self.manifest)
        loader = f'''<script>
// asset loader: fetches the files below into ASSET (key.sub = nested), then starts {self.name}.js
(async()=>{{
  const V=Date.now(), MAN=[
{man}
  ];
  window.ASSET={{}};
  try{{
    await Promise.all(MAN.map(async([key,kind,path])=>{{
      const r=await fetch(path+'?'+V,{{cache:'no-store'}}); if(!r.ok) throw new Error(path+': HTTP '+r.status);
      const v=kind==='json'?await r.json():kind==='bin'?new Uint8Array(await r.arrayBuffer()):URL.createObjectURL(await r.blob());
      const k=key.split('.'); let o=ASSET; while(k.length>1){{ const p=k.shift(); o=o[p]||(o[p]={{}}); }} o[k[0]]=v;
    }}));
  }}catch(e){{ document.body.insertAdjacentHTML('afterbegin','<pre style="color:#f88">Asset loading failed ('+e.message+').\\nServe the web folder over http: python3 -m http.server -d web</pre>'); throw e; }}
  const s=document.createElement('script'); s.src='{self.name}.js?'+V; document.body.appendChild(s);
}})();
</script>'''
        html = head + loader + tail
        open(f'{self.outdir}/{self.name}.html', 'w', encoding='utf-8').write(html)
        return len(html), len(js)
