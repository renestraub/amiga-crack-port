#!/usr/bin/env python3
"""Build port/assets/intro2/ from decoded Intro2 assets + the tables of intro2.S (converted/tables/intro2.json).
Needs: converted/gfx/{Intro2_Gfx,Intro2_Gfx2,HiBobs}.png, converted/bin/maske.bin, converted/bin/Music.bin (and, only
when the music changes, machine68k and ffmpeg)."""
import re,io,json,os,subprocess,sys,hashlib,shutil,importlib.util
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__))))
from assetlib import Assets, ASSETS, ROOT, gfx_bytes, src
from PIL import Image
def png(img):
    b=io.BytesIO(); img.save(b,'PNG',optimize=True); return b.getvalue()
# ---- tables of intro2.S (converted/tables/intro2.json, tools/convert/extract_tables.py): Herby's animation
# sequences and moves (JSON keys are strings: back to the numbers 1..4), the scroller text, the font
T2=json.load(open(src('tables/intro2.json')))
seq={int(k):v for k,v in T2['seq'].items()}
mov={int(k):v for k,v in T2['mov'].items()}
text,font=T2['text'],T2['font']
print({k:len(v) for k,v in seq.items()},{k:len(v) for k,v in mov.items()})
print('text',len(text),'font chars',len(font)//10)
# ---- images
g=gfx_bytes('Intro2_Gfx')
pal=[((v>>8&15)*17,(v>>4&15)*17,(v&15)*17) for v in [int.from_bytes(g[46000+2*i:46002+2*i],'big') for i in range(32)]]
bg=Image.new('RGB',(320,230)); q=bg.load()
for y in range(230):
    for x in range(320):
        v=0
        for p in range(5): v|=((g[p*9200+y*40+x//8]>>(7-x%8))&1)<<p
        q[x,y]=(v,0,0)
s=gfx_bytes('Intro2_Gfx2')
st=Image.new('RGB',(144,36)); q=st.load()
for y in range(36):
    for x in range(144):
        v=0
        for p in range(5): v|=((s[p*648+y*18+x//8]>>(7-x%8))&1)<<p
        q[x,y]=(v,0,0)
hb=gfx_bytes('HiBobs')
sheet=Image.new('RGBA',(64*25,72)); q=sheet.load()
for f in range(25):
    d=hb[f*3456:(f+1)*3456]
    for y in range(72):
        for x in range(64):
            v=0
            for p in range(5): v|=((d[p*576+y*8+x//8]>>(7-x%8))&1)<<p
            m=(d[5*576+y*8+x//8]>>(7-x%8))&1
            q[f*64+x,y]=(v,0,0,255 if m else 0)
mk=open(src('bin/maske.bin'),'rb').read()   # the scroller mask (amiga/source/maske, 360 bytes)
# ---- music: the two MP3s are rendered (original player in a 68000 emulator) and encoded only when their sources
# changed, because every encoding gives a different file. music.sha256 = hash of the sources they were made from.
MUSIC,RENDER=src('bin/Music.bin'),'tools/convert/render_music.py'
SONGS={'music_songA':('A','96k'),'music_songB':('B','64k')}
OUT=f'{ASSETS}/intro2/sound'; STAMP=f'{ASSETS}/intro2/music.sha256'
h=hashlib.sha256(open(MUSIC,'rb').read()+open(RENDER,'rb').read().replace(b'\r\n',b'\n')+repr(SONGS).encode()).hexdigest()
have=open(STAMP).read().strip() if os.path.exists(STAMP) else ''
COMMITTED=f'{ROOT}/port/assets/intro2'   # the original version (build/work/original/assets): the committed MP3s if
if have!=h and ASSETS!=f'{ROOT}/port/assets' and os.path.exists(f'{COMMITTED}/music.sha256') \
        and open(f'{COMMITTED}/music.sha256').read().strip()==h:   # they were made from the same music
    os.makedirs(OUT,exist_ok=True)
    for n in SONGS: shutil.copyfile(f'{COMMITTED}/sound/{n}.mp3',f'{OUT}/{n}.mp3')
    open(STAMP,'w').write(h+'\n'); have=h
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
