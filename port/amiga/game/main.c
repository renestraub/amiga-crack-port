/* New Amiga version, prototype (branch c-core): start and screen flow (like port/core/cg_flow.c of the other platforms).
 *
 * The bootblock loads this program to $12000. It reads the hall of fame list from disk (LoadHiScore), takes over the
 * machine and runs the screens: intro 1 -> intro 2 -> menu -> game (or demo) -> hall of fame (only when the score
 * makes the list) -> menu.
 * An idle menu shows the demo and the hall of fame in turns. Each screen loads its data block from disk when it
 * starts (the OS gets the machine back for the transfer, the screen is black meanwhile), as the original loaded its
 * parts from floppy. A new name in the hall of fame is written back to the disk (SaveHiScore).
 * The coconut game runs every 3rd level change when the menu's coconut switch is on (game.c), menu key C starts it
 * on its own (not in the original). */
#include "hw.h"

enum { S_MENU, S_GAME, S_DEMO, S_HISC };

static HiEntry hilist[128];    /* the Hiscore file: 100 entries used */
static cg_s32 hiscores[100];   /* their scores, for the game (place, hi score) */

#ifdef PROFILE
extern void game_profile(void);
#endif

int main(void)
{
#if defined(INTROTEST)   /* emulator test of the intros (port/amiga/test/test_intros.py): the data preloaded */
    intro1_run();
    intro2_run();
    return 0;
#elif defined(HITEST)   /* emulator test of the name entry: the list preloaded at $7c000 */
    int ch;
    {   int i; for (i = 0; i < 128; i++) hilist[i] = ((HiEntry *)0x7c000)[i]; }
    hiscore_run(HI_NEW, hilist[98].score * 10, hilist, &ch);
    return 0;
#elif defined(CCNTEST)   /* emulator test of the coconut game (port/amiga/test/test_coconut.py) */
    *(volatile cg_u32 *)0x108 = (cg_u32)coconut_run(*(volatile cg_u32 *)0x11c);
    return 0;
#elif defined(PROFILE)
    game_profile();
    return 0;
#elif defined(BENCH)   /* the test bench (make amiga-bench): straight into the game, the paddle steered by game.c */
    CgOptions o;
    cg_s32 score, hl;
    int i;
    sys_init();
    if (disk_read(hilist, HILIST_DISK, HILIST_BYTES)) halt(0xf00);
    for (i = 0; i < 100; i++) hiscores[i] = hilist[i].score;
    for (;;) {   /* cheat mode: no game over; a game that ends anyway starts again, always the same (fixed seed) */
        o.stage = 'A'; o.level = 1; o.pic = 1; o.cheat = 1; o.demo = 0; o.coconut = 0; o.lgame = 0;
        o.seed = 0x12345678u;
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
    if (disk_read(hilist, HILIST_DISK, HILIST_BYTES)) halt(0xf00);   /* LoadHiScore (then the machine is ours) */
    intro1_run();
    intro2_run();
    mo.stage = 'A'; mo.joy2 = 1; mo.ccn = 1; mo.idle_demo = 1;
    for (;;) {
        switch (next) {
        case S_MENU: {
            int c = menu_run(&mo, &idle);
            if (idle) mo.idle_demo = c == M_HISC;   /* FromMenu: demo and hall of fame in turns */
            if (c == M_ONE || c == M_TWO || c == M_BATTLE) next = S_GAME;   /* TWO PLAYER / BATTLE: the one player game */
            else if (c == M_DEMO) next = S_DEMO;
            else if (c == M_HISC) { next = S_HISC; hmode = idle ? HI_ATTRACT : HI_BROWSE; }
            else if (c == M_HITEST) { next = S_HISC; hmode = HI_NEW; score = hilist[98].score * 10; }   /* place 99 */
            else if (c == M_COCONUT) { coconut_run(0x9e3779b9u ^ ((cg_u32)REG(VHPOSR) << 16) ^ REG(VPOSR) ^ ++games); next = S_MENU; }
            else next = S_MENU;   /* EDIT: not ported */
            break;
        }
        case S_GAME:
        case S_DEMO: {
            int demo = next == S_DEMO, r;
            o.stage = mo.stage; o.level = demo ? hi_level : 1; o.pic = 1; o.cheat = (cg_u8)(demo ? 0 : cheat);
            o.demo = (cg_u8)demo; o.coconut = (cg_u8)(demo ? 0 : mo.ccn); o.lgame = 0;   /* the demo: never */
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
            if (hiscore_run(hmode, score, hilist, &ch)) disk_write(hilist, HILIST_DISK, HILIST_BYTES);   /* SaveHiScore */
            if (ch) cheat = 1;   /* the name AMIGA 88 */
            next = S_MENU;
            break;
        }
        }
    }
    return 0;
#endif
}
