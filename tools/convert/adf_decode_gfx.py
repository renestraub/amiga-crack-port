#!/usr/bin/env python3
"""Second stage: decrunch ByteKiller files and render PNGs in the output folder of adf_extract.py.
usage: adf_decode_gfx.py <dir>   (normally called by extract_disk.py)"""
import tempfile, sys,os,struct,subprocess
sys.path.insert(0,os.path.dirname(__file__))
from bytekiller import decrunch
from adf_extract import planar,pal
def main(out):
    r=lambda n:open(f'{out}/{n}.raw','rb').read()
    ENDS={'HiPic':18924,'HiBobs':29480,'CCNBobs':45448,'Intro1_Bobs':21900,'Intro1_Gfx':7484}  # ReadC values from the sources
    for n,e in ENDS.items():
        o,ok=decrunch(r(n),e); open(f'{out}/{n}.dec','wb').write(o)
        print(n,len(o),'checksum ok' if ok else 'BAD CHECKSUM')
    gray=[(i*8,i*8,i*8) for i in range(32)]
    d=open(f'{out}/HiPic.dec','rb').read()
    planar(d[3520:],320,200,5,pal(d[43520:43584])).save(f'{out}/HiPic.png')
    planar(open(f'{out}/Intro1_Gfx.dec','rb').read(),512,230,5,gray).save(f'{out}/Intro1_Gfx.png')
    g=r('Intro2_Gfx');planar(g,320,230,5,pal(g[46000:46064])).save(f'{out}/Intro2_Gfx.png')
    planar(r('Intro2_Gfx2'),320,128,1,[(0,0,0),(255,255,255)]).save(f'{out}/Intro2_Gfx2.png')
    iff=os.path.join(tempfile.gettempdir(),'Constr_Pic.iff'); open(iff,'wb').write(r('Constr_Pic')[:25600])
    subprocess.run(f'ilbmtoppm {iff} 2>/dev/null | convert ppm:- {out}/Constr_Pic.png',shell=True)
if __name__=='__main__': main(sys.argv[1])
