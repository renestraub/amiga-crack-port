/* Host test of the Amiga version's disk writing (v2, make test): the MFM track encoder (port/amiga/game/mfm.c) and the
 * hall of fame copies (port/amiga/game/hilist.c).
 *
 * MFM: a track is encoded, "written" onto a circular track of a drive's length (12500 bytes: 300 rpm; 12668: vAmiga;
 * 12760: a slow drive) that holds an older encoding of the same track at another rotation, from a few start positions
 * (the write DMA starts anywhere); then "read" as the read DMA does (bit by bit from some position, WORDSYNC on $4489,
 * 12800 bytes) and decoded with a copy of rawdisk.c's scan / decode (header and data checksums). Every sector must
 * come back with the new data, none of the old ones. Also: the written stream is valid MFM (no two 1 bits in a row,
 * no four 0 bits in a row, except at the splice where the write's end meets its start).
 * Hall of fame: pack / check / unpack, every single-byte change found, a copy mixed from two saves found, the
 * plausibility checks, the choice of two copies (newer sequence, across a wrap, one or both bad).
 * Exit code 0 = all passed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mfm.h"
#include "hilist.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---------------------------------------------------------------- MFM */
#define M 0x55555555u
#define WORDS 0x1900

static cg_u8 wire[MFM_TRACK_LONGS * 4];   /* the encoder's longs as the DMA sends them: big-endian */

static void to_wire(const cg_u32 *l, cg_u8 *b, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        b[4 * i] = (cg_u8)(l[i] >> 24); b[4 * i + 1] = (cg_u8)(l[i] >> 16);
        b[4 * i + 2] = (cg_u8)(l[i] >> 8); b[4 * i + 3] = (cg_u8)l[i];
    }
}

static int bit_at(const cg_u8 *t, long len_bits, long pos)
{
    pos %= len_bits;
    if (pos < 0) pos += len_bits;
    return (t[pos >> 3] >> (7 - (pos & 7))) & 1;
}

static void set_bit(cg_u8 *t, long len_bits, long pos, int v)
{
    pos %= len_bits;
    if (v) t[pos >> 3] |= (cg_u8)(0x80 >> (pos & 7)); else t[pos >> 3] &= (cg_u8)~(0x80 >> (pos & 7));
}

/* the write: n bytes of src onto the circular track from bit position at */
static void write_track(cg_u8 *t, long len, const cg_u8 *src, long n, long at)
{
    long i;
    for (i = 0; i < 8 * n; i++) set_bit(t, 8 * len, at + i, (src[i >> 3] >> (7 - (i & 7))) & 1);
}

/* the read DMA: from bit position from, wait for $4489 in the shift register, then WORDS words (0: no sync found) */
static int read_dma(const cg_u8 *t, long len, long from, cg_u16 *w)
{
    long p = from, end = from + 2 * 8 * len;
    cg_u16 sr = 0;
    int n;
    for (; p < end; p++) {
        sr = (cg_u16)((sr << 1) | bit_at(t, 8 * len, p));
        if (sr == 0x4489) break;
    }
    if (p >= end) return 0;
    p++;
    for (n = 0; n < WORDS; n++) {
        cg_u16 x = 0;
        int b;
        for (b = 0; b < 16; b++) x = (cg_u16)((x << 1) | bit_at(t, 8 * len, p++));
        w[n] = x;
    }
    return 1;
}

static cg_u32 L(const cg_u16 *w) { return ((cg_u32)w[0] << 16) | w[1]; }

/* rawdisk.c scan + decode (same logic, host types): the sectors of track trk found in the buffer, their data to out */
static cg_u16 decode_buf(const cg_u16 *buf, int trk, cg_u8 *out)
{
    const cg_u16 *w = buf, *end = buf + WORDS;
    const cg_u16 *sp[11];
    cg_u16 have = 0, good = 0;
    int s, k;
    while (w < end) {
        cg_u32 x, inf;
        if (*w++ != 0x4489) continue;
        while (w < end && *w == 0x4489) w++;
        if (end - w < 540) break;
        inf = ((L(w) & M) << 1) | (L(w + 2) & M);
        if ((inf >> 24) != 0xff || (cg_u8)(inf >> 16) != trk || (cg_u8)(inf >> 8) >= 11) continue;
        for (x = 0, k = 0; k < 10; k++) x ^= L(w + 2 * k);
        if ((x & M) != (((L(w + 20) & M) << 1) | (L(w + 22) & M))) continue;
        sp[(cg_u8)(inf >> 8)] = w;
        have |= (cg_u16)(1 << (cg_u8)(inf >> 8));
        w += 540;
    }
    for (s = 0; s < 11; s++) {
        const cg_u16 *p;
        cg_u32 cs = 0, stored;
        if (!(have & (1 << s))) continue;
        p = sp[s];
        stored = ((L(p + 24) & M) << 1) | (L(p + 26) & M);
        for (k = 0; k < 128; k++) {
            cg_u32 a = L(p + 28 + 2 * k), b = L(p + 284 + 2 * k), v = ((a & M) << 1) | (b & M);
            cs ^= a ^ b;
            out[512 * s + 4 * k] = (cg_u8)(v >> 24); out[512 * s + 4 * k + 1] = (cg_u8)(v >> 16);
            out[512 * s + 4 * k + 2] = (cg_u8)(v >> 8); out[512 * s + 4 * k + 3] = (cg_u8)v;
        }
        if ((cs & M) == stored) good |= (cg_u16)(1 << s);
    }
    return good;
}

static void pattern(cg_u8 *d, unsigned seed)
{
    int i;
    for (i = 0; i < MFM_TRACK_BYTES; i++) { seed = seed * 1103515245u + 12345u; d[i] = (cg_u8)(seed >> 16); }
}

/* the encoded stream itself: valid MFM between its first and last bit (the sync words included: $4489 is valid MFM) */
static int mfm_valid(const cg_u8 *b, long nbits)
{
    long i, zeros = 0;
    int last = 1;
    for (i = 0; i < nbits; i++) {
        int x = (b[i >> 3] >> (7 - (i & 7))) & 1;
        if (x && last && i) return 0;
        zeros = x ? 0 : zeros + 1;
        if (zeros > 3) return 0;
        last = x;
    }
    return 1;
}

static void test_mfm(void)
{
    static cg_u32 out[MFM_TRACK_LONGS];
    static cg_u8 data[MFM_TRACK_BYTES], old[MFM_TRACK_BYTES], got[MFM_TRACK_BYTES], oldwire[MFM_TRACK_LONGS * 4];
    static cg_u8 trk[13000];
    static cg_u16 dma[WORDS];
    static const long lens[] = {12500, 12668, 12760};
    int t, li, r, f, k;
    CHECK(MFM_TRACK_LONGS * 4 == 12800, "track length %d bytes", MFM_TRACK_LONGS * 4);
    for (t = 0; t < 160; t += 53) {
        /* special data: zeros, ones, and the worst case for the clock bits at the long borders */
        for (k = 0; k < 4; k++) {
            if (k == 0) memset(data, 0, sizeof data);
            else if (k == 1) memset(data, 0xff, sizeof data);
            else if (k == 2) { int i; for (i = 0; i < MFM_TRACK_BYTES; i++) data[i] = (cg_u8)(i & 1 ? 0x01 : 0x80); }
            else pattern(data, 7u + (unsigned)t);
            mfm_track(out, data, t);
            to_wire(out, wire, MFM_TRACK_LONGS);
            CHECK(mfm_valid(wire, 8L * sizeof wire), "track %d data %d: not valid MFM", t, k);
        }
        pattern(old, 1000u + (unsigned)t);
        mfm_track(out, old, t);
        to_wire(out, oldwire, MFM_TRACK_LONGS);
        pattern(data, 7u + (unsigned)t);
        mfm_track(out, data, t);
        to_wire(out, wire, MFM_TRACK_LONGS);
        for (li = 0; li < 3; li++) {
            long len = lens[li];
            for (r = 0; r < 5; r++) {
                long at = (long)r * 20011 % (8 * len);   /* the write starts anywhere, also between bytes */
                memset(trk, 0xaa, sizeof trk);
                write_track(trk, len, oldwire, len < 12800 ? len : 12800, 8L * len - 8 * 3000 + 5);   /* the old track */
                write_track(trk, len, wire, sizeof wire, at);
                for (f = 0; f < 4; f++) {
                    long from = at + (long)f * 25013;
                    cg_u16 good;
                    memset(got, 0, sizeof got);
                    CHECK(read_dma(trk, len, from, dma), "track %d len %ld write at %ld: no sync", t, len, at);
                    good = decode_buf(dma, t, got);
                    CHECK(good == 0x7ff, "track %d len %ld write at %ld read from %ld: sectors %03x", t, len, at, from, good);
                    CHECK(!memcmp(got, data, sizeof data), "track %d len %ld write at %ld read from %ld: wrong data", t, len, at, from);
                }
            }
        }
    }
    /* a flipped data bit is found by the data checksum (rawdisk.c RD_F_WBAD's place) */
    pattern(data, 99u);
    mfm_track(out, data, 3);
    out[MFM_PREGAP + 16] ^= 0x00040000u;
    to_wire(out, wire, MFM_TRACK_LONGS);
    memset(trk, 0xaa, sizeof trk);
    write_track(trk, 12668, wire, sizeof wire, 0);
    CHECK(read_dma(trk, 12668, 0, dma), "flip: no sync");
    CHECK(decode_buf(dma, 3, got) == 0x7fe, "flip: sector 0 not rejected");
    /* the wrong track number is not taken */
    pattern(data, 5u);
    mfm_track(out, data, 10);
    to_wire(out, wire, MFM_TRACK_LONGS);
    memset(trk, 0xaa, sizeof trk);
    write_track(trk, 12668, wire, sizeof wire, 0);
    CHECK(read_dma(trk, 12668, 0, dma) && decode_buf(dma, 11, got) == 0, "track 10 taken as track 11");
}

/* ---------------------------------------------------------------- hall of fame copies */
static void default_list(CgHiEntry *l)
{
    int i;
    memset(l, 0, 128 * sizeof *l);
    for (i = 0; i < 100; i++) { memcpy(l[i].name, " CRACK  ", 8); l[i].score = 9900 - 87 * i; }
}

static void test_hilist(void)
{
    static CgHiEntry a[128], b[128];
    static cg_u8 img[HL_READ], img2[HL_READ], mix[HL_READ];
    cg_u32 seq;
    int i;
    default_list(a);
    memcpy(a[3].name, "RENE-99.", 8);
    a[127].score = 12345;   /* entries 100.. are kept as they are */
    memset(img, 0xee, sizeof img);
    hl_pack(img, a, 7);
    CHECK(img[0] == 'C' && img[1] == 'R' && img[2] == 'H' && img[3] == '1', "magic");
    CHECK(hl_check(img, &seq) && seq == 7, "a packed copy is good, sequence 7");
    hl_unpack(img + HL_HEAD, b);
    CHECK(hl_equal(img, a, 7) && !hl_equal(img, a, 8), "hl_equal");
    b[127].score++;
    CHECK(!hl_equal(img, b, 7), "hl_equal: entry 127");
    b[127].score--;
    for (i = 0; i < 128; i++)
        CHECK(!memcmp(a[i].name, b[i].name, 8) && a[i].score == b[i].score, "entry %d back", i);
    for (i = 0; i < HL_IMAGE; i++) {   /* every single-byte change is found (by the checksum or the magic) */
        cg_u8 keep = img[i];
        img[i] ^= (cg_u8)(1 << (i & 7));
        CHECK(!hl_check(img, &seq), "byte %d changed: not found", i);
        img[i] = keep;
    }
    for (i = 0; i < HL_IMAGE; i += 2) {   /* two words swapped */
        cg_u8 c0, c1;
        if (i + 3 >= HL_IMAGE || (img[i] == img[i + 2] && img[i + 1] == img[i + 3]) || (i >= 10 && i < 16)) continue;
        c0 = img[i]; c1 = img[i + 1];
        img[i] = img[i + 2]; img[i + 1] = img[i + 3]; img[i + 2] = c0; img[i + 3] = c1;
        CHECK(!hl_check(img, &seq), "words at %d swapped: not found", i);
        c0 = img[i]; c1 = img[i + 1];
        img[i] = img[i + 2]; img[i + 1] = img[i + 3]; img[i + 2] = c0; img[i + 3] = c1;
    }
    CHECK(hl_check(img, &seq), "restored");
    /* a copy mixed from two saves (sector 0 of one, sectors 1.. of the other): the disk's checksums pass it, ours not */
    b[0] = a[0]; b[0].score = 9950;
    for (i = 1; i < 128; i++) b[i] = a[i];
    memcpy(b[60].name, "NEWNAME ", 8);   /* entry 60: in sector 1 */
    hl_pack(img2, b, 8);
    memcpy(mix, img2, 512);
    memcpy(mix + 512, img + 512, HL_READ - 512);
    CHECK(!hl_check(mix, &seq), "mixed copy taken");
    /* plausibility */
    memcpy(b, a, sizeof b);
    b[10].score = b[9].score + 1;
    hl_pack(img2, b, 1);
    CHECK(!hl_check(img2, &seq), "rising scores taken");
    memcpy(b, a, sizeof b);
    b[99].score = -1;
    hl_pack(img2, b, 1);
    CHECK(!hl_check(img2, &seq), "negative score taken");
    memcpy(b, a, sizeof b);
    b[5].name[2] = 'a';
    hl_pack(img2, b, 1);
    CHECK(!hl_check(img2, &seq), "a character without a glyph taken");
    memcpy(b, a, sizeof b);
    b[5].name[2] = 0;
    b[120].name[0] = (char)0xff;   /* beyond the 100 used: not checked */
    hl_pack(img2, b, 1);
    CHECK(hl_check(img2, &seq), "0 in a name / junk beyond entry 100 refused");
    memset(img2, 0, sizeof img2);
    CHECK(!hl_check(img2, &seq), "zeros taken");
    /* the choice */
    hl_pack(img, a, 7);
    hl_pack(img2, a, 8);
    CHECK(hl_pick(img, img2, &seq) == 2 && seq == 8, "newer second");
    CHECK(hl_pick(img2, img, &seq) == 1 && seq == 8, "newer first");
    CHECK(hl_pick(img, img, &seq) == 1 && seq == 7, "equal: the first");
    hl_pack(img, a, 0xffffffffu);
    hl_pack(img2, a, 0);
    CHECK(hl_pick(img, img2, &seq) == 2 && seq == 0, "across the wrap");
    CHECK(hl_pick(NULL, img2, &seq) == 2, "first unreadable");
    CHECK(hl_pick(img, NULL, &seq) == 1, "second unreadable");
    img2[100] ^= 1;
    CHECK(hl_pick(img, img2, &seq) == 1 && seq == 0xffffffffu, "second bad");
    CHECK(hl_pick(NULL, img2, &seq) == 0 && seq == 0, "none good");
    CHECK(hl_pick(NULL, NULL, &seq) == 0, "none readable");
}

int main(void)
{
    test_mfm();
    test_hilist();
    printf(fails ? "disksave_test: %d FAILED\n" : "disksave_test: all passed\n", fails);
    return fails ? 1 : 0;
}
