/* MFM encoding of an AmigaDOS track (see mfm.h). The inverse of rawdisk.c's scan / decode.
 * "odd / even": a long is stored as two longs, its odd bits shifted right, then its even bits, each masked with
 * $55555555 (the data bits); the clock bits between them are 1 only where both neighbouring data bits are 0. A
 * checksum is the XOR of the data-bit longs of its part (header: info + label, data: the 256 data longs), stored as
 * odd / even itself (its odd half is always 0). */
#include "mfm.h"

#define M 0x55555555u

static cg_u32 be32(const cg_u8 *p)   /* the data as the Amiga's memory holds it, also on a little-endian host */
{
    return ((cg_u32)p[0] << 24) | ((cg_u32)p[1] << 16) | ((cg_u32)p[2] << 8) | (cg_u32)p[3];
}

/* the clock bits into n data-bit longs from p on; prev = the data bit sent just before (bit 0); returns the last data
 * bit of the run. Bit 31's earlier neighbour is the previous long's bit 0. */
static cg_u32 add_clock(cg_u32 *p, int n, cg_u32 prev)
{
    cg_u32 x;
    while (n-- > 0) {
        x = *p & M;
        *p++ = x | (~((x << 1) | (x >> 1) | (prev << 31)) & 0xaaaaaaaau);
        prev = x & 1;
    }
    return prev;
}

static cg_u32 xor_run(const cg_u32 *p, int n)
{
    cg_u32 x = 0;
    while (n-- > 0) x ^= *p++;
    return x & M;
}

void mfm_track(cg_u32 *out, const cg_u8 *data, int track)
{
    cg_u32 *o = out, prev = 0;
    int s, k;
    for (k = 0; k < MFM_PREGAP; k++) *o++ = 0xaaaaaaaau;   /* data 0, clocks 1 */
    for (s = 0; s < 11; s++) {
        cg_u32 *sec = o, *od = o + 16, *ev = o + 144, info, hcs, dcs;
        sec[0] = prev ? 0x2aaaaaaau : 0xaaaaaaaau;           /* after a data bit 1 the first clock bit is 0 */
        sec[1] = 0x44894489u;                                /* the sync words (they break the clock rule on purpose) */
        info = 0xff000000u | ((cg_u32)track << 16) | ((cg_u32)s << 8) | (cg_u32)(11 - s);
        sec[2] = (info >> 1) & M;
        sec[3] = info & M;
        for (k = 4; k < 12; k++) sec[k] = 0;                 /* the label: 16 bytes of 0 */
        for (k = 0; k < 128; k++) {
            cg_u32 v = be32(data);
            data += 4;
            *od++ = (v >> 1) & M;
            *ev++ = v & M;
        }
        hcs = xor_run(sec + 2, 10);
        dcs = xor_run(sec + 16, 256);
        sec[12] = 0; sec[13] = hcs;
        sec[14] = 0; sec[15] = dcs;
        prev = add_clock(sec + 2, MFM_SECTOR_LONGS - 2, 1);  /* the sync's last bit is 1 */
        o += MFM_SECTOR_LONGS;
    }
    *o++ = prev ? 0x2aaaaaaau : 0xaaaaaaaau;
    for (k = 1; k < MFM_POSTGAP; k++) *o++ = 0xaaaaaaaau;
}
