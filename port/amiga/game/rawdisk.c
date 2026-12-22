/* Own floppy loader (see rawdisk.h): drive control through CIA-B, one disk DMA per track, MFM decoding by the CPU.
 *
 * Disk format read (AmigaDOS / ADF, per track 11 sectors of 1088 bytes, MFM, 2 us per bit):
 *   $AAAA $AAAA | $4489 $4489 | info (odd, even long: $FF, track, sector, sectors to the gap) | label (4 + 4 longs) |
 *   header checksum (odd, even) | data checksum (odd, even) | data: 128 odd longs, then 128 even longs
 * "odd / even": a value is stored as two blocks, its odd bits (shifted right) and its even bits, each with the MFM
 * clock bits between them; masking with $55555555 takes the data bits back. A checksum is the XOR of all raw longs of
 * its part, masked, stored itself as odd / even. The DMA starts at the first $4489 it sees (ADKCON WORDSYNC), so the
 * buffer holds the sectors in rotation order from there; they are found by the header, in any order.
 *
 * Drive (CIA-B port B $BFD100, output): bit 7 /MTR, 6..3 /SEL3..0, 2 /SIDE (0 = upper head), 1 DIR (1 = towards track
 * 0), 0 /STEP. The motor bit is latched when /SEL0 goes low. CIA-A port A: bit 5 /RDY, bit 4 /TK0. Delays: CIA-B timer B
 * one-shot, 0.709379 MHz (1.41 us per tick).
 * Timing used (a real drive needs these, an emulator does not care): spin-up 500 ms then ready (at most 1.5 s more, a
 * drive without a ready line is tried anyway), 4 ms per step, 20 ms to settle after stepping, 1 ms after a side change. */
#include "rawdisk.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

#define REG(o) (*(volatile u16 *)(0xdff000 + (o)))
#define DSKPTH 0x020
#define DSKPTL 0x022
#define DSKLEN 0x024
#define DSKSYNC 0x07e
#define INTREQR 0x01e
#define DMACON 0x096
#define INTREQ 0x09c
#define ADKCON 0x09e
#define PRB (*(volatile u8 *)0xbfd100)
#define DDRB (*(volatile u8 *)0xbfd300)
#define TBLO (*(volatile u8 *)0xbfd600)
#define TBHI (*(volatile u8 *)0xbfd700)
#define CRB (*(volatile u8 *)0xbfdf00)
#define PRA_A (*(volatile u8 *)0xbfe001)

#define WORDS 0x1900          /* DMA length: 12800 bytes = 11 sectors + the gap + a sector's worth to start anywhere */
#define M 0x55555555UL
#define TICKS_MS 710          /* ticks per millisecond (709379 Hz) */

enum { ST_IDLE, ST_SPIN, ST_SPIN2, ST_CAL, ST_SEEK, ST_GO, ST_DMA, ST_SCAN, ST_DEC };

static u8 *tbuf;
static u8 state, motor, calibrated, cyl, prb, side_now, stepped, steps;
static u8 *dst, *tdst;        /* the next sector's place after this request's finished tracks / this track's start */
static u16 sec_left;          /* sectors of the request not yet finished */
static u8 trk, s_lo, s_hi, s_cur, retry;
static u16 have;              /* bit s: sector s found in the buffer */
static u8 cache_ok, cache_trk; /* one-track cache: tbuf holds track cache_trk, scanned (a packed load reads its header
                                  sector, then the rest of the file: its first track is read once) */
static const u32 *secp[11];
static u32 dly_left;
static long info;
static int result;

long rd_tracks, rd_retries;   /* statistics: tracks read, tracks read again */

/* ---------------------------------------------------------------- timer */
static void dly_chunk(void)
{
    u32 n = dly_left > 60000UL ? 60000UL : dly_left;
    dly_left -= n;
    CRB = 0x08;                       /* one-shot, stopped */
    TBLO = (u8)n;
    TBHI = (u8)(n >> 8);              /* loads the counter */
    CRB = 0x09;                       /* start */
}

static void dly_start(u32 ticks)
{
    if (!ticks) return;
    dly_left = ticks;
    dly_chunk();
}

static int dly_done(void)             /* an idle timer is done */
{
    if (CRB & 1) return 0;
    if (dly_left) { dly_chunk(); return 0; }
    return 1;
}

static void dly_stop(void) { CRB = 0x08; dly_left = 0; }

/* ---------------------------------------------------------------- drive */
static void pause(void)               /* a few microseconds: reads of a CIA register take about 1.4 us each */
{
    (void)PRB; (void)PRB; (void)PRB; (void)PRB; (void)PRB; (void)PRB;
}

static void motor_on(void)
{
    DDRB = 0xff;
    PRB = 0xff;                       /* nothing selected */
    PRB = 0x7f;                       /* motor on while deselected ... */
    prb = 0x77 | 4;                   /* ... latched by selecting DF0; lower head, outwards, no step */
    side_now = 0;
    PRB = prb;
}

static void dma_stop(void);

void rd_off(void)
{
    PRB = 0xff;
    PRB = 0xf7;                       /* motor bit high, latched by selecting DF0: motor off */
    PRB = 0xff;
    motor = 0;
    if (state != ST_IDLE) { dma_stop(); dly_stop(); state = ST_IDLE; }
}

static void step(int out)             /* one step pulse; the head needs 4 ms before the next one */
{
    u8 b = out ? (u8)(prb | 2) : (u8)(prb & ~2);
    PRB = b;
    pause();
    PRB = (u8)(b & ~1);
    pause();
    PRB = b;
    prb = b;
}

static void set_side(int side)
{
    prb = side ? (u8)(prb & ~4) : (u8)(prb | 4);
    PRB = prb;
    side_now = (u8)side;
}

/* ---------------------------------------------------------------- disk DMA */
static void dma_start(void)
{
    cache_ok = 0;                     /* the buffer is overwritten */
    REG(DMACON) = 0x0010;             /* disk DMA off */
    REG(INTREQ) = 0x0002;
    REG(ADKCON) = 0x7f00;
    REG(ADKCON) = 0x9500;             /* MFM precomp, WORDSYNC, FAST (2 us per bit) */
    REG(DSKSYNC) = 0x4489;
    REG(DSKPTH) = (u16)((u32)tbuf >> 16);
    REG(DSKPTL) = (u16)(u32)tbuf;
    REG(DSKLEN) = 0x4000;
    REG(DMACON) = 0x8210;             /* DMAEN + DSKEN */
    REG(DSKLEN) = 0x8000 | WORDS;
    REG(DSKLEN) = 0x8000 | WORDS;     /* the second write starts it */
}

static void dma_stop(void)
{
    REG(DSKLEN) = 0x4000;
    REG(DMACON) = 0x0010;
    REG(INTREQ) = 0x0002;
}

/* the sectors of the buffer: where their data begins (after the sync run), by the header's sector number */
static void scan(void)
{
    const u16 *w = (const u16 *)tbuf, *end = w + WORDS;
    have = 0;
    while (w < end) {
        const u32 *p;
        u32 x, c, inf;
        int k;
        if (*w++ != 0x4489) continue;
        while (w < end && *w == 0x4489) w++;
        if (end - w < 540) break;     /* the sector is cut off at the end of the buffer */
        p = (const u32 *)w;
        inf = ((p[0] & M) << 1) | (p[1] & M);
        if ((inf >> 24) != 0xff || (u8)(inf >> 16) != trk || (u8)(inf >> 8) >= 11) continue;
        for (x = 0, k = 0; k < 10; k++) x ^= p[k];
        if ((x & M) != (((p[10] & M) << 1) | (p[11] & M))) continue;   /* header checksum */
        secp[(u8)(inf >> 8)] = p;
        have |= (u16)(1 << (u8)(inf >> 8));
        w += 540;
    }
}

/* one sector's 512 data bytes to d; 0 = the data checksum matches */
static int decode(const u32 *p, u32 *d)
{
    const u32 *o = p + 14, *e = p + 142;
    u32 cs = 0, a, b, stored = ((p[12] & M) << 1) | (p[13] & M);
    int n = 128;
    do {
        a = *o++;
        b = *e++;
        cs ^= a ^ b;
        *d++ = ((a & M) << 1) | (b & M);
    } while (--n);
    return (cs & M) != stored;
}

/* ---------------------------------------------------------------- the request */
void rd_init(void *trackbuf, int c)
{
    tbuf = (u8 *)trackbuf;
    cache_ok = 0;                     /* another buffer, or someone else's data in it since */
    state = ST_IDLE; calibrated = c >= 0; cyl = (u8)(c >= 0 ? c : 0); stepped = 0; dly_left = 0;   /* the motor keeps its
                                                                       state: on after a read until rd_off */
    rd_tracks = rd_retries = 0;
    CRB = 0x08;
}

void rd_park(int target)
{
    if (state != ST_IDLE) return;
    if (!motor) {                      /* select the drive without starting the motor */
        DDRB = 0xff;
        PRB = 0xff;
        prb = 0xf7;
        PRB = prb;
        side_now = 0;
    }
    if (!calibrated) {
        int n = 0;
        while ((PRA_A & 0x10) && n++ < 90) { step(1); dly_start(4L * TICKS_MS); while (!dly_done()) ; }
        cyl = 0; calibrated = 1;
        dly_start(20L * TICKS_MS); while (!dly_done()) ;
    }
    if (cyl != target) {
        while (cyl != target) {
            step(cyl > target);
            if (cyl > target) cyl--; else cyl++;
            dly_start(4L * TICKS_MS);
            while (!dly_done()) ;
        }
        dly_start(20L * TICKS_MS);
        while (!dly_done()) ;
    }
    REG(ADKCON) = 0x7f00;              /* the disk bits of ADKCON back (the audio bits are not touched) */
}

int rd_busy(void) { return state != ST_IDLE; }
int rd_cyl(void) { return calibrated ? cyl : -1; }
long rd_info(void) { return info; }

int rd_start(void *d, long offset, long length)
{
    long a;
    if (state != ST_IDLE) return RD_E_BUSY;
    if ((offset | length) & 511 || offset < 0 || length <= 0 || offset + length > 901120L || ((u32)d & 1)) return RD_E_BUSY;
    a = offset >> 9;
    trk = 0;
    while (a >= 11) { a -= 11; trk++; }          /* no division */
    s_lo = (u8)a;
    sec_left = (u16)(length >> 9);
    s_hi = (u8)(s_lo + sec_left - 1 > 10 ? 10 : s_lo + sec_left - 1);
    dst = (u8 *)d;
    retry = 0; info = 0;
    if (motor && cache_ok && trk == cache_trk) {   /* the track is in the buffer: no seek, no read */
        tdst = dst;
        s_cur = s_lo;
        state = ST_DEC;
        return 0;
    }
    if (!motor) {
        motor_on();
        dly_start(500L * TICKS_MS);
        state = ST_SPIN;
    } else state = ST_SEEK;
    return 0;
}

static int fail(int code)              /* the request ends with an error */
{
    dma_stop();
    dly_stop();
    state = ST_IDLE;
    return result = code;
}

static int track_failed(int code)      /* read again (the second time after a recalibration) or give up */
{
    dma_stop();
    dly_stop();
    retry++;
    rd_retries++;
    info = (long)trk * 256 + retry;
    if (retry > 3) return fail(code);
    if (retry == 2) { calibrated = 0; steps = 0; state = ST_CAL; } else state = ST_GO;
    return RD_BUSY;
}

int rd_poll(void)
{
    switch (state) {
    case ST_IDLE:
        return result;
    case ST_SPIN:
        if (!dly_done()) return RD_BUSY;
        dly_start(1500L * TICKS_MS);   /* up to 1.5 s more for /RDY */
        state = ST_SPIN2;
        return RD_BUSY;
    case ST_SPIN2:
        if (PRA_A & 0x20 && !dly_done()) return RD_BUSY;   /* /RDY is low when the drive is ready */
        dly_stop();
        motor = 1;
        if (!calibrated) { steps = 0; state = ST_CAL; } else state = ST_SEEK;
        return RD_BUSY;
    case ST_CAL:                       /* towards track 0 until /TK0 */
        if (!dly_done()) return RD_BUSY;
        if (!(PRA_A & 0x10)) {
            cyl = 0; calibrated = 1; stepped = 1;
            state = ST_SEEK;
            return RD_BUSY;
        }
        if (steps++ >= 90) return fail(RD_E_NODISK);
        step(1);
        dly_start(4L * TICKS_MS);
        return RD_BUSY;
    case ST_SEEK: {
        u8 want = (u8)(trk >> 1);
        if (!dly_done()) return RD_BUSY;
        if (cyl != want) {
            step(cyl > want);
            if (cyl > want) cyl--; else cyl++;
            stepped = 1;
            dly_start(4L * TICKS_MS);
            return RD_BUSY;
        }
        if ((trk & 1) != side_now) { set_side(trk & 1); dly_start(1L * TICKS_MS); }
        if (stepped) { dly_start(20L * TICKS_MS); stepped = 0; }   /* the head settles */
        state = ST_GO;
        return RD_BUSY;
    }
    case ST_GO:
        if (!dly_done()) return RD_BUSY;
        tdst = dst;
        dma_start();
        dly_start(600L * TICKS_MS);    /* a revolution is 200 ms, plus the wait for the first sync */
        state = ST_DMA;
        return RD_BUSY;
    case ST_DMA:
        if (REG(INTREQR) & 2) {
            dma_stop();
            dly_stop();
            state = ST_SCAN;
            return RD_BUSY;
        }
        if (dly_done()) return track_failed(RD_E_SYNC);
        return RD_BUSY;
    case ST_SCAN:
        scan();
        cache_ok = 1; cache_trk = trk;
        s_cur = s_lo;
        state = ST_DEC;
        return RD_BUSY;
    case ST_DEC:
        if (!(have & (1 << s_cur)) || decode(secp[s_cur], (u32 *)(tdst + ((u16)(s_cur - s_lo) << 9)))) return track_failed(RD_E_DATA);
        if (++s_cur <= s_hi) return RD_BUSY;
        rd_tracks++;
        {   u16 n = (u16)(s_hi - s_lo + 1);
            dst += (u32)n << 9;
            sec_left -= n;
        }
        if (!sec_left) { state = ST_IDLE; return result = RD_OK; }
        trk++;
        s_lo = 0;
        s_hi = (u8)(sec_left > 11 ? 10 : sec_left - 1);
        retry = 0;
        state = ST_SEEK;
        return RD_BUSY;
    }
    return result;
}

int rd_read(void *d, long offset, long length)
{
    int r = rd_start(d, offset, length);
    if (r) return r;
    while ((r = rd_poll()) == RD_BUSY) ;
    return r;
}
