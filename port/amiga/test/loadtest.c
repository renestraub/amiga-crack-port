/* Test of the own disk loader (port/amiga/game/rawdisk.c) in the emulator: make amiga-loadtest.
 * The disk holds a pattern from $10000 to the end (make_loadtest_adf.py: sector n = xorshift sequence seeded by n);
 * the program takes over the machine, reads various ranges with rd_read / rd_poll, compares them with the pattern and
 * writes a result block at $100 (longs): [0] magic 'LDT1' (written last), [1] 1 = all passed, [2] number of tests,
 *   then per test 4 longs from $10C: id, error code, mismatching longs, frames used.
 * COLOR00 ends green (all passed) or red. vload (port/tools/amiga/bench/vload.cpp) reads the block.
 * v2: tests 8.. fake read errors (rawdisk.c, built with RD_FAULT): their error field is 0 when the read ended with the
 * expected code, else $100 + the code; their mismatch field adds 1000000 + the retries when the number of retries is
 * wrong, 2000000 when rd_info (track, tries) is wrong. */
#include "rawdisk.h"

#define CUSTOM    ((volatile unsigned short *)0xdff000)
#define VPOSR     (CUSTOM[0x004 / 2])
#define VHPOSR    (CUSTOM[0x006 / 2])
#define COLOR00   (CUSTOM[0x180 / 2])
#define INTENA    (CUSTOM[0x09a / 2])
#define INTREQ    (CUSTOM[0x09c / 2])
#define DMACON    (CUSTOM[0x096 / 2])

typedef unsigned long u32;
typedef unsigned short u16;

#define CHECK (*(volatile u32 *)0xf0)   /* checkpoint number, polled by vload every frame */

#define BUF ((u32 *)0x40000)       /* destination of the reads (up to 100 KB) */
#define TRACKBUF ((void *)0x60000) /* RD_BUFS_SIZE bytes (two track buffers) */
#define RES ((volatile u32 *)0x100)
#define BASE 0x10000L              /* the pattern starts here on the disk */

extern long rd_retries;            /* rawdisk.c: tracks read again since rd_init */

static u16 frames, lastline;
static long nres;

static void tick(void)             /* count the frames (line wrap) */
{
    u16 line = (u16)(((VPOSR & 1) << 8) | (VHPOSR >> 8));
    if (line < lastline) frames++;
    lastline = line;
}

static u16 cur_line(void) { return (u16)(((VPOSR & 1) << 8) | (VHPOSR >> 8)); }

static u32 seed(u32 n) { return ((n << 16) | n) ^ 0x9e3779b9UL; }

/* the pattern of the disk sector n: 128 longs (same in make_loadtest_adf.py) */
static u32 pat_next(u32 x)
{
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

static long verify(const u32 *p, long offset, long length)   /* mismatching longs */
{
    long bad = 0, n = length >> 9;
    u32 s = (u32)(offset >> 9);
    while (n--) {
        u32 x = seed(s++);
        int k;
        for (k = 0; k < 128; k++) {
            x = pat_next(x);
            if (*p++ != x) bad++;
        }
    }
    return bad;
}

static void record(long id, int err, long bad, u16 f)
{
    volatile u32 *r = RES + 3 + 4 * nres;
    r[0] = (u32)id; r[1] = (u32)err; r[2] = (u32)bad; r[3] = f;
    nres++;
    RES[2] = (u32)nres;
}

static void clear_buf(long length)
{
    u32 *p = BUF;
    long n = length >> 2;
    while (n--) *p++ = 0xdeadbeefUL;
}

/* blocking read of a range, verified */
static void test_read(long id, long offset, long length)
{
    u16 f0;
    int err;
    clear_buf(length);
    f0 = frames;
    err = rd_start(BUF, offset, length);
    if (!err) while ((err = rd_poll()) == RD_BUSY) tick();
    tick();
    record(id, err, err ? length >> 2 : verify(BUF, offset, length), (u16)(frames - f0));
}

/* read while a frame loop does its own work: per frame about 100 raster lines of "work" (lines 20..120), then the
 * loader gets the rest of the frame until line 300 (the realistic use: the menu keeps running, the loader polls in
 * the free time) */
static void test_background(long id, long offset, long length)
{
    u16 f0;
    int err;
    clear_buf(length);
    f0 = frames;
    err = rd_start(BUF, offset, length);
    while (err == 0 || err == RD_BUSY) {
        while (cur_line() >= 20) tick();           /* until the frame wraps */
        while (cur_line() < 120) tick();           /* the "work" */
        err = RD_BUSY;
        while (err == RD_BUSY && cur_line() >= 120 && cur_line() < 300) { err = rd_poll(); tick(); }
        if (err != RD_BUSY) break;
    }
    tick();
    record(id, err, err ? length >> 2 : verify(BUF, offset, length), (u16)(frames - f0));
}

/* a read with faked errors (rd_fault set before): the error code, the retries and (on an error) rd_info expected;
 * slow: one rd_poll per frame (the track read ahead fails while the one before is still decoded) */
static void test_fault(long id, long offset, long length, int slow, int expect, long einfo, long eretries)
{
    u16 f0;
    int err;
    long r0 = rd_retries, bad;
    clear_buf(length);
    f0 = frames;
    err = rd_start(BUF, offset, length);
    if (!err) {
        while ((err = rd_poll()) == RD_BUSY) {
            if (slow) { u16 f = frames; while (f == frames) tick(); } else tick();
        }
    }
    tick();
    bad = expect ? (rd_info() != einfo ? 2000000L : 0) : verify(BUF, offset, length);
    if (rd_retries - r0 != eretries) bad += 1000000L + (rd_retries - r0);
    record(id, err == expect ? 0 : 0x100 + err, bad, (u16)(frames - f0));
}

#define TRK(t) ((long)(t) * 5632)

int main(void)
{
    long i, fails = 0;
    INTENA = 0x7fff; INTREQ = 0x7fff; DMACON = 0x7fff;   /* the machine is ours */
    RES[0] = 0; RES[1] = 0; RES[2] = 0;
    lastline = cur_line();
    rd_init(TRACKBUF, -1);
    CHECK = 3;

    test_read(1, BASE + 3 * 512, 512);                     /* one sector, first read: motor, calibration */
    test_read(2, BASE + 0x800, 11 * 512);                  /* a whole track (sector 132 = 11 * 12) */
    test_read(3, BASE + 5 * 512, 200 * 512L);              /* 100 KB from an odd sector over ~19 tracks */
    test_read(4, 901120L - 8 * 512, 8 * 512);              /* the end of the disk: a seek over 70 cylinders */
    test_read(5, BASE, 4 * 512);                           /* and back */
    test_read(6, BASE + 0x40000L, 22 * 512);               /* a different place: two tracks */
    test_background(7, BASE + 0x20000L, 120 * 512L);       /* 60 KB with a frame loop running */

    rd_fault(0, 40, 2, RD_F_DATA);                         /* a sector missing twice: the third read has it */
    test_fault(8, TRK(40), 11 * 512, 0, RD_OK, 0, 2);
    rd_fault(0, 41, 3, RD_F_SYNC);                         /* no sync three times (the second retry recalibrates) */
    test_fault(9, TRK(41), 11 * 512, 0, RD_OK, 0, 3);
    rd_fault(0, 42, 4, RD_F_DATA);                         /* four times: the track fails after its 4 reads */
    test_fault(10, TRK(42) + 512, 512, 0, RD_E_DATA, 42 * 256 + 4, 4);
    rd_fault(0, 43, RD_FAULT_ALWAYS, RD_F_SYNC);           /* never a sync: RD_E_SYNC */
    test_fault(11, TRK(43), 22 * 512, 0, RD_E_SYNC, 43 * 256 + 4, 4);
    rd_fault(0, 0, 0, 0);
    rd_fault(0, 44, 3, RD_F_DATA);                         /* each track its own 4 reads: 3 failures of track 44 and */
    rd_fault(1, 45, 3, RD_F_SYNC);                         /* 3 of track 45 (read ahead meanwhile) in one request */
    test_fault(12, TRK(44), 22 * 512, 1, RD_OK, 0, 6);
    rd_fault(0, 46, 1, RD_F_SYNC);                         /* a failure in the middle of a long read */
    test_fault(13, TRK(45) + 5 * 512, 30 * 512, 0, RD_OK, 0, 1);
    test_read(14, BASE + 0x800, 11 * 512);                 /* and a read without faults after them */
    rd_off();

    for (i = 0; i < nres; i++) {
        volatile u32 *r = RES + 3 + 4 * i;
        if (r[1] || r[2]) fails++;
    }
    CHECK = 4;
    RES[1] = fails ? 0 : 1;
    RES[0] = 0x4c445431UL;
    COLOR00 = fails ? 0xf00 : 0x0f0;
    for (;;) tick();
}
