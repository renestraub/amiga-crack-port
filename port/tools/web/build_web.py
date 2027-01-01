#!/usr/bin/env python3
"""Build the HTML version: port/web (page sources) + build/assets -> build/web, complete and ready to serve or publish.
    <page>/*.html + *.js   the page source split into HTML shell + asset loader and the page code
    assets/<component>/    copies of the files named in build/assets/<component>/manifest.json
    coconut/coconut_standalone.html   the coconut game as one file, opens from file:// without a server
    app/index.html, app/crack.wasm   the web version on the C core (port/web/app/crack.c + port/core, WebAssembly) and
                           the data files it fetches (assets/<screen>/bin/*.bin, stages, sounds, the music file)
    version.txt            the build version (port/scripts/version.sh); the copied pages get it for @CRACK_VERSION@
    favicon-32.png, favicon-64.png, apple-touch-icon.png   the icons (build/work/icons, made from art/icon.png by
                           tools/assets/make_icons.py with the assets); every page gets the links to them (put())
Plain Python, no packages (the WebAssembly build: clang and wasm-ld from wasi-sdk in .buildtools/, see wasi_sdk()).
Files that do not belong to the build are removed from build/web.
--pages: also the site for GitHub Pages, build/pages (only the app; see the end of this file)."""
import os, sys, json, base64, hashlib, shutil, subprocess
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
SRC, OUT = f'{root}/port/web', f'{root}/build/web'
# the assets: build/assets, for the original version (CRACK_ORIGINAL=1) build/original/assets (tools/assets/assetlib.py)
ASSETS = f'{root}/build/original/assets' if os.environ.get('CRACK_ORIGINAL', '') not in ('', '0') else f'{root}/build/assets'
VERSION = subprocess.run([f'{root}/port/scripts/version.sh'], capture_output=True, text=True, check=True).stdout.strip()
PAGES = {'intro2': 'index', 'menu': 'index', 'game': 'game_demo', 'hiscore': 'index', 'coconut': 'index'}   # component: page name
made = set()
ICONS = ['favicon-32.png', 'favicon-64.png', 'apple-touch-icon.png']   # build/work/icons -> build/web/

def icon_links(rel):
    """the <link> lines for the icons at the top of build/web, relative to the page rel"""
    up = '../' * rel.count('/')
    return (f'<link rel="icon" type="image/png" sizes="32x32" href="{up}favicon-32.png">'
            f'<link rel="icon" type="image/png" sizes="64x64" href="{up}favicon-64.png">'
            f'<link rel="apple-touch-icon" href="{up}apple-touch-icon.png">')

def put(rel, data):
    """write build/web/<rel>, only if the content changed; a page gets the icon links after its </title>"""
    made.add(rel); path = f'{OUT}/{rel}'
    if isinstance(data, str): data = data.encode('utf-8')
    if rel.endswith('.html') and b'</title>' in data and b'rel="icon"' not in data:
        data = data.replace(b'</title>', b'</title>' + icon_links(rel).encode(), 1)
    if os.path.exists(path):
        with open(path, 'rb') as f:
            if f.read() == data: return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f: f.write(data)

def read(path):
    with open(path, encoding='utf-8') as f: return f.read()

def asset(path):
    with open(f'{ASSETS}/{path}', 'rb') as f: return f.read()

def source(component):
    """page source split into (html before the script, page code, html after it)"""
    t = read(f'{SRC}/{component}/{PAGES[component]}.html')
    i = t.rindex('<script>'); j = t.index('</script>', i)
    return t[:i], t[i + 8:j].lstrip('\n'), t[j + 9:]

def page(component):
    name = PAGES[component]; head, js, tail = source(component)
    manifest = json.loads(read(f'{ASSETS}/{component}/manifest.json'))
    for key, kind, path in manifest: put(f'assets/{path}', asset(path))
    man = ',\n'.join('  ' + json.dumps([key, kind, f'../assets/{path}']) for key, kind, path in manifest)
    loader = f'''<script>
// asset loader: fetches the files below into ASSET (key.sub = nested), then starts {name}.js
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
  }}catch(e){{ document.body.insertAdjacentHTML('afterbegin','<pre style="color:#f88">Asset loading failed ('+e.message+').\\nServe the web folder over http: make web-run</pre>'); throw e; }}
  const s=document.createElement('script'); s.src='{name}.js?'+V; document.body.appendChild(s);
}})();
</script>'''
    put(f'{component}/{name}.js', js)
    put(f'{component}/{name}.html', head + loader + tail)

def coconut_standalone():
    head, js, tail = source('coconut')
    def value(kind, path):
        if kind == 'json': return asset(path).decode('utf-8').strip()
        b64 = base64.b64encode(asset(path)).decode()
        return f'Uint8Array.from(atob("{b64}"),c=>c.charCodeAt(0))' if kind == 'bin' else f'"data:image/png;base64,{b64}"'
    items = ',\n'.join(f'  {key}:{value(kind, path)}' for key, kind, path in json.loads(read(f'{ASSETS}/coconut/manifest.json')))
    put('coconut/coconut_standalone.html', f'''{head}<script>
// assets inlined (generated by port/tools/web/build_web.py)
window.ASSET={{
{items}
}};
</script>
<script>
{js}</script>{tail}''')

CORE = ['cg_game', 'cg_render', 'cg_intro2', 'cg_intro2_render', 'cg_menu', 'cg_menu_render', 'cg_info', 'cg_info_render',
        'cg_hiscore', 'cg_hiscore_render', 'cg_music', 'cg_mixer', 'cg_flow', 'cg_crt', 'cg_data']
APP_FILES = ([f'game/stages/Stage_{c}.raw' for c in 'ABCDE'] + ['game/bin/Bahn.raw', 'game/bin/enemy.bin',
             'game/bin/gfx.bin', 'intro2/bin/intro2.bin', 'menu/bin/menu.bin', 'hiscore/bin/hiscore.bin']
             + [f'game/sound/{n}.wav' for n in ('BallStein', 'BallHolz', 'BallStock', 'StockZerfall',
             'Harve', 'Schuss', 'ScoreSound', 'SpritePlopp', 'ClockTick')] + ['intro2/sound/music.bin', 'game/stages/Demo.raw',
             'game/stages/Start.raw'])   # = FILES of app/app.js

WASI_VERSION = '34.0'   # = port/scripts/wasi.sh

def wasi_sdk():
    """clang and wasm-ld of the pinned wasi-sdk (installed by make setup / port/scripts/wasi.sh), None when missing"""
    d = f'{root}/.buildtools/wasi-sdk-{WASI_VERSION}/bin'
    ok = all(os.access(f'{d}/{t}', os.X_OK) for t in ('clang', 'wasm-ld'))
    return (f'{d}/clang', f'{d}/wasm-ld') if ok else None

def app():
    """the web version on the C core: the C sources compiled for wasm32 (no C library: -mbulk-memory turns the memory
    copies into WebAssembly instructions; -ffp-contract=off: the same floating point as the desktop / iOS apps)"""
    tools, work = wasi_sdk(), f'{root}/build/work/wasm'
    if not tools:
        print(f'app: wasi-sdk {WASI_VERSION} missing (make setup): the WebAssembly version is not built'); return
    cc, ld = tools
    os.makedirs(work, exist_ok=True)
    objs = []
    for src in [f'{root}/port/core/{c}.c' for c in CORE] + [f'{SRC}/app/crack.c']:
        o = f'{work}/{os.path.basename(src)[:-2]}.o'
        subprocess.run([cc, '--target=wasm32', '-O2', '-std=c99', '-ffp-contract=off', '-mbulk-memory', '-nostdlib',
                        '-Wall', '-Wextra', '-Werror', f'-I{root}/port/core', f'-DCRACK_VERSION="{VERSION}"', '-c', src, '-o', o], check=True)
        objs.append(o)
    subprocess.run([ld, '--no-entry', '-z', 'stack-size=262144', '--initial-memory=8388608', '-o', f'{work}/crack.wasm'] + objs, check=True)
    with open(f'{work}/crack.wasm', 'rb') as h: put('app/crack.wasm', h.read())
    for path in APP_FILES: put(f'assets/{path}', asset(path))

for c in PAGES: page(c)
app()
coconut_standalone()
sources = {f'{c}/{n}.html' for c, n in PAGES.items()}
for d, _, files in os.walk(SRC):   # everything else in port/web is copied as it is
    for f in files:
        rel = os.path.relpath(f'{d}/{f}', SRC).replace(os.sep, '/')
        if rel not in sources and not f.startswith('.') and not f.endswith(('.c', '.py', '.pyc')):   # app: crack.c, test_wasm.py
            with open(f'{d}/{f}', 'rb') as h: data = h.read()
            if f.endswith(('.html', '.js')): data = data.replace(b'@CRACK_VERSION@', VERSION.encode())   # app.js too
            put(rel, data)
put('version.txt', VERSION + '\n')
for f in ICONS:
    if os.path.exists(f'{root}/build/work/icons/{f}'):
        with open(f'{root}/build/work/icons/{f}', 'rb') as h: put(f, h.read())
    else:
        print(f'build/work/icons/{f} missing (port/scripts/web.sh --assets makes it): no icon')
for d, _, files in os.walk(OUT, topdown=False):   # left over from an earlier build
    for f in files:
        if os.path.relpath(f'{d}/{f}', OUT).replace(os.sep, '/') not in made: os.remove(f'{d}/{f}')
    if d != OUT and not os.listdir(d): os.rmdir(d)
print(f'build/web: {len(made)} files')

# --pages: the site for GitHub Pages (.github/workflows/pages.yml) in build/pages: only the app (app/index.html,
# app/crack.wasm, the data files it fetches), version.txt and privacy.html, no HTML reference pages; the site's root forwards to
# app/ (keeping ?start=... and the other parameters). Relative URLs only: the site lives below
# https://<owner>.github.io/<repo>/. .nojekyll: the files are served as they are.
if '--pages' in sys.argv:
    SITE = f'{root}/build/pages'
    if 'app/crack.wasm' not in made: raise SystemExit('--pages: the app was not built (wasi-sdk missing? make setup)')
    shutil.rmtree(SITE, ignore_errors=True)
    for rel in ['app/index.html', 'app/app.js', 'app/audio.js', 'app/app.css', 'app/crack.wasm', 'version.txt'] + [f for f in ICONS if f in made] + [f'assets/{p}' for p in APP_FILES]:
        os.makedirs(os.path.dirname(f'{SITE}/{rel}'), exist_ok=True)
        shutil.copyfile(f'{OUT}/{rel}', f'{SITE}/{rel}')
    # the forwarding page: its one script and style allowed by their hashes (code review 2026-12-26 L16)
    script = "location.replace('app/' + location.search + location.hash);"
    style = 'body { background: #000; color: #ccc; font-family: sans-serif; } a { color: #fff; }'
    sha = lambda t: "'sha256-" + base64.b64encode(hashlib.sha256(t.encode()).digest()).decode() + "'"
    csp = f"default-src 'none'; script-src {sha(script)}; style-src {sha(style)}; img-src 'self'; base-uri 'none'; form-action 'none'"
    with open(f'{SITE}/index.html', 'w', encoding='utf-8') as h:
        h.write(f'''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="{csp}">
<title>Crack {VERSION}</title>{icon_links('index.html')}
<meta http-equiv="refresh" content="0; url=app/">
<script>{script}</script>
<style>{style}</style>
</head>
<body><p><a href="app/">Crack {VERSION}: play</a></p></body>
</html>
''')
    shutil.copyfile(f'{SRC}/privacy.html', f'{SITE}/privacy.html') # the apps' privacy policy (App Store Connect's URL)
    open(f'{SITE}/.nojekyll', 'w').close()
    n = sum(len(fs) for _, _, fs in os.walk(SITE))
    print(f'build/pages: {n} files (the app for GitHub Pages)')
