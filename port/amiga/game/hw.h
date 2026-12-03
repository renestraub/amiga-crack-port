/* New Amiga version: custom chip registers, memory map, disk layout and the helpers shared by the screens
 * (hw.c). The program runs without the OS; for disk access it hands the machine back for the time of the transfer.
 *
 * Memory (512 KB chip RAM; the bootblock reserves $11000..$7C000):
 *   $12000          program + BSS (up to $1E000)
 *   $1E000          game screen (6 planes x 8000)          | menu, hall of fame: see menu.c, hiscore.c
 *   $2A000 (DATA)   the data block of the current screen (game 320 KB, menu 52 KB, hall of fame 125 KB)
 * Disk (byte offsets, make_adf.py): program from $400, hall of fame list at HILIST_DISK, the blocks at *_DISK. */
#ifndef HW_H
#define HW_H
#include "cg_game.h"

#define REG(o) (*(volatile cg_u16 *)(0xdff000 + (o)))   /* custom chip register at byte offset o */
#define CIAA_PRA (*(volatile cg_u8 *)0xbfe001)
#define CIAA_SDR (*(volatile cg_u8 *)0xbfec01)   /* keyboard: serial data register */
#define CIAA_ICR (*(volatile cg_u8 *)0xbfed01)   /* interrupt control (reading clears it); bit 3 = SDR full */
#define CIAA_CRA (*(volatile cg_u8 *)0xbfee01)   /* control A; bit 6 = serial port output (keyboard handshake) */
#define DMACONR 0x002
#define VPOSR 0x004
#define VHPOSR 0x006
#define JOY0DAT 0x00a
#define POTINP 0x016
#define INTENAR 0x01c
#define BLTCON0 0x040
#define BLTCON1 0x042
#define BLTAFWM 0x044
#define BLTALWM 0x046
#define BLTCPTH 0x048
#define BLTBPTH 0x04c
#define BLTAPTH 0x050
#define BLTDPTH 0x054
#define BLTSIZE 0x058
#define BLTCMOD 0x060
#define BLTBMOD 0x062
#define BLTAMOD 0x064
#define BLTDMOD 0x066
#define COP1LCH 0x080
#define COP1LCL 0x082
#define COPJMP1 0x088
#define DIWSTRT 0x08e
#define DIWSTOP 0x090
#define DDFSTRT 0x092
#define DDFSTOP 0x094
#define DMACON 0x096
#define INTENA 0x09a
#define INTREQ 0x09c
#define BPL1PTH 0x0e0
#define BPLCON0 0x100
#define BPLCON1 0x102
#define BPLCON2 0x104
#define BPL1MOD 0x108
#define BPL2MOD 0x10a
#define SPR0PTH 0x120
#define COLOR00 0x180

#define bptr(reg, a) (*(volatile cg_u32 *)(0xdff000 + (reg)) = (cg_u32)(a))   /* BLTxPTH/L in one long write */

#define SCREEN ((cg_u8 *)0x1e000)        /* game screen: 6 planes x 8000 bytes, up to $29b80 */
#define DATA ((cg_u8 *)0x2a000)          /* data block of the current screen */
#define DATA_END 0x7c000
#define GAME_DISK 0x10000                /* disk offsets of the blocks (make_adf.py --blob) */
#define MENU_DISK 0x70000
#define HISC_DISK 0x80000
#define HILIST_DISK 0xf000               /* the hall of fame list: 128 x 12 bytes (as the original Hiscore file) */

/* hall of fame entry as in the original file: 8 name characters, score / 10 (big-endian, as in memory) */
typedef struct { char name[8]; cg_s32 score; } HiEntry;
#define HILIST_BYTES 1536

/* shared helpers (hw.c) */
void bwait(void);                       /* wait until the blitter is idle */
int line(void);                         /* current raster line */
void wait_line(int y);                  /* wait for raster line y (never twice in one frame) */
int read_key(void);                     /* raw key code, bit 7 = released; -1 = nothing */
int mouse_left(void);
int mouse_right(void);
cg_u16 *cmove(cg_u16 *p, cg_u16 reg, cg_u16 val);
void spr_pos(cg_u16 *s, cg_s32 v, cg_s32 h, cg_s32 rows);   /* sprite control words (rows 0 = off) */
extern cg_u16 spr_null[4];
void set_copper(cg_u16 *list);          /* copper list on (and display DMA) */
void halt(cg_u16 colour);
/* after building a copper list into the array list: p = the end word; a list longer than the array has overwritten
 * the data behind it, so stop with a magenta screen */
#define COP_END(p, list) do { (p)[0] = 0xffff; (p)[1] = 0xfffe; \
    if ((p) + 2 > (list) + sizeof(list) / sizeof((list)[0])) halt(0xf0f); } while (0)
void sys_init(void);                    /* once, while the OS runs: remember its state */
void sys_takeover(void);                /* the machine is ours: no interrupts, no OS DMA, blitter on */
/* disk: the OS gets the machine for the transfer (black screen), then it is taken over again.
 * load_block: a data block (make_gamedata.py: table of (offset, length), then the entries) to dst, n entries;
 * tbl gets the address of every entry. 0 = ok. */
int disk_read(void *buf, long offset, long length);
int disk_write(const void *buf, long offset, long length);
int load_block(cg_u8 *dst, long offset, const cg_u8 **tbl, int n);
void blit_clear(cg_u8 *d, int rows, int words, int mod);   /* D := 0 */

/* the screens (each returns when it ends) */
typedef struct { char stage; cg_u8 joy2, ccn, idle_demo; } MenuOpt;
enum { M_EDIT, M_ONE, M_TWO, M_BATTLE, M_HISC, M_DEMO, M_HITEST };   /* M_HITEST: key N, name entry test */
int menu_run(MenuOpt *o, int *idle);
enum { HI_BROWSE, HI_ATTRACT, HI_NEW };
/* list: the hall of fame (100 entries used); returns 1 when a name was entered (list changed, to be saved);
 * *cheat = 1 after the name AMIGA 88 */
int hiscore_run(int mode, cg_s32 shown, HiEntry *list, int *cheat);
int hiscore_qualifies(const HiEntry *list, cg_s32 shown);
/* the game (or the demo): returns CG_END_*; score (shown units) and the level reached for the demo (HiStufe) */
int game_run(const CgOptions *o, const cg_s32 *hiscores, cg_s32 *score, cg_s32 *hi_level);

#endif
