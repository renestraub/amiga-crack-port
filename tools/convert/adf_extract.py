#!/usr/bin/env python3
"""Extract files from the Crack ADF disks (plain block layout, offsets from
_backup/disk1/game.S + boot.S) and decrunch the RLE-packed graphics.
usage: adf_extract.py <disk.adf> <out dir>   (on main called by extract_disk.py; v2 has no disk image and uses only decrunch,
for amiga_data.py)"""
import sys,os,csv
from PIL import Image
B=512
# name, start block, blocks, kind
TABLE=[('boot_block',0,2,'raw'),('Game_code',22,78,'raw'),('Editor_code',100,32,'raw'),
 ('Intro2_code',132,24,'raw'),('Intro1_code',156,11,'raw'),('CCNFx',176,8,'raw'),('CCNDigits',184,1,'raw'),
 ('Hiscore',185,3,'raw'),('Music',188,220,'raw'),('Constr_Pic',408,50,'raw'),('Intro2_Gfx2',458,10,'raw'),
 ('Intro2_Gfx',469,90,'raw'),('Intro1_Gfx',559,15,'raw'),('Intro1_Bobs',574,43,'raw'),('Bahn',617,10,'raw'),
 ('CCNGfx',627,96,'crunch:51200'),('CCNBobs',723,89,'raw'),('HiBobs',812,58,'raw'),('HiPic',871,37,'raw')]
TABLE+=[(f'BackPic{i+1}',910+46*i,46,'crunch:25284') for i in range(8)]
TABLE+=[('Back',1278,50,'crunch:40000'),('Rahmen',1328,36,'crunch:40000'),('MenuGfx',1364,79,'crunch:51264')]
TABLE+=[(f'Stage_{chr(65+i)}',1447+12*i,12,'raw') for i in range(15)]  # A..O, O ends at SoundFX
TABLE+=[('SoundFX',1627,132,'raw')]
def decrunch(buf,n):
    out=bytearray();i=0
    while len(out)<n and i<len(buf):
        b=buf[i]
        if b&0x80: out+=bytes([buf[i+1]])*(b&0x7f);i+=2
        else: out+=buf[i+1:i+1+b];i+=1+b
    return bytes(out[:n])
def pal(c): return [((v>>8&15)*17,(v>>4&15)*17,(v&15)*17) for v in [int.from_bytes(c[i:i+2],'big') for i in range(0,64,2)]]
GAME_PAL=os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),'converted/gfx/Back.png')
def game_pal():
    """the game screen's 32 colours (the released game, as in converted/gfx/Back.png), grey ramp without it"""
    if not os.path.exists(GAME_PAL): return [(i*8,)*3 for i in range(32)]
    p=Image.open(GAME_PAL).getpalette()
    return [tuple(p[i*3:i*3+3]) for i in range(32)]
def planar(data,w,h,planes,palette):
    pb=w//8*h;img=Image.new('RGB',(w,h));px=img.load()
    for y in range(h):
        for x in range(w):
            v=0
            for p in range(planes):
                o=p*pb+y*(w//8)+x//8
                if o<len(data): v|=((data[o]>>(7-x%8))&1)<<p
            px[x,y]=palette[v] if v<len(palette) else (v*8,)*3
    return img
def main(adf,out):
    d=open(adf,'rb').read();os.makedirs(out,exist_ok=True)
    rows=[];rahmen_pal=None
    for name,s,n,kind in TABLE:
        raw=d[s*B:(s+n)*B];open(f'{out}/{name}.raw','wb').write(raw)
        dec=None
        if kind.startswith('crunch'):
            dec=decrunch(raw,int(kind.split(':')[1]));open(f'{out}/{name}.dec','wb').write(dec)
        rows.append((name,s,n,s*B,len(raw),kind,len(dec) if dec else ''))
    # images
    gp=game_pal()
    def rd(n):return open(f'{out}/{n}.dec','rb').read()
    planar(rd('Rahmen'),320,200,5,gp).save(f'{out}/Rahmen.png')
    planar(rd('Back'),320,200,5,gp).save(f'{out}/Back.png')
    m=rd('MenuGfx');planar(m,320,256,5,pal(m[51200:51264])).save(f'{out}/MenuGfx.png')
    planar(rd('CCNGfx'),320,256,5,gp).save(f'{out}/CCNGfx.png')
    for i in range(1,9):
        b=rd(f'BackPic{i}');planar(b,208,194,5,pal(b[25220:25284])).save(f'{out}/BackPic{i}.png')
    with open(f'{out}/MAP.csv','w',newline='') as o:
        w=csv.writer(o);w.writerow(['name','block','blocks','byte_offset','raw_bytes','kind','decrunched_bytes']);w.writerows(rows)
if __name__=='__main__': main(sys.argv[1],sys.argv[2])
