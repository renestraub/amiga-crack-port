#!/usr/bin/env python3
"""Build web/menu/index.html + main.js + assets/ from converted/disk/Crack/MenuGfx.dec, menu_copper.json and the Font data."""
import os, sys, json, io, numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from webassets import Page
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
m=f'{root}/converted/data'
dec=open(f'{root}/converted/disk/Crack/MenuGfx.dec','rb').read()
H,PL=256,40*256
planes=[np.unpackbits(np.frombuffer(dec[i*PL:(i+1)*PL],np.uint8)).reshape(H,320) for i in range(5)]
idx=sum(planes[i].astype(np.uint8)<<i for i in range(5))
b=io.BytesIO(); Image.fromarray(idx,'L').save(b,'PNG',optimize=True)
cop=json.load(open(f'{m}/menu_copper.json'))
ev=[{'line':e['line'],'reg':e['reg'],'color':e['color'],'label':e['label']} for e in cop['copper_events']]
t=open(f'{root}/port/templates/menu_template.html').read()
P=Page(f'{root}/port/web/menu')
P.png('pic',b.getvalue(),'menu_index.png'); P.json('palette',cop['palette'],'palette.json'); P.json('copper',ev,'copper.json')
P.bin('font',open(f'{m}/font.bin','rb').read(),'font.bin')
print(P.write(t))
