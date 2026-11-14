#!/usr/bin/env python3
"""Build web/menu/index.html (self-contained) from adf_extract/Crack/MenuGfx.dec, menu_copper.json and the Font data."""
import os, json, base64, io, numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
m=f'{root}/assets/game/menu'
dec=open(f'{root}/adf_extract/Crack/MenuGfx.dec','rb').read()
H,PL=256,40*256
planes=[np.unpackbits(np.frombuffer(dec[i*PL:(i+1)*PL],np.uint8)).reshape(H,320) for i in range(5)]
idx=sum(planes[i].astype(np.uint8)<<i for i in range(5))
b=io.BytesIO(); Image.fromarray(idx,'L').save(b,'PNG',optimize=True)
cop=json.load(open(f'{m}/menu_copper.json'))
ev=[{'line':e['line'],'reg':e['reg'],'color':e['color'],'label':e['label']} for e in cop['copper_events']]
t=open(f'{root}/tools/menu_template.html').read()
t=t.replace('__PIC__','data:image/png;base64,'+base64.b64encode(b.getvalue()).decode())
t=t.replace('__PAL__',json.dumps(cop['palette'])).replace('__COP__',json.dumps(ev))
t=t.replace('__FONT__',base64.b64encode(open(f'{m}/font.bin','rb').read()).decode())
os.makedirs(f'{root}/web/menu',exist_ok=True); open(f'{root}/web/menu/index.html','w').write(t)
print(len(t),'bytes')
