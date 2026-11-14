#!/usr/bin/env python3
"""Generate web/intro1/index.html (self-contained) from the decoded Intro1 assets + data tables in src/intro1.S."""
import sys,os,re,base64,io,json
sys.path.insert(0,os.path.dirname(__file__))
from PIL import Image
def b64(img):
    b=io.BytesIO();img.save(b,'PNG',optimize=True);return base64.b64encode(b.getvalue()).decode()
src=open('src/intro1.S',encoding='latin-1').read().replace('\r','')
def hexw(s):return [int(x.lstrip('$'),16) for x in re.findall(r'\$[0-9A-Fa-f]+',s)]
# --- tables from source
o1=[hexw(l) for l in re.search(r'^o1:(.*?)\n\n',src,re.S|re.M).group(1).replace('dc.w','').replace('\t','').strip().split('\n')]
o1=[ [int(x,16) for x in re.findall(r'\$?([0-9a-fA-F]{3})',l)] for l in re.search(r'^o1:(.*?)\n\n',src,re.S|re.M).group(1).split('\n') if 'dc.w' in l or l.strip().startswith('$')]
c5=[[int(x,16) for x in re.findall(r'\$([0-9a-fA-F]{3})',l)] for l in re.search(r'^c5:(.*?)Starlist',src,re.S|re.M).group(1).split('\n') if 'dc.w' in l]
star=[tuple(map(int,re.findall(r'\d+',l))) for l in re.search(r'^Starlist:(.*?)StList',src,re.S|re.M).group(1).split('\n') if 'dc.w' in l][:-1]
stern=[]
for i in range(8):
    blk=re.search(rf'^stern{i}:(.*?)(?=^stern{i+1}:|^\S)',src,re.S|re.M|re.I)
    words=[int(x,16) for x in re.findall(r'\$([0-9A-Fa-f]{4})',blk.group(1))]
    stern.append([words[k] for k in range(0,50,2)])   # plane A word per line (A==B in all tables)
print('o1 rows',len(o1),'c5 rows',len(c5),'stars',len(star),'stern',[len(s) for s in stern])
# --- images (index-coded)
def c(v):return ((v>>8&15)*17,(v>>4&15)*17,(v&15)*17)
d=open('adf_extract/Crack/Intro1_Gfx.dec','rb').read()
page=Image.new('RGB',(512,230));px=page.load()
for y in range(230):
    for x in range(512):
        v=0
        for p in range(5): v|=((d[p*64*230+y*64+x//8]>>(7-x%8))&1)<<p
        px[x,y]=(v,v,v)
b=open('adf_extract/Crack/Intro1_Bobs.dec','rb').read()
def bob(buf,w,h):
    wb=w//8;pl=wb*h;im=Image.new('RGBA',(w,h));q=im.load()
    for y in range(h):
        for x in range(w):
            v=0
            for p in range(5):v|=((buf[p*pl+y*wb+x//8]>>(7-x%8))&1)<<p
            m=(buf[5*pl+y*wb+x//8]>>(7-x%8))&1
            q[x,y]=(v,v,v,255) if m else (0,0,0,0)
    return im
logo=bob(b[:6600],176,50)
sheet=Image.new('RGBA',(96*16,72))
for i in range(16): sheet.paste(bob(b[6600+i*5184:6600+(i+1)*5184],96,72),(i*96,0))
data=dict(page=b64(page),herby=b64(sheet),logo=b64(logo),o1=o1,c5=c5,stars=star,stern=stern)
tpl=open('tools/intro1_template.html',encoding='utf-8').read()
html=tpl.replace('/*DATA*/null',json.dumps(data))
os.makedirs('web/intro1',exist_ok=True)
open('web/intro1/index.html','w',encoding='utf-8').write(html)
print('written',len(html)//1024,'KB')
