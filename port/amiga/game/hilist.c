/* The hall of fame list's copies on the Amiga disk (see hilist.h). Big-endian byte access throughout, so the host
 * tests see the same bytes as the Amiga; no libc. */
#include "hilist.h"

static cg_u32 get32(const cg_u8 *p)
{
    return ((cg_u32)p[0] << 24) | ((cg_u32)p[1] << 16) | ((cg_u32)p[2] << 8) | (cg_u32)p[3];
}

static void put32(cg_u8 *p, cg_u32 v)
{
    p[0] = (cg_u8)(v >> 24); p[1] = (cg_u8)(v >> 16); p[2] = (cg_u8)(v >> 8); p[3] = (cg_u8)v;
}

/* Fletcher-like over the 16-bit words of bytes 4..HL_IMAGE-1 except the checksum itself (bytes 12..15): two 16-bit
 * sums (no division); a word moved, dropped or doubled changes it, unlike a plain XOR or sum */
cg_u32 hl_sum(const cg_u8 *img)
{
    cg_u32 a = 0x4352, b = 0x4831;   /* not 0: a copy of zeros does not pass */
    const cg_u8 *p = img + 4, *e = img + HL_IMAGE;
    for (; p < e; p += 2) {
        if (p == img + 12 || p == img + 14) continue;
        a = (a + (((cg_u32)p[0] << 8) | p[1])) & 0xffff;
        b = (b + a) & 0xffff;
    }
    return (b << 16) | a;
}

void hl_pack(cg_u8 *img, const CgHiEntry *list, cg_u32 seq)
{
    cg_u8 *p = img + HL_HEAD;
    int i, k;
    put32(img, HL_MAGIC);
    put32(img + 4, seq);
    put32(img + 8, HL_LIST);
    for (i = 0; i < HL_LIST / 12; i++) {
        for (k = 0; k < 8; k++) *p++ = (cg_u8)list[i].name[k];
        put32(p, (cg_u32)list[i].score);
        p += 4;
    }
    put32(img + 12, hl_sum(img));
}

int hl_check(const cg_u8 *img, cg_u32 *seq)
{
    const cg_u8 *p = img + HL_HEAD;
    cg_u32 last = 0x7fffffffu;
    int i, k;
    if (get32(img) != HL_MAGIC || get32(img + 8) != HL_LIST || get32(img + 12) != hl_sum(img)) return 0;
    for (i = 0; i < HL_USED; i++) {
        cg_u32 s;
        for (k = 0; k < 8; k++) {
            cg_u8 c = *p++;
            if (c && (c < 32 || c > 90)) return 0;   /* the font's glyphs (cg_hiscore.c name_glyph) */
        }
        s = get32(p);
        p += 4;
        if (s > last) return 0;                       /* negative (bit 31) or rising */
        last = s;
    }
    *seq = get32(img + 4);
    return 1;
}

void hl_unpack(const cg_u8 *bytes, CgHiEntry *list)
{
    const cg_u8 *p = bytes;
    int i, k;
    for (i = 0; i < HL_LIST / 12; i++) {
        for (k = 0; k < 8; k++) list[i].name[k] = (char)*p++;
        list[i].score = (cg_s32)get32(p);
        p += 4;
    }
}

int hl_equal(const cg_u8 *img, const CgHiEntry *list, cg_u32 seq)
{
    const cg_u8 *p = img + HL_HEAD;
    cg_u32 s;
    int i, k;
    if (!hl_check(img, &s) || s != seq) return 0;
    for (i = 0; i < HL_LIST / 12; i++) {
        for (k = 0; k < 8; k++) if (*p++ != (cg_u8)list[i].name[k]) return 0;
        if (get32(p) != (cg_u32)list[i].score) return 0;
        p += 4;
    }
    return 1;
}

int hl_newer(cg_u32 a, cg_u32 b) { return a != b && !((a - b) & 0x80000000u); }

int hl_pick(const cg_u8 *c1, const cg_u8 *c2, cg_u32 *seq)
{
    cg_u32 s1 = 0, s2 = 0;
    int g1 = c1 && hl_check(c1, &s1), g2 = c2 && hl_check(c2, &s2);
    if (g2 && (!g1 || hl_newer(s2, s1))) { *seq = s2; return 2; }
    if (g1) { *seq = s1; return 1; }
    *seq = 0;
    return 0;
}
