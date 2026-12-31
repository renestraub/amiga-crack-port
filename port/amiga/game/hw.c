/* New Amiga version: hardware helpers shared by the screens (see hw.h): blitter wait, raster line, keyboard, mouse
 * buttons, copper and sprite helpers, setting up the machine (the OS is gone since the bootblock, boot/boot.s). */
#include "hw.h"
#include "rawdisk.h"
#include "hilist.h"   /* HL_TRACK1, HL_TRACK2: the only tracks disk_write writes */

extern void fault(void);          /* runtime.s: the vector of every exception we do not use */

cg_u16 spr_null[4];
static cg_u16 cop_black[40];   /* while a load overwrites the shown memory: no bitplanes, black, empty sprites */
static volatile int music_on;  /* v2: started, not stopped (the music player below); read by the interrupt (music_tick_irq):
                                  volatile, so music_stop clears it before it disables the interrupt (code review L22) */
#define VEC ((volatile cg_u32 *)0)   /* the exception vectors (at 0 on every CPU: boot.s sets the VBR); level 3 = 27, level 4 = 28;
                                        cppcheck reads a write there as a null pointer: each use carries a suppression */
#define VEC_L3 27
#define VEC_L4 28
static void vbl_irq_on(void);  /* the music's vertical blank interrupt (below) */
static void vbl_irq_off(void);
static volatile int music_auto_on;   /* our vertical blank handler ticks the music (shared with it: volatile) */

void bwait(void)   /* DMACONR bit 14; read twice for the early Agnus */
{
    (void)REG(DMACONR);
    while (REG(DMACONR) & 0x4000) ;
}

int line(void) { return ((REG(VPOSR) & 1) << 8) | (REG(VHPOSR) >> 8); }

void wait_line(int y)
{
#ifdef PROFILE   /* emulator tests: no raster beam */
    return;
#endif
    while (line() == y) ;   /* a short frame must not run twice */
    while (line() != y) ;
}

/* CIA-B TOD counts the lines (HSYNC), also while the blitter holds the bus */
static cg_u32 tod(void)
{
    cg_u32 h = CIAB_TODHI, m = CIAB_TODMID, l = CIAB_TODLO;   /* reading HI latches until LO is read */
    return (h << 16) | (m << 8) | l;
}

/* wait_line, returns the frames since the last call: 1, or more when the work since then overran line y (the
 * caller steps its logic that many times, so the speed stays right; first call after a pause: 1) */
static cg_u32 tod_last;
int wait_frame(int y)
{
    cg_u32 t, d;
    int n = 0;
    wait_line(y);
#ifdef PROFILE
    return 1;
#endif
    t = tod();
    d = (t - tod_last) & 0xffffff;
    tod_last = t;
    if (d > 4 * 313) return 1;
    for (d += 156; d >= 313; d -= 313) n++;   /* PAL: 313 lines */
    return n ? n : 1;
}

void timing_end(Timing *t, int n)
{
#ifndef PROFILE
    cg_u32 d;
    bwait();
    d = (tod() - tod_last) & 0xffffff;
    if (d > 0xffff) d = 0xffff;
    if (d > t->max) t->max = (cg_u16)d;
    if (n > 1) t->over++;
    t->frames++;
    t->sum += d;
#endif
}

/* keyboard without the OS (interrupts are off): a byte in the CIA-A serial register = one key event; acknowledge it
 * by pulling KDAT low for at least 85 us (serial port as output). Returns the raw key code, bit 7 set = released;
 * -1 = nothing. */
int read_key(void)
{
    cg_u8 c;
    int l;
    if (!(CIAA_ICR & 0x08)) return -1;
    c = CIAA_SDR;
#ifdef PROFILE
    CIAA_ICR = 0;   /* the emulator of the tests does not clear the flag on reading */
#endif
    CIAA_CRA |= 0x40;
    l = line();
#ifndef PROFILE   /* (the emulator tests have no raster beam) */
    for (;;) {   /* 3 raster lines = 192 us */
        int d = line() - l;
        if (d < 0) d += 313;
        if (d >= 3) break;
    }
#endif
    CIAA_CRA &= 0xbf;
    c = (cg_u8)~c;
    return ((c >> 1) | (c << 7)) & 0xff;
}

int mouse_left(void) { return !(CIAA_PRA & 0x40); }
int mouse_right(void) { return !(REG(POTINP) & 0x400); }

static cg_u16 *cop_lim;   /* where the end word of the list being built must still fit (cop_begin) */
void cop_begin(cg_u16 *list, int n) { cop_lim = list + n - 2; }
cg_u16 *cmove(cg_u16 *p, cg_u16 reg, cg_u16 val)
{
    if (p + 2 > cop_lim) halt(0xf0f);
    p[0] = reg; p[1] = val;
    return p + 2;
}
cg_u16 *cop_wait(cg_u16 *p, cg_u16 vh)
{
    if (p + 2 > cop_lim) halt(0xf0f);
    p[0] = vh; p[1] = 0xfffe;
    return p + 2;
}

/* sprite control words: vstart v, hstart byte h (screen x = 2 h - SPR_X0, H0 = 0), rows; rows 0 = off */
void spr_pos(cg_u16 *s, cg_s32 v, cg_s32 h, cg_s32 rows)
{
    cg_s32 e = v + rows;
    if (rows <= 0) { s[0] = 0; s[1] = 0; return; }
    s[0] = (cg_u16)(((v & 255) << 8) | (h & 255));
    s[1] = (cg_u16)(((e & 255) << 8) | (((v >> 8) & 1) << 2) | (((e >> 8) & 1) << 1));
}

void set_copper(cg_u16 *list)
{
    REG(COP1LCH) = (cg_u16)((cg_u32)list >> 16); REG(COP1LCL) = (cg_u16)(cg_u32)list; REG(COPJMP1) = 0;
    REG(DMACON) = 0x83e0;   /* bitplanes, copper, blitter, sprites */
}

void halt(cg_u16 colour) { for (;;) REG(COLOR00) = colour; }

void screen_black(void) { set_copper(cop_black); }

void blit_clear(cg_u8 *d, int rows, int words, int mod)
{
    bwait();
    REG(BLTCON0) = 0x0100; REG(BLTCON1) = 0; REG(BLTDMOD) = (cg_u16)mod;
    bptr(BLTDPTH, d);
    REG(BLTSIZE) = (cg_u16)((rows << 6) | words);
}

void sys_init(void)
{
    cg_u16 *p = cop_black;
    int i;
    cop_begin(cop_black, 40);
    LOADLOG->n = 0;
    /* cppcheck-suppress nullPointer ; VEC: the vector table at address 0 */
    for (i = 2; i < 48; i++) VEC[i] = (cg_u32)fault;
    p = cmove(p, BPLCON0, 0x0200); p = cmove(p, COLOR00, 0);
    for (i = 0; i < 8; i++) {
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)((cg_u32)spr_null >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)(cg_u32)spr_null);
    }
    COP_END(p, cop_black, 40);
}

/* no interrupts, no DMA except the blitter (once, at the start; the boot code has shut the OS down) */
void sys_takeover(void)
{
    REG(INTENA) = 0x7fff; REG(INTREQ) = 0x7fff; REG(DMACON) = 0x7fff;
    REG(DMACON) = 0x8640;   /* blitter DMA on at once (else bwait never ends), blitter nasty as the originals */
}

/* v2: the memory the program has not set yet to 0 (once, after sys_takeover, before the first load): a defined state at
 * every start instead of what the OS left there, so bugs reading memory nothing wrote show the same way each time.
 * Cleared: the end of the BSS (link.ld __end) .. MEM_TOP (the track buffers, every screen's memory, TIMING, LOADLOG); kept:
 * $0..$FFF (vectors, the bench's counters, the loading screen, the stack), code + data, the BSS (start.s cleared it).
 * The blitter, in blits of 64 KB (1024 rows of 32 words; BLTSIZE 0 = 1024 rows), ~0.1 s. */
extern char _end[];   /* link.ld __end */

static void clear_range(cg_u8 *d, cg_u8 *e)
{
    cg_u32 n;
    d = (cg_u8 *)(((cg_u32)d + 1) & ~1ul);   /* the blitter writes words */
    n = (cg_u32)(e - d);
    while (n >= 0x10000ul) { blit_clear(d, 1024, 32, 0); d += 0x10000ul; n -= 0x10000ul; }
    if (n >= 64) { blit_clear(d, (int)(n >> 6), 32, 0); d += n & ~63ul; n &= 63; }
    if (n >= 2) blit_clear(d, 1, (int)(n >> 1), 0);
}

void mem_clear(void)
{
    clear_range((cg_u8 *)_end, (cg_u8 *)MEM_TOP);
    bwait();
}

/* v2: the bootblock's loading screen (boot.s; MEM_BOOTSCR: the bar's row at the start, the copper list at BOOT_COP) stays
 * on while the program loads until intro 2 (v2: no intro 1): the blocking loads keep it (no black copper list) and fill
 * the bar from BOOT_BAR_PX to its end, BAR_STEP per track read (BAR_TRACKS: the high score list, the music's and intro
 * 2's packed files; v2: the hall of fame's two copies) */
#define BAR_W 160
#define TRK(o, l) (((o) + (l) - 1) / 5632 - (o) / 5632 + 1)   /* tracks of a read of l bytes at offset o */
#define TRK_PK(o, n) (TRK(o, 512) + TRK((o) + 512, ((LZ_HEAD + (n) + 511) & ~511) - 512))   /* a packed file: header, rest */
#define BAR_TRACKS (TRK(HL_DISK1, 2048) + TRK(HL_DISK2, 2048) + TRK_PK(MUSIC_DISK, MUSIC_PK) + TRK_PK(INTRO2_DISK, INTRO2_PK))
#define BAR_STEP (((BAR_W - BOOT_BAR_PX) << 8) / BAR_TRACKS)
static cg_u8 bar_on;
static cg_u16 bar_fix;        /* the bar's end, 1/256 pixels */
static long bar_seen;         /* rd_tracks shown */

void boot_screen(void)
{
    cg_u32 a = (cg_u32)(MEM_BOOTSCR + BOOT_COP);
    REG(COP1LCH) = (cg_u16)(a >> 16); REG(COP1LCL) = (cg_u16)a;   /* the copper is still in it: no COPJMP1 */
    REG(DMACON) = 0x8380;     /* copper, bitplanes (sys_takeover stopped them; no sprites) */
    bar_fix = BOOT_BAR_PX << 8;
    bar_on = 1;
}

void boot_screen_end(void) { bar_on = 0; }

static void bar_poll(void)    /* the tracks read since the last call into the bar */
{
    cg_u8 *row = MEM_BOOTSCR;
    cg_u16 px, i;
    if (!bar_on || bar_seen == rd_tracks) return;
    for (; bar_seen != rd_tracks; bar_seen++) {
        if (bar_fix < (BAR_W << 8)) bar_fix += BAR_STEP;
    }
    px = bar_fix >> 8;
    if (px > BAR_W) px = BAR_W;
    for (i = 0; i < (px >> 3); i++) row[i] = 0xff;
    if (px & 7) row[px >> 3] |= (cg_u8)(0xff00 >> (px & 7));
}

/* ---------------------------------------------------------------- the music player (intro 2, menu, hall of fame) */
CmPlayer music_player;        /* the C player (runtime.s music_level4 hands it the audio interrupts) */
static int music_res;        /* the music file lies at MUSIC (memmap.h: the same address in intro 2, menu, hall of fame) */
cg_u8 sound_music = 1, sound_effects = 1;


void music_load(void)   /* the file from disk unless it is there */
{
    if (music_res) return;
    disk_check(load_packed(MUSIC, MUSIC_DISK));
    cm_init(&music_player, MUSIC, MUSIC_LEN, MUSIC_BASE, 0, 0);   /* the original file: its pointers are for $20000, read as offsets */
    music_res = 1;
}

void music_gone(void) { music_res = 0; }

void music_start(int song)
{
    int c;
    for (c = 0; c < 4; c++) REG(0xa8 + 16 * c) = 0;
    /* cppcheck-suppress nullPointer ; VEC: the vector table at address 0 */
    VEC[VEC_L4] = (cg_u32)music_level4;   /* before the song: cm_song enables the audio interrupts */
    cm_song(&music_player, song);   /* also the master volume $80 */
    music_on = 1;
}

int music_playing(void) { return music_on; }

void music_song(int song) { cm_song(&music_player, song); }
cg_u32 music_ticks;           /* statistics: ticks of the player (read by the emulator tests from the map) */
static void do_tick(void) { cm_tick(&music_player); music_ticks++; }
void music_tick_irq(void) { if (music_on) do_tick(); }   /* from the vertical blank handler (music_irq.s) */
void music_tick(void) { if (music_on && !music_auto_on) do_tick(); }   /* by hand (intro 2: ticked from its counter 466) */
void music_volume(int v) { music_player.volume = (cg_u16)v; }

/* The music ticked by a vertical blank interrupt of our own (level 3, vector 27), as the original's player was: it
 * goes on during loads, unpacking and the set-up of a screen, whatever the main program does. */
static void vbl_irq_on(void)
{
    /* cppcheck-suppress nullPointer ; VEC: the vector table at address 0 */
    VEC[VEC_L3] = (cg_u32)music_vbl_irq;
    REG(INTREQ) = 0x0020;
    REG(INTENA) = 0xc020;   /* master + vertical blank */
    music_auto_on = 1;
}

static void vbl_irq_off(void)
{
    REG(INTENA) = 0x0020;
    music_auto_on = 0;
}

void music_continue_irq(void)   /* a music ticked by hand (intro 2) goes on, ticked by the interrupt (menu: it plays on) */
{
    if (music_on && !music_auto_on) vbl_irq_on();
}

void music_start_irq(int song)   /* music_start, then ticked by the interrupt (menu, hall of fame) */
{
    music_start(song);
    vbl_irq_on();
}

void music_stop(void)
{
    int c;
    if (!music_on) return;
    music_on = 0;
    if (music_auto_on) vbl_irq_off();
    cm_cleanup(&music_player);   /* audio interrupts off */
    REG(DMACON) = 0x000f;  /* audio DMA off (the cleanup leaves it on) */
    for (c = 0; c < 4; c++) REG(0xa8 + 16 * c) = 0;
}

/* LZ unpacking: lz_unpack in runtime.s (format: port/tools/amiga/lzpack.py) */

static cg_u32 lzhead[128];   /* the first disk block of a packed file: unpacked size, packed size, need, checksum */

/* The own disk loader (rawdisk.c) for the level pictures: the machine stays ours, the picture and the sound go on during
 * the transfer. bg_start begins a packed file in the background (the first block, then the rest), bg_poll advances it
 * (once per frame, one sector or one track scan, at most about 3 ms), bg_finish waits for the end and unpacks. The
 * packed file lies in `buf` (it is not unpacked in place, so the old picture stays usable until bg_finish).
 * The head stays where the loader left it (raw_cyl, -1 = not known: the first read, or after an error, calibrates it).
 * A blocking load or bg_abort stops a running background load (raw_abort). */
cg_u16 raw_ok, raw_fail, raw_err, raw_retries;   /* statistics (read by the emulator tests from the map) */
cg_u16 wr_ok, wr_fail, wr_err;      /* v2: the same of the writes (disk_write) */
static int raw_cyl = -1;            /* the cylinder the loader left the head at (-1: not known; the bootblock's trackdisk read left it anywhere) */
static cg_u8 bg_state;              /* BG_IDLE .. BG_FAIL */
static cg_u8 *bg_buf;
static long bg_off;
static void load_log(long offset, cg_u32 t0);
static long bg_max;                 /* largest packed file (bytes, rounded to blocks) that fits the buffer */
static cg_u32 bg_umax;              /* largest unpacked size the destination takes */
enum { BG_IDLE, BG_HEAD, BG_BODY, BG_DONE, BG_FAIL };
#define BG_MAX 24576L               /* the largest packed picture (memmap.h MEM_G_NEXT, make_gamedata.py PIC_MAX) */

static void raw_abort(void)   /* stop a running background load */
{
    if (bg_state == BG_HEAD || bg_state == BG_BODY) { rd_off(); raw_cyl = -1; bg_state = BG_IDLE; }   /* the head is unknown */
}

static void bg_end(int err)
{
    raw_cyl = err ? -1 : rd_cyl();
    rd_off();   /* the game plays on after it: the motor off */
    if (err) { raw_fail++; raw_err = (cg_u16)err; bg_state = BG_FAIL; }
    else { raw_ok++; bg_state = BG_DONE; }
}

/* the general form: a packed file of at most `max` bytes in buf, unpacked size at most `umax` */
void bg_start_ex(cg_u8 *buf, long offset, long max, cg_u32 umax)
{
    int err;
    if (bg_state == BG_HEAD || bg_state == BG_BODY) raw_abort();
#ifdef PROFILE   /* the emulator tests have no disk (a load would never end): nothing starts, bg_finish fails and its caller's
                  * load_packed returns at once (the tests preload the data) */
    bg_state = BG_FAIL;
    return;
#endif
    bg_buf = buf; bg_off = offset; bg_max = max; bg_umax = umax;
    rd_init(MEM_TRACKS, raw_cyl);
    err = rd_start(buf, offset, 512);
    if (err) bg_end(err); else bg_state = BG_HEAD;
}

void bg_start(cg_u8 *buf, long offset)   /* the level pictures (game.c) */
{
    bg_start_ex(buf, offset, BG_MAX, 5 * 26 * 194);
}

int bg_poll(void)   /* 1 = running, 0 = nothing running (finished, failed or not started) */
{
    int r;
    if (bg_state != BG_HEAD && bg_state != BG_BODY) return 0;
    r = rd_poll();
    if (r == RD_BUSY) return 1;
    if (r) { bg_end(r); return 0; }
    if (bg_state == BG_HEAD) {
        const cg_u32 *h = (const cg_u32 *)bg_buf;
        cg_u32 total = (LZ_HEAD + h[1] + 511) & ~511u;
        if (total > (cg_u32)bg_max || h[0] > bg_umax) { bg_end(98); return 0; }   /* does not fit */
        if (total > 512) {
            r = rd_start(bg_buf + 512, bg_off + 512, (long)(total - 512));
            if (r) { bg_end(r); return 0; }
            bg_state = BG_BODY;
            return 1;
        }
    }
    bg_end(0);
    return 0;
}

/* wait for the end of the load and unpack it to dst; 0 or an error (the caller may use load_packed) */
int bg_finish(cg_u8 *dst)
{
    int err = 1;
    cg_u32 t0 = tod();
    while (bg_poll()) ;
    if (bg_state == BG_DONE) {
        const cg_u32 *h = (const cg_u32 *)bg_buf;
#ifndef PROFILE
        if (lz_sum(h + 4, h[1] >> 2) != h[3]) {   /* damaged: the caller loads it again (load_packed, with retries) */
            bg_state = BG_IDLE;
            raw_fail++;
            raw_err = DISK_E_SUM;
            return DISK_E_SUM;
        }
        lz_unpack(bg_buf + LZ_HEAD, dst, dst + h[0]);
#endif
        err = 0;
        load_log(bg_off | LOADLOG_BG, t0);   /* the wait for the rest of a background load + the unpacking */
    }
    bg_state = BG_IDLE;
    return err;
}

void bg_abort(void) { raw_abort(); bg_state = BG_IDLE; }

/* The own loader, blocking (the machine stays ours: no black copper list, no OS). A playing music (menu <-> hall of
 * fame: it plays on) is ticked once per frame while the loader waits and between the pieces of the unpacking; the OS
 * did that with its vertical blank server. */
/* The own loader, blocking (the machine stays ours: no black copper list, no OS). A playing music is ticked by its
 * vertical blank interrupt meanwhile (music_start_irq), also during the unpacking. */
static int raw_read(void *d, long offset, long length)
{
    int r = rd_start(d, offset, length);
    if (r) return r;
    while ((r = rd_poll()) == RD_BUSY) bar_poll();
    bar_poll();
    return r;
}

static void raw_begin(void)
{
    if (bg_state == BG_HEAD || bg_state == BG_BODY) raw_abort();
    rd_init(MEM_TRACKS, raw_cyl);
    bar_seen = 0;   /* rd_init counts the tracks from 0 */
}

static void raw_finish(int err)   /* after a blocking read: the motor stays on (the next load of the screen starts at once,
                                     no spin-up of 500 ms); the screen switches it off after its last load (disk_idle) */
{
    raw_cyl = err ? -1 : rd_cyl();
    if (err) { rd_off(); raw_fail++; raw_err = (cg_u16)err; } else raw_ok++;
}

void disk_idle(void)   /* the loads of a screen are done: the motor off, unless a background load runs (bg_end does it) */
{
    if (bg_state != BG_HEAD && bg_state != BG_BODY) rd_off();
}

/* One try of a packed file with the own loader: the header, then the file to the top of the memory (LOAD_TOP minus its
 * size) and unpacked in place (the packer checked that the output never overtakes the input when the packed data lies at
 * least `need` above dst). The track buffers (MEM_TRACKS) lie below the screens' memory, the BSS too: never in the way. */
static int raw_try_packed(cg_u8 *dst, long offset, cg_u32 *usize)
{
    cg_u32 total, i;
    cg_u8 *src;
    int err;
    raw_begin();
    err = raw_read(lzhead, offset, 512);
    total = (LZ_HEAD + lzhead[1] + 511) & ~511u;
    src = (cg_u8 *)(LOAD_TOP - total);
    if (!err && (total > (cg_u32)((cg_u8 *)LOAD_TOP - dst) || dst + lzhead[0] > (cg_u8 *)LOAD_TOP || (cg_u32)(src - dst) < lzhead[2]))
        err = 98;   /* does not fit (the first test: src below dst, a broken header) */
    if (!err) {
        for (i = 0; i < 128; i++) ((cg_u32 *)src)[i] = lzhead[i];
        if (total > 512) err = raw_read(src + 512, offset + 512, (long)(total - 512));
    }
    if (!err && lz_sum((const cg_u32 *)(src + LZ_HEAD), lzhead[1] >> 2) != lzhead[3]) err = DISK_E_SUM;   /* damaged */
    raw_finish(err);
    if (err) return err;
    lz_unpack(src + LZ_HEAD, dst, dst + lzhead[0]);
    *usize = lzhead[0];
    return 0;
}

#define RAW_RETRIES 3   /* a failed load is tried again up to 3 times (the head is calibrated again: raw_finish) before the caller gives up */

static void load_log(long offset, cg_u32 t0)   /* hw.h LoadLog: one blocking load done */
{
    cg_u32 *e = LOADLOG->e + 2 * (LOADLOG->n & (LOADLOG_N - 1));
    e[0] = (cg_u32)offset;
    e[1] = (tod() - t0) & 0xffffff;
    LOADLOG->n++;
}

/* A packed file to dst, blocking (the machine stays ours; the black copper list shows meanwhile, the load overwrites
 * memory the shown screen may use). Returns 0, or the error after the retries (the callers stop with the error screen: disk_check). */
int load_packed(cg_u8 *dst, long offset)
{
    cg_u32 n, t0;
    int err, i;
#ifdef PROFILE   /* the tests preload the data */
    return 0;
#endif
    bwait();
    if (!bar_on) set_copper(cop_black);   /* (the loading screen stays: boot_screen) */
    t0 = tod();
    for (i = 0; ; i++) {
        err = raw_try_packed(dst, offset, &n);
        if (!err) load_log(offset, t0);
        if (!err || err >= 98 || i == RAW_RETRIES) return err;   /* 98: the file does not fit, a retry cannot help */
        raw_retries++;
    }
}

/* plain data (blocks of 512 bytes), same retries; the machine must be ours (sys_takeover), the screen is not touched */
int disk_read(void *buf, long offset, long length)
{
    int err, i;
    cg_u32 t0;
#ifdef PROFILE
    return 0;
#endif
    t0 = tod();
    for (i = 0; ; i++) {
        raw_begin();
        err = raw_read(buf, offset, length);
        raw_finish(err);
        if (!err) load_log(offset, t0);
        if (!err || i == RAW_RETRIES) return err;
        raw_retries++;
    }
}

static int block_table(cg_u8 *dst, const cg_u8 **tbl, int n)   /* the entry table of a block */
{
    const cg_u32 *t = (const cg_u32 *)dst;
    int i;
    if (t[0] != (cg_u32)(8 * n)) return 99;   /* table of another layout: the disk does not fit the program */
    for (i = 0; i < n; i++) tbl[i] = dst + t[2 * i];
    return 0;
}

int load_block(cg_u8 *dst, long offset, const cg_u8 **tbl, int n)
{
    int err = load_packed(dst, offset);
    return err ? err : block_table(dst, tbl, n);
}

/* code review L20: the entries' contents against their lengths (the table's second long), once after a load */
cg_u32 block_len(const cg_u8 *dst, int i) { return ((const cg_u32 *)dst)[2 * i + 1]; }

int block_sizes_ok(const cg_u8 *dst, const cg_u32 *min, int n)
{
    int i;
    for (i = 0; i < n; i++) if (block_len(dst, i) < min[i]) return 0;
    return 1;
}

int boxes_ok(const cg_u8 *p, cg_u32 len, int n, int words, int rows)
{   /* n x (first word, words, first row, rows; data offset long), then per box 5 planes + mask of rows x words */
    const cg_u16 *t = (const cg_u16 *)p;
    cg_u32 data = 12 * (cg_u32)n;
    int i;
    if (len < data) return 0;
    for (i = 0; i < n; i++, t += 6) {
        cg_u32 off = (cg_u32)t[4] << 16 | t[5];
        if (t[0] + t[1] > words || t[2] + t[3] > rows) return 0;
        if (off > len - data || len - data - off < 12 * (cg_u32)t[1] * t[3]) return 0;
    }
    return 1;
}

void data_check(int ok) { if (!ok) disk_fail(99); }   /* as a table of another layout (block_table) */

/* v2: the messages in the loading screen's line (the bootblock's screen, MEM_BOOTSCR, every phase): a load failed
 * after all its retries (READ ERROR TRACK n: the track when the drive saw one: no sync, a sector missing or wrong;
 * else READ ERROR TRACK only), a write failed (WRITE ERROR AT n), the bar red, the machine stops there (a reset starts
 * again); the hall of fame's save (SAVING HALL OF FAME) and a write protected disk (DISK WRITE PROTECTED, a click goes
 * on), the bar empty. */
#include "err_font.h"

static void put_glyph(cg_u8 *p, const cg_u8 *g)   /* rows 1..7 of a glyph into the text (20 bytes per row) */
{
    int r;
    for (r = 0; r < 7; r++) { *p = *g++; p += 20; }
}

/* the text, then the number n (0..999; -1: none) after a space, centred; at most 20 characters: a longer text is cut,
 * to 16 with a number (room for the space and three digits), so the number always shows */
static void msg_text(const char *s, int n)
{
    cg_u8 *txt = MEM_BOOTSCR + 40, *p;   /* boot.s s_txt: 20 bytes x 7 rows, after the bar's two rows */
    char line[20];   /* no terminating 0: len counts the characters */
    int num = n >= 0 && n < 1000, max = num ? 20 - 4 : 20, len = 0, k;
    while (len < max && s[len]) { line[len] = s[len]; len++; }
    if (num) {   /* in decimal, no division */
        int h = 0, z = 0;
        while (n >= 100) { n -= 100; h++; }
        while (n >= 10) { n -= 10; z++; }
        line[len++] = ' ';
        if (h) line[len++] = (char)('0' + h);
        if (h || z) line[len++] = (char)('0' + z);
        line[len++] = (char)('0' + n);
    }
    p = txt;
    for (k = 0; k < 140; k++) *p++ = 0;
    p = txt + ((20 - len) >> 1);
    for (k = 0; k < len; k++) put_glyph(p++, msg_glyph[((cg_u8)line[k] - 32) & 63]);
}

static void msg_show(void)   /* the loading screen's copper list, no sprites */
{
    cg_u32 a = (cg_u32)(MEM_BOOTSCR + BOOT_COP);
    int k;
    bwait();
    REG(DMACON) = 0x0020;                /* sprite DMA off */
    for (k = 0; k < 8; k++) { REG(SPR0PTH + 0x22 + 8 * k) = 0; REG(SPR0PTH + 0x24 + 8 * k) = 0; REG(SPR0PTH + 0x26 + 8 * k) = 0; }   /* SPRxCTL, DATA, DATB: no sprite left armed */
    REG(COP1LCH) = (cg_u16)(a >> 16); REG(COP1LCH + 2) = (cg_u16)a;
    REG(DMACON) = 0x8380;                /* copper, bitplanes */
    REG(COPJMP1) = 0;                    /* the copper in the list at once */
}

static void bar_fill(cg_u8 v) { cg_u8 *p = MEM_BOOTSCR; int k; for (k = 0; k < 20; k++) *p++ = v; }

static void fail_screen(const char *s, int n)   /* never returns */
{
    cg_u16 *c = (cg_u16 *)(MEM_BOOTSCR + BOOT_COP);
    int k;
    REG(INTENA) = 0x7fff;                /* no interrupts: the music's player stops */
    for (k = 0; k < 4; k++) REG(AUD0LCH + 8 + 16 * k) = 0;   /* volumes 0 */
    bwait();
    REG(DMACON) = 0x7fff;                /* all DMA off: audio, sprites, blitter, disk, the picture */
    rd_off();
    msg_text(s, n);
    bar_fill(0xff);                      /* the whole bar */
    for (; c[0] != 0xffff; c += 2) if (c[0] == 0x184 || c[0] == 0x186) c[1] = 0xe00;   /* in red (its colours 2, 3) */
    msg_show();
    for (;;) ;
}

void disk_fail(int err)
{
    fail_screen("READ ERROR TRACK", err == RD_E_SYNC || err == RD_E_DATA ? (int)(rd_info() >> 8) : -1);
}

void disk_check(int err) { if (err) disk_fail(err); }

void disk_fail_track(int write, int track) { fail_screen(write ? "WRITE ERROR AT" : "READ ERROR TRACK", track); }

void disk_msg(const char *s)
{
    msg_text(s, -1);
    bar_fill(0);
    msg_show();
}

void disk_wprot_notice(void)
{
    int f = 0, down = 1;
    disk_msg("DISK WRITE PROTECTED");
    for (;;) {   /* a click (pressed after the start, then released) goes on; the line changes every 1.5 s */
        wait_line(250);
        if (++f == 75) msg_text("CLICK TO CONTINUE", -1);
        if (f == 150) { msg_text("DISK WRITE PROTECTED", -1); f = 0; }
        if (!mouse_left()) { if (down == 2) break; down = 0; }
        else if (!down) down = 2;
    }
    screen_black();
}

/* v2: a whole track from src (MFM_TRACK_BYTES; DISK_WBUF) with the own writer, blocking; the motor stays on (disk_idle).
 * Only the hall of fame's two tracks: any other is refused before the drive is touched (code review L18: a wrong track
 * number would overwrite the boot block or the game's data on the player's disk). rd_write itself takes any track
 * (the load test writes others on its own disk). */
int disk_write(const void *src, int track)
{
    int err;
    if (track != HL_TRACK1 && track != HL_TRACK2) return RD_E_BUSY;
#ifdef PROFILE   /* the emulator tests have no disk */
    return 0;
#endif
    raw_begin();
    err = rd_write(src, track);
    raw_cyl = rd_cyl();
    if (err) { wr_fail++; wr_err = (cg_u16)err; } else wr_ok++;
    return err;
}
