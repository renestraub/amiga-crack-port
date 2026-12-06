#!/usr/bin/env python3
"""Run Crack's custom 68000 music player (Music.raw @ $20000) in a Musashi 68000 core (pip install machine68k)
and render the Paula output to WAV.
usage: render_music.py Music.raw out.wav [max_frames] [mode]   mode: intro (song A 1050 frames, then B until loop) | A | B
Entries: $20004 init, $2000c 50 Hz play, $20010 stop(fade), $20014 cleanup.
Custom-chip addresses $DFFxxx are relocated to $1E0xxx in the image so that writes can be traced."""
import sys, wave
import numpy as np
import machine68k as m
R=m.Register
BASE=0x20000; PAL=3546895; RATE=44100; HW=0x1e0000
raw=bytearray(open(sys.argv[1],'rb').read()); maxf=int(sys.argv[3]) if len(sys.argv)>3 else 20000; mode=sys.argv[4] if len(sys.argv)>4 else 'intro'
n=0
for i in range(0x2d8,0x1760):
    if raw[i]==0x00 and raw[i+1]==0xdf and raw[i+2] in (0xf0,0xf1): raw[i:i+2]=bytes([0x00,0x1e]); raw[i+2]=raw[i+2]&0x0f|0x00; n+=1
# 00 DF F0 9A -> 00 1E 00 9A  (HW=$1E0000, offset = low 12 bits)
for i in range(0x2d8,0x1760):
    pass
raw[0x41a:0x41e]=(0x1e000).to_bytes(4,'big')   # move.l #$dff00,d1 in channel-base routine ($20418)
assert raw[0x418:0x41a]==b'\x22\x3c'
mc=m.Machine(m.CPUType.M68000,2048); mem=mc.mem; cpu=mc.cpu
mem.w_block(BASE,bytes(raw)); RET=0x1ff00; mem.w16(RET,0x60fe)
ch=[dict(lc=0,len=0,per=0,vol=0,on=False,ptr=0,rem=0,frac=0.0) for _ in range(4)]
ptrvar=[0x200c4,0x20168,0x2020c,0x202b0]
def start(k):
    c=ch[k]; c['ptr']=c['lc']; c['rem']=max(c['len'],1)*2; c['frac']=0.0; c['on']=True
    s=mem.r32(ptrvar[k])                  # audio-int handler ($2086c) loads next buffer: loop ptr/len of the instrument
    c['lc']=mem.r32(s+0x72); c['len']=mem.r16(s+0x76)
def trace(mode,width,addr,val):
    if mode!='\x02' and mode!='W' and mode!=2: pass
    if not(HW<=addr<HW+0x200): return
    if mode not in ('W','\x02',2,'w'): return
    off=addr-HW
    if 0xa0<=off<0xe0:
        k=(off-0xa0)//16; r=(off-0xa0)%16; c=ch[k]
        if width==2 and r==0: c['lc']=val&0xfffff
        elif width==1 and r==4: c['len']=val
        elif width==1 and r==6: c['per']=val
        elif width==1 and r==8: c['vol']=min(val&0x7f,64)
        elif width==2 and r==4: c['len']=val>>16; c['per']=val&0xffff
    elif off==0x96:
        mk=val&0xf
        for k in range(4):
            if mk>>k&1:
                if val&0x8000:
                    if not ch[k]['on']: start(k)
                else: ch[k]['on']=False
mem.set_trace_mode(True); mem.set_trace_func(trace)
loops=[0]
def call(addr,cyc=4000000):
    sp=0x1f000-4; mem.w32(sp,RET); cpu.w_reg(R.A7,sp); cpu.w_pc(addr)
    for _ in range(2000):
        cpu.execute(20000)
        if cpu.r_pc()==RET: return
    raise RuntimeError('timeout at %x'%cpu.r_pc())
mem.set_trace_mode(True)
call(BASE+(8 if mode=='B' else 4))
buf0=bytes(mem.r_block(BASE,len(raw)))
out=np.zeros((maxf*RATE//50+4,2),dtype=np.float32); pos=0; f=0
seen_move=False; endf=None
while f<maxf:
    if mode=='intro' and f==1050: call(BASE+8); seen_move=False
    call(0x20590)
    nn=RATE//50
    for i,c in enumerate(ch):
        if not c['on'] or c['per']<=0: continue
        step=PAL/c['per']/RATE; vol=c['vol']/64.0
        buf=np.zeros(nn,dtype=np.float32); k=0
        while k<nn:
            if c['rem']<=0:
                c['ptr']=c['lc']; c['rem']=max(c['len'],1)*2; c['frac']=0.0
            avail=(c['rem']-c['frac'])/step
            mm=min(nn-k,max(1,int(np.ceil(avail))))
            idx=np.minimum((c['frac']+np.arange(mm)*step).astype(int),c['rem']-1)
            smp=np.frombuffer(buf0,dtype=np.int8)[(c['ptr']-BASE)+idx]
            buf[k:k+mm]=smp*vol/128.0; c['frac']+=mm*step; k+=mm
            if c['frac']>=c['rem']: c['frac']-=c['rem']; c['rem']=0
        out[pos:pos+nn,0 if i in (0,3) else 1]+=buf
    pos+=nn; f+=1
    # song loop detection: channel-0 track pointer ($200ba) back at its start value ($200b6)
    cur=mem.r32(0x200ba)
    if f%500==0 and 0: print(f,hex(cur),[hex(mem.r32(0x200ba+0xa4*q)) for q in range(4)],[ (c["per"],c["vol"],c["on"]) for c in ch])
    # song B/A end: channel-0 list reached the sentinel pattern $20934 ('wait 65535')
    if mem.r32(cur-4)==0x20934 and (mode=='B' or f>1050 or mode=='A'):
        if endf is None: endf=f
        if f>=endf+250: break
    if mode=='A' and f>=1050: break
    if cur!=mem.r32(0x200b6): seen_move=True
out=out[:pos]/2.0
pcm=(np.clip(out,-1,1)*32000).astype('<i2')
w=wave.open(sys.argv[2],'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE); w.writeframes(pcm.tobytes()); w.close()
print('frames',f,'sec',round(pos/RATE,1),'peak',float(abs(out).max()))
