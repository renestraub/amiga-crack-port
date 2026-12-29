/* Own floppy loader (see rawdisk.h): drive control through CIA-B, one disk DMA per track, MFM decoding by the CPU,
 * two track buffers (the next track's DMA runs while the CPU decodes the last one).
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
 * drive without a ready line is tried anyway), 4 ms per step, 20 ms to settle after stepping, 1 ms after a side change.
 * CIA-A port A for the writer: bit 3 /WPRO (low = write protected), bit 2 /CHNG (low = the disk was removed; it stays
 * low until a step pulse with a disk in the drive). */
#include "rawdisk.h"
#include "mfm.h"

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

/* Two track buffers: the drive reads the next track of a request into one while the CPU decodes the other (the head
 * steps and settles meanwhile, the DMA runs by itself). rd_poll advances both parts: first the drive (cheap: a check, a
 * step pulse, the start of a DMA), then the decoder (the scan of a full buffer or one sector). */
enum { ST_IDLE, ST_SPIN, ST_SPIN2, ST_CAL, ST_SEEK, ST_GO, ST_DMA, ST_FULL };   /* the drive; ST_FULL: buffer rb holds track rtrk */

static u8 *bufs[2];
static u8 active;             /* a request runs */
static u8 dstate, motor, calibrated, cyl, prb, side_now, stepped, steps;
static u8 rtrk, rlast, rb;    /* the drive: the track it reads (or reads next), the request's last track, its buffer */
static u8 dec_run, db;        /* the decoder: decodes track trk from buffer db (0: waits for the drive) */
static u8 *dst, *tdst;        /* the next sector's place after this request's finished tracks / this track's start */
static u16 sec_left;          /* sectors of the request not yet finished */
static u8 trk, s_lo, s_hi, s_cur;
static u8 retry_cur, retry_next; /* reads again of track trk (decoded) / of trk + 1 (read ahead meanwhile): each track its own */
static u8 cache_ok[2], cache_trk[2]; /* buffer i holds track cache_trk[i], scanned (a packed load reads its header sector,
                                        then the rest of the file: its first track is read once) */
static const u32 *secp[2][11];/* per buffer: where the sectors' data begins (after the sync run) */
static u16 have[2];           /* per buffer: bit s = sector s found */
static u32 dly_left;
static long info;
static int result;

long rd_tracks, rd_retries;   /* statistics: tracks decoded, tracks read again */

#ifdef RD_FAULT                /* faked read errors for the tests (rawdisk.h) */
#ifdef RD_FAULT_CFG
#include "fault.h"             /* the game's fault build: RD_FAULT_INIT (port/scripts/amiga.sh FAULT=) */
#endif
#ifndef RD_FAULT_INIT
#define RD_FAULT_INIT {0, 0, 0}
#endif
static struct { u8 trk, cnt, kind; } ftab[RD_FAULTS] = { RD_FAULT_INIT };
long rd_faults;

void rd_fault(int i, int track, int count, int kind)
{
    ftab[i].trk = (u8)track; ftab[i].cnt = (u8)count; ftab[i].kind = (u8)kind;
}

static int fault(u8 t, u8 kind)       /* this read of track t fails */
{
    int i;
    for (i = 0; i < RD_FAULTS; i++) {
        if (ftab[i].cnt && ftab[i].trk == t && ftab[i].kind == kind) {
            if (ftab[i].cnt != RD_FAULT_ALWAYS) ftab[i].cnt--;
            rd_faults++;
            return 1;
        }
    }
    return 0;
}
#endif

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
    if (active) { dma_stop(); dly_stop(); active = 0; dstate = ST_IDLE; dec_run = 0; }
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
static void dma_start(void)           /* track rtrk into buffer rb */
{
    u8 *tbuf = bufs[rb];
    cache_ok[rb] = 0;                 /* the buffer is overwritten */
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

/* the sectors of buffer b (track trk): where their data begins (after the sync run), by the header's sector number */
static void scan(u8 b)
{
    const u16 *w = (const u16 *)bufs[b], *end = w + WORDS;
    const u32 **sp = secp[b];
    u16 h = 0;
    while (w < end) {
        const u32 *p;
        u32 x, inf;
        int k;
        if (*w++ != 0x4489) continue;
        while (w < end && *w == 0x4489) w++;
        if (end - w < 540) break;     /* the sector is cut off at the end of the buffer */
        p = (const u32 *)w;
        inf = ((p[0] & M) << 1) | (p[1] & M);
        if ((inf >> 24) != 0xff || (u8)(inf >> 16) != trk || (u8)(inf >> 8) >= 11) continue;
        for (x = 0, k = 0; k < 10; k++) x ^= p[k];
        if ((x & M) != (((p[10] & M) << 1) | (p[11] & M))) continue;   /* header checksum */
        sp[(u8)(inf >> 8)] = p;
        h |= (u16)(1 << (u8)(inf >> 8));
        w += 540;
    }
    have[b] = h;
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
void rd_init(void *trackbufs, int c)
{
    bufs[0] = (u8 *)trackbufs;
    bufs[1] = (u8 *)trackbufs + RD_BUF_SIZE;
    cache_ok[0] = cache_ok[1] = 0;    /* other buffers, or someone else's data in them since */
    active = 0; dstate = ST_IDLE; dec_run = 0;
    calibrated = c >= 0; cyl = (u8)(c >= 0 ? c : 0); stepped = 0; dly_left = 0;   /* the motor keeps its state: on after
                                                                                     a read until rd_off */
    rd_tracks = rd_retries = 0;
    CRB = 0x08;
}

void rd_park(int target)
{
    if (active) return;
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

int rd_busy(void) { return active; }
int rd_cyl(void) { return calibrated ? cyl : -1; }
long rd_info(void) { return info; }

static void drive_next(void)           /* the drive to track rtrk (into buffer rb), if the request has it */
{
    if (rtrk > rlast) { dstate = ST_IDLE; return; }
    if (!motor) {
        motor_on();
        dly_start(500L * TICKS_MS);
        dstate = ST_SPIN;
    } else dstate = ST_SEEK;
}

int rd_start(void *d, long offset, long length)
{
    long a;
    if (active) return RD_E_BUSY;
    if ((offset | length) & 511 || offset < 0 || length <= 0 || offset + length > 901120L || ((u32)d & 1)) return RD_E_BUSY;
    a = offset >> 9;
    trk = 0;
    while (a >= 11) { a -= 11; trk++; }          /* no division */
    s_lo = (u8)a;
    sec_left = (u16)(length >> 9);
    s_hi = (u8)(s_lo + sec_left - 1 > 10 ? 10 : s_lo + sec_left - 1);
    a = (offset + length - 1) >> 9;
    rlast = 0;
    while (a >= 11) { a -= 11; rlast++; }
    dst = (u8 *)d;
    retry_cur = retry_next = 0; info = 0;
    active = 1;
    rtrk = trk;
    rb = 0;
    dec_run = 0;
    if (motor && ((cache_ok[0] && cache_trk[0] == trk) || (cache_ok[1] && cache_trk[1] == trk))) {
        db = (cache_ok[0] && cache_trk[0] == trk) ? 0 : 1;   /* the track is in a buffer: no seek, no read */
        dec_run = 1;
        tdst = dst;
        s_cur = s_lo;
        rtrk++;
        rb = (u8)(db ^ 1);
    }
    drive_next();
    return 0;
}

static int fail(int code)              /* the request ends with an error */
{
    dma_stop();
    dly_stop();
    active = 0; dstate = ST_IDLE; dec_run = 0;
    return result = code;
}

static int again(int code, u8 t)       /* the drive reads track t again (the second time after a recalibration) or gives up */
{
    u8 n = t == trk ? ++retry_cur : ++retry_next;   /* t: the decoded track, or the one read ahead */
    rd_retries++;
    info = (long)t * 256 + n;
    if (n > 3) return fail(code);
    rtrk = t;
    if (n == 2 || !calibrated) {       /* (!calibrated: a calibration runs, for the other track: it goes on, cyl is not known) */
        calibrated = 0; steps = 0; dstate = ST_CAL;
    } else dstate = ST_SEEK;
    return RD_BUSY;
}

/* the drive's part of a poll: RD_BUSY, or the error the request ended with */
static int drive(void)
{
    switch (dstate) {
    case ST_SPIN:
        if (!dly_done()) return RD_BUSY;
        dly_start(1500L * TICKS_MS);   /* up to 1.5 s more for /RDY */
        dstate = ST_SPIN2;
        return RD_BUSY;
    case ST_SPIN2:
        if (PRA_A & 0x20 && !dly_done()) return RD_BUSY;   /* /RDY is low when the drive is ready */
        dly_stop();
        motor = 1;
        if (!calibrated) { steps = 0; dstate = ST_CAL; } else dstate = ST_SEEK;
        return RD_BUSY;
    case ST_CAL:                       /* towards track 0 until /TK0 */
        if (!dly_done()) return RD_BUSY;
        if (!(PRA_A & 0x10)) {
            cyl = 0; calibrated = 1; stepped = 1;
            dstate = ST_SEEK;
            return RD_BUSY;
        }
        if (steps++ >= 90) return fail(RD_E_NODISK);
        step(1);
        dly_start(4L * TICKS_MS);
        return RD_BUSY;
    case ST_SEEK: {
        u8 want = (u8)(rtrk >> 1);
        if (!dly_done()) return RD_BUSY;
        if (cyl != want) {
            step(cyl > want);
            if (cyl > want) cyl--; else cyl++;
            stepped = 1;
            dly_start(4L * TICKS_MS);
            return RD_BUSY;
        }
        if ((rtrk & 1) != side_now) { set_side(rtrk & 1); dly_start(1L * TICKS_MS); }
        if (stepped) { dly_start(20L * TICKS_MS); stepped = 0; }   /* the head settles */
        dstate = ST_GO;
        return RD_BUSY;
    }
    case ST_GO:
        if (!dly_done()) return RD_BUSY;
#ifdef RD_FAULT
        if (fault(rtrk, RD_F_SYNC)) return again(RD_E_SYNC, rtrk);
#endif
        dma_start();
        dly_start(600L * TICKS_MS);    /* a revolution is 200 ms, plus the wait for the first sync */
        dstate = ST_DMA;
        return RD_BUSY;
    case ST_DMA:
        if (REG(INTREQR) & 2) {
            dma_stop();
            dly_stop();
            dstate = ST_FULL;
            return RD_BUSY;
        }
        if (dly_done()) { dma_stop(); return again(RD_E_SYNC, rtrk); }
        return RD_BUSY;
    }
    return RD_BUSY;                    /* ST_IDLE, ST_FULL: waits for the decoder */
}

static int data_failed(void)           /* a sector of track trk missing or wrong: read it again */
{
    if (dstate == ST_DMA) { dma_stop(); dly_stop(); }   /* the next track's read stops; a step's or the settling's delay
                                                           runs on (the head needs it) */
    cache_ok[0] = cache_ok[1] = 0;
    dec_run = 0;
    return again(RD_E_DATA, trk);
}

int rd_poll(void)
{
    int r;
    if (!active) return result;
    r = drive();
    if (r != RD_BUSY) return r;
    if (!dec_run) {                    /* the decoder waits for track trk (the drive reads it: rtrk == trk) */
        if (dstate != ST_FULL) return RD_BUSY;
        db = rb;
        scan(db);
#ifdef RD_FAULT
        if (fault(trk, RD_F_DATA)) have[db] &= (u16)~(1 << s_hi);   /* its last sector of the request is missing */
#endif
        cache_ok[db] = 1; cache_trk[db] = trk;
        tdst = dst;
        s_cur = s_lo;
        dec_run = 1;
        rtrk++;                        /* the next track into the other buffer, while this one is decoded */
        rb = (u8)(db ^ 1);
        drive_next();
        return RD_BUSY;
    }
    if (!(have[db] & (1 << s_cur)) || decode(secp[db][s_cur], (u32 *)(tdst + ((u16)(s_cur - s_lo) << 9)))) return data_failed();
    if (++s_cur <= s_hi) return RD_BUSY;
    rd_tracks++;
    {   u16 n = (u16)(s_hi - s_lo + 1);
        dst += (u32)n << 9;
        sec_left -= n;
    }
    dec_run = 0;
    if (!sec_left) { active = 0; dstate = ST_IDLE; return result = RD_OK; }
    trk++;
    s_lo = 0;
    s_hi = (u8)(sec_left > 11 ? 10 : sec_left - 1);
    retry_cur = retry_next;            /* the track read ahead is the decoded one now */
    retry_next = 0;
    return RD_BUSY;
}

int rd_read(void *d, long offset, long length)
{
    int r = rd_start(d, offset, length);
    if (r) return r;
    while ((r = rd_poll()) == RD_BUSY) ;
    return r;
}

/* ---------------------------------------------------------------- the writer (v2) */
long rd_writes;

static void wait_ticks(u32 t) { dly_start(t); while (!dly_done()) ; }

static int wfail(int code)             /* a write ends with an error: the DMA off, the head stays where it is */
{
    REG(DSKLEN) = 0x4000;
    REG(DMACON) = 0x0010;
    REG(INTREQ) = 0x0002;
    REG(ADKCON) = 0x7f00;
    dly_stop();
    return code;
}

int rd_write(const void *src, int track)
{
    u8 want;
    int n;
    if (active || track < 0 || track > 159 || !bufs[0]) return RD_E_BUSY;
    want = (u8)(track >> 1);
    info = (long)track << 8;
    cache_ok[0] = cache_ok[1] = 0;     /* the first buffer gets the MFM */
    mfm_track((void *)bufs[0], (const unsigned char *)src, track);
#ifdef RD_FAULT
    if (fault((u8)track, RD_F_WBAD)) bufs[0][4 * (MFM_PREGAP + 16) + 1] ^= 0x04;   /* data bit 18 of sector 0's first
                                                                                        odd data long: its data checksum
                                                                                        fails on reading */
#endif
    if (!motor) {                      /* spin-up as for a read: 500 ms, then up to 1.5 s for /RDY */
        motor_on();
        wait_ticks(500L * TICKS_MS);
        dly_start(1500L * TICKS_MS);
        while ((PRA_A & 0x20) && !dly_done()) ;
        dly_stop();
        motor = 1;
    } else PRB = prb;                  /* selected (it stays so after a read; the status lines need it) */
    pause();
    /* a disk taken out since the last step: before any step (a step with a disk in would clear the flag) */
    if (!(PRA_A & 0x04)) return wfail(RD_E_CHANGE);
#ifdef RD_FAULT
    if (fault((u8)track, RD_F_CHANGE)) return wfail(RD_E_CHANGE);
#endif
    if (!calibrated) {
        for (n = 0; PRA_A & 0x10; n++) {
            if (n >= 90) return wfail(RD_E_NODISK);
            step(1);
            wait_ticks(4L * TICKS_MS);
        }
        cyl = 0; calibrated = 1; stepped = 1;
    }
    while (cyl != want) {
        step(cyl > want);
        if (cyl > want) cyl--; else cyl++;
        stepped = 1;
        wait_ticks(4L * TICKS_MS);
    }
    if ((track & 1) != side_now) { set_side(track & 1); wait_ticks(1L * TICKS_MS); }
    if (stepped) { wait_ticks(20L * TICKS_MS); stepped = 0; }   /* the head settles */
    if (!(PRA_A & 0x04)) return wfail(RD_E_CHANGE);   /* taken out during the seek (an empty drive reports /WPRO low) */
    if (!(PRA_A & 0x08)) return wfail(RD_E_WPROT);
#ifdef RD_FAULT
    if (fault((u8)track, RD_F_WPROT)) return wfail(RD_E_WPROT);
    if (fault((u8)track, RD_F_WSKIP)) { rd_writes++; return RD_OK; }
    if (fault((u8)track, RD_F_WDMA)) { wait_ticks(600L * TICKS_MS); return wfail(RD_E_WDMA); }
#endif
    REG(DMACON) = 0x0010;              /* disk DMA off */
    REG(INTREQ) = 0x0002;
    REG(ADKCON) = 0x7f00;
    /* MFM precompensation as trackdisk: none on the outer cylinders 0..39, 140 ns on the inner ones; MFMPREC, FAST (2 us
       per bit); no WORDSYNC (a write starts at once) */
    REG(ADKCON) = (u16)(want >= 40 ? 0xb100 : 0x9100);
    REG(DSKPTH) = (u16)((u32)bufs[0] >> 16);
    REG(DSKPTL) = (u16)(u32)bufs[0];
    REG(DSKLEN) = 0x4000;
    REG(DMACON) = 0x8210;              /* DMAEN + DSKEN */
    REG(DSKLEN) = 0xc000 | (MFM_TRACK_LONGS * 2);   /* DMAEN + WRITE, in words */
    REG(DSKLEN) = 0xc000 | (MFM_TRACK_LONGS * 2);   /* the second write starts it */
    dly_start(600L * TICKS_MS);        /* 205 ms of data */
    while (!(REG(INTREQR) & 2)) if (dly_done()) return wfail(RD_E_WDMA);
    dly_stop();
    wait_ticks(2L * TICKS_MS);         /* DSKBLK comes with the last word fetched: Paula still sends it (and the erase
                                          head trails the write head) before the write gate may close */
    wfail(0);                          /* the DMA off, the disk bits of ADKCON back */
    if (!(PRA_A & 0x04)) return RD_E_CHANGE;   /* taken out during the write */
    rd_writes++;
    return RD_OK;
}
