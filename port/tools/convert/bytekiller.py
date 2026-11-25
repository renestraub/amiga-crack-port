"""ByteKiller-style decruncher ('Decru' in game.s). Data is read backwards from the end."""
import struct
def decrunch(buf,end=None):
    """buf: crunched file. end: offset after the last crunched longword (auto-detected if None).
    Returns (data, checksum_ok)."""
    if end is None:
        end=len(buf)&~3
        while end>0 and buf[end-4:end]==b'\0\0\0\0': end-=4
    p=end
    def lw():
        nonlocal p
        p-=4; return struct.unpack('>I',buf[p:p+4])[0]
    n=lw(); d5=lw(); d0=lw(); d5^=d0
    out=bytearray(n); a2=n
    def bit():
        nonlocal d0,d5
        c=d0&1; d0>>=1
        if d0==0:
            d0=lw(); d5^=d0; c=d0&1; d0=(d0>>1)|0x80000000
        return c
    def rd(k):
        v=0
        for _ in range(k): v=(v<<1)|bit()
        return v
    def lit(cnt):
        nonlocal a2
        for _ in range(cnt+1):
            a2-=1; out[a2]=rd(8)
    def dup(cnt,off):
        nonlocal a2
        for _ in range(cnt+1):
            a2-=1; out[a2]=out[a2+off]
    while a2>0:
        if bit():
            t=rd(2)
            if t<2: dup(t+2,rd(9+t))
            elif t==3: lit(rd(8)+8)
            else: c=rd(8); dup(c,rd(12))
        else:
            if bit(): dup(1,rd(8))
            else: lit(rd(3))
    return bytes(out),d5==0
