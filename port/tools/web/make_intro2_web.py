#!/usr/bin/env python3
"""Generate web/intro2/index.html (self-contained) from decoded Intro2 assets + tables in amiga/source/intro2.S.
Needs: converted/disk/Crack/{Intro2_Gfx.raw,Intro2_Gfx2.raw,HiBobs.dec}, amiga/data/Gfx/Maske, converted/sound/music/music_song{A,B}.mp3 (re-encoded with ffmpeg)."""
import re,io,json,os,subprocess,sys
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__))))
from webassets import Page
from PIL import Image
def png(img):
    b=io.BytesIO(); img.save(b,'PNG',optimize=True); return b.getvalue()
src=open('amiga/source/intro2.S',encoding='latin-1').read().replace('\r','')
# ---- tables from the source
def words(label,nxt):
    m=re.search(rf'^{label}:(.*?)(?=^{nxt}:|^bob\d:|^font:)',src,re.S|re.M)
    out=[]
    for l in m.group(1).split('\n'):
        l=l.split(';')[0]
        l=re.sub(r'\s\*.*$','',l)
        if 'dc.w' in l.lower():
            for t in l.lower().split('dc.w',1)[1].split(','):
                t=t.strip()
                if t: out.append(eval(t,{'d':360}))
    return out
seq={1:words('Animseq1','Animcoord1'),2:words('Animseq2','Animcoord2'),3:words('Animseq3','Animcoord3')}
mov={1:words('Animcoord1','bob2'),2:words('Animcoord2','bob3'),3:words('Animcoord3','Animseq3'),4:words('Animcoord4','font')}
print({k:len(v) for k,v in seq.items()},{k:len(v) for k,v in mov.items()})
# scroller text: list of ints (chars) and [-1,n] pauses, 0 terminated
tm=re.search(r'^text:(.*?)\n\n',src,re.S|re.M).group(1)
text=[]
for l in tm.split('\n'):
    l=re.sub(r'^\s*text:','',l); l=l.strip()
    l=re.sub(r'^dc\.b','',l,flags=re.I).strip()
    if not l: continue
    for m in re.finditer(r"'([^']*)'|(-?\d+)",l):
        if m.group(1) is not None: text+= [ord(c) for c in m.group(1)]
        else: text.append(int(m.group(2)))
assert text[-1]==0
# font (10 bytes per char, starts at ' ')
fm=re.search(r'^font:(.*?)^sourcemask:',src,re.S|re.M).group(1).split('\n')
font=[];i=0
def vals(l):
    l=l.split(';')[0]; l=re.sub(r'(?i)^\s*dc\.b','',l)
    return [int(t.strip().replace('$','0x'),0) for t in l.split(',') if t.strip()]
while i<len(fm):
    l=fm[i].strip()
    if l.upper().startswith('REPT'):
        n=int(l.split()[1]); body=[];i+=1
        while not fm[i].strip().upper().startswith('ENDR'): body+=vals(fm[i]); i+=1
        font+=body*n
    elif l.lower().startswith('dc.b'): font+=vals(l)
    i+=1
assert len(font)%10==0, len(font)
print('text',len(text),'font chars',len(font)//10)
# ---- images
g=open('converted/disk/Crack/Intro2_Gfx.raw','rb').read()
pal=[((v>>8&15)*17,(v>>4&15)*17,(v&15)*17) for v in [int.from_bytes(g[46000+2*i:46002+2*i],'big') for i in range(32)]]
bg=Image.new('RGB',(320,230)); q=bg.load()
for y in range(230):
    for x in range(320):
        v=0
        for p in range(5): v|=((g[p*9200+y*40+x//8]>>(7-x%8))&1)<<p
        q[x,y]=(v,0,0)
s=open('converted/disk/Crack/Intro2_Gfx2.raw','rb').read()
st=Image.new('RGB',(144,36)); q=st.load()
for y in range(36):
    for x in range(144):
        v=0
        for p in range(5): v|=((s[p*648+y*18+x//8]>>(7-x%8))&1)<<p
        q[x,y]=(v,0,0)
hb=open('converted/disk/Crack/HiBobs.dec','rb').read()
sheet=Image.new('RGBA',(64*25,72)); q=sheet.load()
for f in range(25):
    d=hb[f*3456:(f+1)*3456]
    for y in range(72):
        for x in range(64):
            v=0
            for p in range(5): v|=((d[p*576+y*8+x//8]>>(7-x%8))&1)<<p
            m=(d[5*576+y*8+x//8]>>(7-x%8))&1
            q[f*64+x,y]=(v,0,0,255 if m else 0)
mk=open('amiga/data/Gfx/Maske','rb').read()[:360]
# ---- audio (small mp3s)
os.makedirs('_backup/_tmp',exist_ok=True)
def mp3(name,br):
    out=f'_backup/_tmp/{name}_web.mp3'
    subprocess.run(['ffmpeg','-loglevel','error','-y','-i',f'converted/sound/music/{name}.wav','-b:a',br,'-ac','2',out],check=True)
    return open(out,'rb').read()
audA=mp3('music_songA','96k'); audB=mp3('music_songB','64k')
P=Page('port/web/intro2')
P.png('bg',png(bg),'background.png'); P.png('stone',png(st),'stone.png'); P.png('bobs',png(sheet),'herby_sheet.png')
P.mp3('musicA',audA,'music_songA.mp3'); P.mp3('musicB',audB,'music_songB.mp3')
P.json('tables',dict(pal=pal,mask=list(mk),font=font,text=text,seq=seq,mov=mov),'tables.json')
tpl=open('port/templates/intro2_template.html',encoding='utf-8').read()
topaz=[l for l in open('port/templates/intro1_template.html',encoding='utf-8') if l.startswith('const FONT')][0]
html=tpl.replace('/*TOPAZ*/',topaz)
print('written',P.write(html))
