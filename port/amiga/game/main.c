/* New Amiga version, prototype (branch c-core): start and screen flow (like port/core/cg_flow.c of the other platforms).
 *
 * The bootblock shuts the OS down and starts this program at $1000. It reads the hall of fame list from disk (LoadHiScore)
 * and runs the screens: intro 2 -> menu -> game (or demo) -> hall of fame (only when the score
 * makes the list) -> menu.
 * An idle menu shows the demo and the hall of fame in turns. Each screen loads its data block from disk when it
 * starts (the own loader, the screen is black meanwhile), as the original loaded its parts from floppy.
 * v2: a new name in the hall of fame is written back to the disk (SaveHiScore) with the own writer: two copies, each
 * on a track of its own, written one after the other and each read back (hilist.h). A write protected disk: a notice,
 * a click goes on (the list stays in memory); a write that fails (the disk taken out, ...): WRITE ERROR AT n, a read
 * back that fails or differs: READ ERROR TRACK n; both wait for a reset. The menu settings are not saved.
 * v2: no coconut game (the original: every 3rd level change when the menu's coconut switch is on), no intro 1 (the
 * original: intro 1 -> intro 2; René 2026-12-25). */
#include "hw.h"
#include "rawdisk.h"   /* RD_E_WPROT */
#include "mfm.h"       /* MFM_TRACK_BYTES */
#include "hilist.h"
#include "hilist_def.h"   /* hl_default: the list when no copy on the disk is good (make_gamedata.py) */

enum { S_MENU, S_GAME, S_DEMO, S_HISC };

HiEntry hilist[128];           /* the Hiscore file: 100 entries used (global: the emulator tests read it from the map) */
static cg_s32 hiscores[100];   /* their scores, for the game (place, hi score) */
static cg_u8 hl_buf[HL_READ];  /* v2: a copy as read from the disk */
static cg_u32 hl_seq;          /* the sequence of the list in memory (the newer good copy; 0: the default list) */
cg_u16 hl_from;                /* statistics for the tests: the copy loaded (1, 2; 0 = the default list), copies read
                                  bad (bit 0: copy 1, bit 1: copy 2) << 8 */

/* LoadHiScore (v2): both copies; the newer good one, else the default list. A copy the drive cannot read is only
 * not good (the loader's retries first); no error screen. */
static void list_load(void)
{
    cg_u32 s;
    int k, got = 0;
    hl_unpack(hl_default, hilist);
    hl_seq = 0;
    hl_from = 0;
    for (k = 0; k < 2; k++) {
        if (disk_read(hl_buf, k ? HL_DISK2 : HL_DISK1, HL_READ) || !hl_check(hl_buf, &s)) { hl_from |= (cg_u16)(0x100 << k); continue; }
        if (got && !hl_newer(s, hl_seq)) continue;
        hl_unpack(hl_buf + HL_HEAD, hilist);
        hl_seq = s;
        got = 1;
        hl_from = (cg_u16)((hl_from & 0xff00) | (k + 1));
    }
}

#ifndef BENCH
/* SaveHiScore (v2): the sequence + 1 into copy 1, read back, then copy 2, read back. A track is written whole: the
 * copy, the rest of the track 0. */
static void list_save(void)
{
    cg_u32 seq = hl_seq + 1;
    int k, err;
    disk_msg("SAVING HALL OF FAME");
    for (k = 0; k < 2; k++) {
        int trk = k ? HL_TRACK2 : HL_TRACK1;
        cg_u8 *p = DISK_WBUF, *e = DISK_WBUF + MFM_TRACK_BYTES;
        while (p < e) *p++ = 0;
        hl_pack(DISK_WBUF, hilist, seq);
        err = disk_write(DISK_WBUF, trk);
        if (err == RD_E_WPROT) { disk_idle(); disk_wprot_notice(); return; }   /* nothing written (copy 2: copy 1 is new) */
        if (err) disk_fail_track(1, trk);
        hl_seq = seq;
        err = disk_read(hl_buf, (long)trk * MFM_TRACK_BYTES, HL_READ);
        if (err) disk_fail(err);
        if (!hl_equal(hl_buf, hilist, seq)) disk_fail_track(0, trk);
    }
    disk_idle();
    screen_black();
}
#endif

#ifdef PROFILE
extern void game_profile(void);
#endif

int main(void)
{
#if defined(INTROTEST)   /* emulator test of intro 2 (port/amiga/test/test_intros.py): the data preloaded */
    intro2_run();
    return 0;
#elif defined(HITEST)   /* emulator test of the name entry: the list preloaded at $7e800 */
    int ch;
    {   int i; for (i = 0; i < 128; i++) hilist[i] = ((HiEntry *)0x7e800)[i]; }
    hiscore_run(HI_NEW, hilist[98].score * 10, hilist, &ch);
    return 0;
#elif defined(PROFILE)
    game_profile();
    return 0;
#elif defined(HIDEMO)   /* HIDEMO=1 port/scripts/amiga.sh: straight into the name entry for place 99, again and again */
    int ch = 0;
    sys_init();
    sys_takeover();
    mem_clear();
    list_load();
    for (;;) hiscore_run(HI_NEW, hilist[98].score * 10, hilist, &ch);
    return 0;
#elif defined(BENCH)   /* the test bench (make amiga-bench): straight into the game, the paddle steered by game.c */
    CgOptions o;
    cg_s32 score, hl;
    int i;
    sys_init();
    sys_takeover();
    mem_clear();
    list_load();
    for (i = 0; i < 100; i++) hiscores[i] = hilist[i].score;
#ifdef BENCH_DEMO
    o.seed = 0x12345678u;
#endif
    for (;;) {   /* cheat mode: no game over; a game that ends anyway starts again, always the same (fixed seed) */
        o.stage = 'A'; o.level = 1; o.pic = 1; o.cheat = 1; o.demo = 0;
        o.difficulty = CG_DIFF_HARD;   /* v2: the worst case (enemies, 4 ball sub-steps) */
#ifdef BENCH_AIM   /* v2 item 71: the waiting ball, AIM=1 on EASY (the aim trace), AIM=2 on NORMAL */
        o.difficulty = BENCH_AIM == 1 ? CG_DIFF_EASY : CG_DIFF_NORMAL;
#endif
        o.bonus_s = 0;
#ifdef BENCH_DEMO   /* the demo bench (DEMO=1): the demo, as the idle menu starts it; each one with a new seed */
        o.cheat = 0; o.demo = 1;
        o.seed = o.seed * 1664525u + 1013904223u;
#else
        o.seed = 0x12345678u;
#endif
        game_run(&o, hiscores, &score, &hl);
    }
    return 0;
#else
    MenuOpt mo;
    CgOptions o;
    int next = S_MENU, hmode = HI_BROWSE, idle, cheat = 0, i;
    cg_s32 hi_level = 1, score = 0, hl;
    cg_u32 games = 0;
    sys_init();
    sys_takeover();   /* the machine is ours from here on: no OS access any more */
    boot_screen();    /* v2: the bootblock's loading screen until intro 2 (it loads the music and its block under it) */
    mem_clear();      /* v2: a defined memory (0) at each start, before the first load */
    list_load();      /* LoadHiScore */
    intro2_run();
    mo.stage = 'A'; mo.difficulty = CG_DIFF_NORMAL; mo.music = 1; mo.effects = 1; mo.idle_demo = 1;
    for (;;) {
        switch (next) {
        case S_MENU: {
            int c = menu_run(&mo, &idle);
            if (idle) mo.idle_demo = c == M_HISC;   /* FromMenu: demo and hall of fame in turns */
            sound_music = mo.music; sound_effects = mo.effects;   /* v2 menu settings (not saved) */
            if (c == M_START) next = S_GAME;
            else if (c == M_DEMO) next = S_DEMO;
            else if (c == M_HISC) { next = S_HISC; hmode = idle ? HI_ATTRACT : HI_BROWSE; }
            else if (c == M_HITEST) { next = S_HISC; hmode = HI_NEW; score = hilist[98].score * 10; }   /* place 99 */
            else next = S_MENU;
            break;
        }
        case S_GAME:
        case S_DEMO: {
            int demo = next == S_DEMO, r;
            o.stage = mo.stage; o.level = demo ? hi_level : 1; o.pic = 1; o.cheat = (cg_u8)(demo ? 0 : cheat);
            o.demo = (cg_u8)demo; o.difficulty = mo.difficulty; o.bonus_s = 0;
            o.seed = 0x12345678u ^ ((cg_u32)REG(VHPOSR) << 16) ^ REG(VPOSR) ^ (++games * 0x9e3779b9u);
            for (i = 0; i < 100; i++) hiscores[i] = hilist[i].score;
            r = game_run(&o, hiscores, &score, &hl);
            if (hl > hi_level) hi_level = hl;   /* HiStufe: the demo starts there */
            /* DoHiScore: a score that does not make the list goes straight back to the menu; cheat mode: no entry */
            if (r == CG_END_OVER && hiscore_qualifies(hilist, score)) { next = S_HISC; hmode = HI_NEW; }
            else next = S_MENU;
            break;
        }
        case S_HISC: {
            int ch = 0;
            if (hiscore_run(hmode, score, hilist, &ch)) list_save();   /* SaveHiScore (a name entered; not in cheat mode) */
            if (ch) cheat = 1;   /* the name AMIGA 88 */
            next = S_MENU;
            break;
        }
        }
    }
    return 0;
#endif
}
