/* New Amiga version: hardware helpers shared by the screens (see hw.h): blitter wait, raster line, keyboard, mouse
 * buttons, copper and sprite helpers, taking over the machine and handing it back to the OS for disk access. */
#include "hw.h"
#include "rawdisk.h"

#ifdef PROFILE   /* port/amiga/test/profile_game.py: 68000 emulator without OS, the data block preloaded */
#define td_read(b, o, l) 0
#define td_write(b, o, l) 0
#define td_motor_off()
#define forbid()
#define permit()
#define gfx_open() ((cg_u8 *)0)
#define music_vbl_on()
#define music_vbl_off()
#else
extern int td_read(void *buf, long offset, long length);
extern int td_write(const void *buf, long offset, long length);
extern void td_motor_off(void);
extern void forbid(void);
extern void permit(void);
extern cg_u8 *gfx_open(void);
extern void music_vbl_on(void);    /* music_irq.s: an OS vertical blank server ticks the music while the OS loads */
extern void music_vbl_off(void);
#endif

cg_u16 spr_null[4];
static cg_u16 cop_black[40];   /* while the OS loads: no bitplanes, black, empty sprites */
static cg_u16 os_intena, os_dmacon;
static int taken;
static int music_on;           /* v2: started, not stopped (the music player below) */
static int vbl_on;             /* v2: the vertical blank server ticks the music (the OS has the machine) */
static cg_u8 *gfx;             /* GfxBase */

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

cg_u16 *cmove(cg_u16 *p, cg_u16 reg, cg_u16 val) { p[0] = reg; p[1] = val; return p + 2; }

/* sprite control words: vstart v, hstart byte h (screen x = 2h - 129), rows; rows 0 = off */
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
    os_intena = REG(INTENAR);
    os_dmacon = REG(DMACONR) & 0x07ff;
    gfx = gfx_open();
    p = cmove(p, BPLCON0, 0x0200); p = cmove(p, COLOR00, 0);
    for (i = 0; i < 8; i++) {
        p = cmove(p, SPR0PTH + 4 * i, (cg_u16)((cg_u32)spr_null >> 16)); p = cmove(p, SPR0PTH + 4 * i + 2, (cg_u16)(cg_u32)spr_null);
    }
    COP_END(p, cop_black, 40);
}

/* v2: music playing across a disk transfer (menu <-> hall of fame): the audio interrupts (bits 7..10, our level 4
 * vector stays), their requests and the audio DMA (bits 0..3) are left as the player set them, and the OS's vertical
 * blank ticks the music meanwhile */
void sys_takeover(void)
{
    if (vbl_on) { music_vbl_off(); vbl_on = 0; }
    forbid();
    if (music_on) { REG(INTENA) = 0x387f; REG(INTREQ) = 0x787f; REG(DMACON) = 0x7df0; }   /* all but the audio (and DMAEN) */
    else { REG(INTENA) = 0x7fff; REG(INTREQ) = 0x7fff; REG(DMACON) = 0x7fff; }   /* the machine is ours */
    REG(DMACON) = 0x8640;   /* blitter DMA on at once (else bwait never ends), blitter nasty as the originals */
    taken = 1;
}

static int os_cyl = -1;   /* the cylinder trackdisk left the head at after its last transfer (-1: not known) */
static void raw_leave(void);   /* the own loader (below): stop it, the head back to os_cyl */

/* the OS gets the machine back for a disk transfer: black copper list (also as GfxBase->LOFlist: the graphics
 * vertical blank interrupt reloads the copper from there), the OS's DMA and interrupts, Permit */
static void sys_release(void)
{
    if (!taken) return;
    raw_leave();
    bwait();
    REG(COP1LCH) = (cg_u16)((cg_u32)cop_black >> 16); REG(COP1LCL) = (cg_u16)(cg_u32)cop_black; REG(COPJMP1) = 0;
    if (gfx) *(cg_u16 **)(gfx + 0x32) = cop_black;
    REG(DMACON) = music_on ? 0x7df0 : 0x7fff;   /* v2: the audio DMA goes on (sys_takeover) */
    REG(DMACON) = (cg_u16)(0x8000 | os_dmacon | 0x0080);   /* + copper */
    REG(INTREQ) = music_on ? 0x787f : 0x7fff;
    REG(INTENA) = (cg_u16)(0x8000 | os_intena);
    permit();
    taken = 0;
    if (music_on) { music_vbl_on(); vbl_on = 1; }
}

static void os_head(long offset, long length)   /* after a transfer through the OS: the head is at the last track */
{
    long a = (offset + length - 1) >> 9;
    int t = 0;
    while (a >= 11) { a -= 11; t++; }   /* sector -> track, no division */
    os_cyl = t >> 1;
}

static int keep_motor, motor_on;   /* disk_keep: the motor stays on between reads; it is on now */

static void motor_after(void)   /* after a transfer (the OS has the machine) */
{
    if (keep_motor) motor_on = 1;
    else td_motor_off();
}

void disk_keep(int on)
{
    keep_motor = on;
    if (on || !motor_on) return;
    motor_on = 0;
    sys_release();
    td_motor_off();
    sys_takeover();
}

int disk_read(void *buf, long offset, long length)
{
    int err;
    sys_release();
    err = td_read(buf, offset, length);
    if (!err) os_head(offset, length);
    motor_after();
    sys_takeover();
    return err;
}

int disk_write(const void *buf, long offset, long length)
{
    int err;
    sys_release();
    err = td_write(buf, offset, length);
    if (!err) os_head(offset, length);
    motor_after();
    sys_takeover();
    return err;
}

/* ---------------------------------------------------------------- the music player (intro 2, menu, hall of fame) */
CmPlayer music_player;        /* the C player (runtime.s music_level4 hands it the audio interrupts) */
static int music_res;        /* the music file lies at MUSIC */
static cg_u32 music_vec70;   /* the OS's level 4 vector, back at music_stop */
cg_u8 sound_music = 1, sound_effects = 1;

void music_load(void)
{
    if (music_res) return;
    if (load_packed(MUSIC, MUSIC_DISK)) halt(0xf00);
    cm_init(&music_player, MUSIC, MUSIC_LEN, MUSIC_BASE, 0, 0);   /* the original file: its pointers are for $20000 */
    music_res = 1;
}

void music_gone(void) { music_res = 0; }

void music_start(int song)
{
    int c;
    for (c = 0; c < 4; c++) REG(0xa8 + 16 * c) = 0;
    music_vec70 = *(volatile cg_u32 *)0x70;
    *(volatile cg_u32 *)0x70 = (cg_u32)music_level4;   /* before the song: cm_song enables the audio interrupts */
    cm_song(&music_player, song);   /* also the master volume $80 */
    music_on = 1;
}

int music_playing(void) { return music_on; }

void music_song(int song) { cm_song(&music_player, song); }
void music_tick(void) { if (music_on) cm_tick(&music_player); }
void music_volume(int v) { music_player.volume = (cg_u16)v; }

void music_stop(void)
{
    int c;
    if (!music_on) return;
    music_on = 0;
    cm_cleanup(&music_player);   /* audio interrupts off */
    REG(DMACON) = 0x000f;  /* audio DMA off (the cleanup leaves it on) */
    for (c = 0; c < 4; c++) REG(0xa8 + 16 * c) = 0;
    *(volatile cg_u32 *)0x70 = music_vec70;
}

/* LZ unpacking: lz_unpack in runtime.s (format: port/tools/amiga/lzpack.py) */

static cg_u32 lzhead[128];   /* the first disk block of a packed file: unpacked size, packed size, need */

/* a packed file to dst: the header first, then all of it to the top of the memory, unpacked in place (the packer
 * checked that the output never overtakes the input when the packed data lies at least `need` above dst) */
static int read_packed(cg_u8 *dst, long offset, cg_u32 *usize)
{
    cg_u32 total;
    cg_u8 *src;
    int err;
    sys_release();
    err = td_read(lzhead, offset, 512);
    total = (12 + lzhead[1] + 511) & ~511u;
    src = (cg_u8 *)(LOAD_TOP - total);
    if (!err && (dst + lzhead[0] > (cg_u8 *)LOAD_TOP || (cg_u32)(src - dst) < lzhead[2])) err = 98;   /* does not fit */
    if (!err) err = td_read(src, offset, (long)total);
    if (!err) os_head(offset, (long)total);
    motor_after();
    if (!err) {   /* v2: still under the OS, so a playing music goes on being ticked (sys_release) */
#ifndef PROFILE
        lz_unpack(src + 12, dst, dst + lzhead[0]);
#endif
        *usize = lzhead[0];
    }
    sys_takeover();
    return err;
}

/* The own disk loader (rawdisk.c) for the level pictures: the machine stays ours, the picture and the sound go on during
 * the transfer. bg_start begins a packed file in the background (the first block, then the rest), bg_poll advances it
 * (once per frame, one sector or one track scan, at most about 3 ms), bg_finish waits for the end and unpacks. The
 * packed file lies in `buf` (it is not unpacked in place, so the old picture stays usable until bg_finish).
 * The head stays where the loader left it (raw_cyl); the OS loads need it where trackdisk believes it is (os_cyl): the
 * first OS transfer (sys_release) stops a running load and moves it back (raw_leave). */
cg_u16 raw_ok, raw_fail, raw_err;   /* statistics (read by the emulator tests from the map) */
static int raw_cyl = -2;            /* -2: the head is where trackdisk believes it is; else the loader's cylinder (-1: unknown) */
static cg_u8 bg_state;              /* BG_IDLE .. BG_FAIL */
static cg_u8 *bg_buf;
static long bg_off;
enum { BG_IDLE, BG_HEAD, BG_BODY, BG_DONE, BG_FAIL };
#define BG_MAX 21504L               /* the largest packed picture (memmap.h MEM_G_NEXT) */

static void raw_leave(void)
{
    if (bg_state == BG_HEAD || bg_state == BG_BODY) { rd_off(); raw_cyl = -1; bg_state = BG_IDLE; }   /* aborted: the head is unknown */
    if (raw_cyl == -2) return;
    rd_init(0, raw_cyl);
    if (os_cyl >= 0) rd_park(os_cyl);
    rd_off();
    raw_cyl = -2;
}

static void bg_end(int err)
{
    raw_cyl = err ? -1 : rd_cyl();
    rd_off();
    if (err) { raw_fail++; raw_err = (cg_u16)err; bg_state = BG_FAIL; }
    else { raw_ok++; bg_state = BG_DONE; }
}

void bg_start(cg_u8 *buf, long offset)
{
    int err;
    if (bg_state == BG_HEAD || bg_state == BG_BODY) raw_leave();
    bg_buf = buf; bg_off = offset;
    rd_init(MEM_G_TRACK, raw_cyl == -2 ? os_cyl : raw_cyl);
    err = rd_start(buf, offset, 512);
    if (err) bg_end(err); else bg_state = BG_HEAD;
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
        cg_u32 total = (12 + h[1] + 511) & ~511u;
        if (total > BG_MAX || h[0] > 5 * 26 * 194) { bg_end(98); return 0; }   /* does not fit */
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
    while (bg_poll()) ;
    if (bg_state == BG_DONE) {
        const cg_u32 *h = (const cg_u32 *)bg_buf;
#ifndef PROFILE
        lz_unpack(bg_buf + 12, dst, dst + h[0]);
#endif
        err = 0;
    }
    bg_state = BG_IDLE;
    return err;
}

void bg_abort(void) { raw_leave(); bg_state = BG_IDLE; }

int load_packed(cg_u8 *dst, long offset)
{
    cg_u32 n;
    return read_packed(dst, offset, &n);
}

int load_block(cg_u8 *dst, long offset, const cg_u8 **tbl, int n)
{
    const cg_u32 *t = (const cg_u32 *)dst;
    cg_u32 size;
    int i, err = read_packed(dst, offset, &size);
#ifdef PROFILE   /* the tests preload the unpacked block */
    err = 0;
#endif
    if (!err && t[0] != (cg_u32)(8 * n)) err = 99;   /* table of another layout: the disk does not fit the program */
    if (!err) for (i = 0; i < n; i++) tbl[i] = dst + t[2 * i];
    return err;
}
