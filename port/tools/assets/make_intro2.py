#!/usr/bin/env python3
"""Build port/assets/intro2/ from decoded Intro2 assets + tables in amiga/source/intro2.S.
Needs: converted/disk/Crack/{Intro2_Gfx.raw,Intro2_Gfx2.raw,HiBobs.dec}, amiga/source/maske, and, only when the music changes, converted/disk/Crack/Music.raw with machine68k and ffmpeg."""
import re,io,json,os,subprocess,sys,hashlib,shutil,importlib.util
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__))))
from assetlib import Assets, ASSETS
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
mk=open('amiga/source/maske','rb').read()[:360]
# ---- music: the two MP3s are rendered (original player in a 68000 emulator) and encoded only when their sources
# changed, because every encoding gives a different file. music.sha256 = hash of the sources they were made from.
MUSIC,RENDER='converted/disk/Crack/Music.raw','port/tools/convert/render_music.py'
SONGS={'music_songA':('A','96k'),'music_songB':('B','64k')}
OUT=f'{ASSETS}/intro2/sound'; STAMP=f'{ASSETS}/intro2/music.sha256'
h=hashlib.sha256(open(MUSIC,'rb').read()+open(RENDER,'rb').read().replace(b'\r\n',b'\n')+repr(SONGS).encode()).hexdigest()
have=open(STAMP).read().strip() if os.path.exists(STAMP) else ''
if have!=h or not all(os.path.exists(f'{OUT}/{n}.mp3') for n in SONGS):
    if not shutil.which('ffmpeg'): sys.exit('the music changed: encoding it needs ffmpeg (brew install ffmpeg)')
    if importlib.util.find_spec('machine68k') is None: sys.exit(f'the music changed: rendering it needs machine68k ({sys.executable} -m pip install machine68k==0.5.2)')
    os.makedirs('build/work/audio',exist_ok=True); os.makedirs(OUT,exist_ok=True)
    for n,(mode,br) in SONGS.items():
        wav,mp3=f'build/work/audio/{n}.wav',f'build/work/audio/{n}.mp3'
        subprocess.run([sys.executable,'-I',RENDER,MUSIC,wav,'20000',mode],check=True)
        subprocess.run(['ffmpeg','-loglevel','error','-y','-i',wav,'-b:a',br,'-ac','2',mp3],check=True)
    for n in SONGS: shutil.copyfile(f'build/work/audio/{n}.mp3',f'{OUT}/{n}.mp3')
    open(STAMP,'w').write(h+'\n')
audA,audB=(open(f'{OUT}/{n}.mp3','rb').read() for n in SONGS)
P=Assets('intro2')
P.png('bg',png(bg),'background.png'); P.png('stone',png(st),'stone.png'); P.png('bobs',png(sheet),'herby_sheet.png')
P.mp3('musicA',audA,'music_songA.mp3'); P.mp3('musicB',audB,'music_songB.mp3')
# the original music file (player + songs, absolute for $20000) for the C player of the desktop / iOS / web mixer (port/core/cg_mixer.c)
# (port/core/cg_music.c); not in the manifest: the HTML page plays the MP3s
P._w('sound','music.bin',open(MUSIC,'rb').read())
P.json('tables',dict(pal=pal,mask=list(mk),font=font,text=text,seq=seq,mov=mov),'tables.json')
# for the C core's intro 2 renderer (port/core/cg_intro2_render.c), not in the manifest: 0 anim (per Herby 1..3 count +
# animation sequence, per Herby 1..4 count + move list; big-endian words, the Amiga block's layout), 1 scroll (count + the
# scroller text), 2 font, 3 scroller mask 20 x 18, 4 palette 32 x R, G, B, 5 picture 320 x 230, 6 stone 144 x 36,
# 7 Herby sheet 1600 x 72 (colour index + 0x80 where drawn)
import struct
from assetlib import cgfx
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
anim=b''.join(w16([len(seq[k])]+seq[k]) for k in (1,2,3))+b''.join(w16([len(mov[k])]+mov[k]) for k in (1,2,3,4))
def masked(im):
    d=im.tobytes()   # RGBA
    return bytes((d[i]|0x80) if d[i+3]>127 else d[i] for i in range(0,len(d),4))
P._w('bin','intro2.bin',cgfx([anim,w16([len(text)]+text),bytes(font),bytes(mk),bytes(c for p_ in pal for c in p_),
                              bg.tobytes()[0::3],st.tobytes()[0::3],masked(sheet)]))
print('written',P.write())
