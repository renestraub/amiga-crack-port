#!/usr/bin/env python3
"""Build the assets of intro 2 (build/assets/intro2) from decoded Intro2 assets + the tables of intro2.S (converted/tables/intro2.json).
Needs: converted/gfx/{Intro2_Gfx,Intro2_Gfx2,HiBobs}.png, converted/bin/maske.bin, converted/bin/Music.bin,
converted/sound/music_song{A,B}.mp3 (or their edited copies in custom/)."""
import io,json,os,sys
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__))))
from assetlib import Assets, gfx_bytes, src, ORIGINAL
from PIL import Image
def png(img):
    b=io.BytesIO(); img.save(b,'PNG',optimize=True); return b.getvalue()
# ---- tables of intro2.S (converted/tables/intro2.json, tools/convert/extract_tables.py): Herby's animation
# sequences and moves (JSON keys are strings: back to the numbers 1..4), the scroller text, the font
T2=json.load(open(src('tables/intro2.json')))
seq={int(k):v for k,v in T2['seq'].items()}
mov={int(k):v for k,v in T2['mov'].items()}
text,font=T2['text'],T2['font']
# v2 (René 2026-12-25): lines cut from the scroller: "A PROGRAM BY", the publisher's name and the empty line after them
# (the text starts with PROGRAMMING:), and both "M.GRIMMER" lines (GRAPHIC:, CONCEPT:). The scroller ticks once per
# frame from counter 900 (cg_intro2.c print_tick): a letter takes 2 ticks, a stop -1 n 2 + n, so the cut lines take
# 36 + 42 + 36 + 42 + 36 = 192 and 2 x (36 + 42) = 156 ticks, 348 in all. Then each contributor's name stands 1 s
# (NAME_WAIT; the original 40 frames, the headings ending in ':' keep 40; HERBIE STONE: HERBIE_WAIT below): 10 names x
# 10 = 100 ticks more. STARRING comes 248 frames earlier, and so does Herby 5's walk (cg_intro2.c WALK_START = 2700 -
# 348 + 100; checked below). For the HTML reference (tables.json) and the C form alike; the original version too.
NAME_WAIT = 50   # frames (1 s)
WALK_SHIFT = -348 + 100   # = cg_intro2.c WALK_START - 2700
def txt(a): return bytes(c for c in a if c > 0).decode()
def starring_at(t):   # the counter at which STARRING: has scrolled in (cg_intro2.c print_tick from counter 900)
    timer = tcnt = tp = 0; s = ''
    for k in range(6000):
        if timer > 0: timer -= 1; continue
        tcnt += 1
        if tcnt <= 1: continue
        tcnt = 0
        if t[tp] == 0: tp = 0
        if t[tp] == -1: timer = t[tp + 1]; tp += 2; continue
        s += chr(t[tp]); tp += 1
        if s.endswith('STARRING:'): return 900 + k
t0 = list(text)
assert txt(text[:18])=='  A PROGRAM BY    ' and text[18:20]==[-1,40] and txt(text[20:38]).endswith('SWITZERLAND ') \
    and text[38:40]==[-1,40] and txt(text[40:58])==' '*18, text[:60]
text=text[58:]
GRIMMER=list(b'    M.GRIMMER     ')+[-1,40]
at=[k for k in range(len(text)) if text[k:k+20]==GRIMMER]
assert len(at)==2, at
for k in reversed(at): del text[k:k+20]
names = 0
for k in range(18, len(text) - 1):
    if text[k] == -1 and text[k + 1] == 40:
        line = txt(text[k - 18:k]).strip()
        if not line.endswith(':'):
            text[k + 1] = NAME_WAIT; names += 1
assert names == 10, names
assert starring_at(text) - starring_at(t0) == WALK_SHIFT, (starring_at(t0), starring_at(text))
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
# ---- music: the original file for the C core's player, the MP3s for the HTML pages (made by make converted,
# tools/convert/encode_music.py)
MUSIC=src('bin/Music.bin')
audA,audB=(open(src(f'sound/{n}.mp3'),'rb').read() for n in ('music_songA','music_songB'))
P=Assets('intro2')
P.png('bg',png(bg),'background.png'); P.png('stone',png(st),'stone.png'); P.png('bobs',png(sheet),'herby_sheet.png')
P.mp3('musicA',audA,'music_songA.mp3'); P.mp3('musicB',audB,'music_songB.mp3')
# the original music file (player + songs, absolute for $20000) for the C player of the desktop / iOS / web mixer (port/core/cg_mixer.c)
# (port/core/cg_music.c); not in the manifest: the HTML page plays the MP3s
P._w('sound','music.bin',open(MUSIC,'rb').read())
P.json('tables',dict(pal=pal,mask=list(mk),font=font,text=text,seq=seq,mov=mov),'tables.json')
# v2: the sky gradient (colour 29, blue) softened as the hall of fame's (item 55): a ramp through the middle of each
# step of the original copper list's waits; per line colour 29 = the shade below, 30 = the one above (copper events
# where they change). The sky pixels of art/intro2_pic.png are dithered between the two (8 x 8 Bayer, baked in,
# art/README.md). The HTML reference keeps the original picture and steps.
SKY_STEPS=[(0,15),(0x40,14),(0x58,13),(0x60,12),(0x70,11),(0x80,10),(0x90,9),(0xa0,8),(0xb0,7),(0xc0,6),(0xd0,5),(0xe0,3)]
SKY_TOP, SKY_ROWS = 56, 225   # raster line of picture row 0; rows of the ramp
def sky_events():
    """[(raster line, colour 29, colour 30)]"""
    val=[next(v for l,v in reversed(SKY_STEPS) if SKY_TOP+y>=l) for y in range(SKY_ROWS)]
    keys,a=[],0
    for y in range(1,SKY_ROWS+1):
        if y==SKY_ROWS or val[y]!=val[a]: keys.append(((a+y-1)/2,val[a])); a=y
    def ramp(y):
        if y<=keys[0][0]: return keys[0][1]
        for (y0,c0),(y1,c1) in zip(keys,keys[1:]):
            if y0<=y<=y1: return c0+(c1-c0)*(y-y0)/(y1-y0)
        return keys[-1][1]
    out=[]
    for y in range(SKY_ROWS):
        lo=int(ramp(y))
        if not out or out[-1][1]!=lo: out.append((SKY_TOP+y,lo,min(15,lo+1)))
    return out
pic=Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/intro2_pic.png'))
assert pic.mode=='P' and pic.size==(320,230), 'art/intro2_pic.png: an indexed PNG of 320 x 230'
pic=pic.tobytes()
assert max(pic)<32, 'art/intro2_pic.png: colours 0..31 only'
P._w('bin','bg.bin',pic)                                                   # for the Amiga block, as sky.bin
# for the C core's intro 2 renderer (port/core/cg_intro2_render.c), not in the manifest: 0 anim (per Herby 1..3 count +
# animation sequence, per Herby 1..4 count + move list; big-endian words, the Amiga block's layout), 1 scroll (count + the
# scroller text), 2 font, 3 scroller mask 20 x 18, 4 palette 32 x R, G, B, 5 picture 320 x 230, 6 stone 144 x 36,
# 7 Herby sheet 1600 x 72 (colour index + 0x80 where drawn), 8 sky (count + line, colour 29, colour 30); v2: 5 is
# art/intro2_pic.png
import struct
from assetlib import cgfx
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
anim=b''.join(w16([len(seq[k])]+seq[k]) for k in (1,2,3))+b''.join(w16([len(mov[k])]+mov[k]) for k in (1,2,3,4))
# v2 (René 2026-12-23): Herby 5 walks through the picture with "STARRING: HERBIE STONE" (cg_intro2.c WALK_START): the
# Herbies' walk (1 px per frame, an image every 4 frames) from x 320 straight to 610, then Herby 2's jump (its -2 path
# from x 611 on) and the jump images 19..22. Appended as sequence 5 and move list 5 after the four move lists; empty in
# the original version (no walker).
if ORIGINAL: seq5, mov5 = [], []
else:
    seq5 = list(range(13)) * 5 + list(range(7)) + [19, 20, 21] + [22] * 9 + [-2, -3]   # 72 walk images = 288 frames
    mov5 = [320, 104, 610, 104] + mov[2][mov[2].index(-2):]
    assert mov5[4:7] == [-2, 611, 103] and mov5[-2:] == [0, 0], mov5[:10]
anim += w16([len(seq5)] + seq5) + w16([len(mov5)] + mov5)
def masked(im):
    d=im.tobytes()   # RGBA
    return bytes((d[i]|0x80) if d[i+3]>127 else d[i] for i in range(0,len(d),4))
# v2 (René 2026-12-23): "STARRING: HERBIE STONE" stays longer: the scroller's stop after it (the text's last one,
# -1 80 = 1.6 s) becomes HERBIE_WAIT frames, the time a Herby walks through the picture (TODO.md). The HTML reference
# (tables.json above) and the original version keep 80.
HERBIE_WAIT = 250   # frames (5 s): longer than Herby 5's walk; the intro ends while it stands (cg_intro2.c WALK_GONE)
STARRING_WAIT = 100   # frames (2 s); cg_intro2.c WALK_START follows it
ctext = list(text)
if not ORIGINAL:
    i = max(k for k in range(len(ctext) - 1) if ctext[k] == -1)   # the last stop: after HERBIE STONE
    assert ctext[i + 1] == 80 and bytes(c for c in ctext[i - 17:i] if c > 0).decode().strip() == 'HERBIE STONE', ctext[i - 17:i + 2]
    ctext[i + 1] = HERBIE_WAIT
    # René 2026-12-23: "STARRING:" stands longer too: the stop before it (-1 40 = 0.8 s) becomes STARRING_WAIT frames
    j = max(k for k in range(i - 1) if ctext[k] == -1)
    assert ctext[j + 1] == 40 and bytes(c for c in ctext[j - 14:j] if c > 0).decode().strip() == 'STARRING:', ctext[j - 14:j + 2]
    ctext[j + 1] = STARRING_WAIT
sky=sky_events()
skyb=w16([len(sky)]+[v for e in sky for v in e])
P._w('bin','sky.bin',skyb)
P._w('bin','intro2.bin',cgfx([anim,w16([len(ctext)]+ctext),bytes(font),bytes(mk),bytes(c for p_ in pal for c in p_),
                              pic,st.tobytes()[0::3],masked(sheet),skyb]))
print('written',P.write())
