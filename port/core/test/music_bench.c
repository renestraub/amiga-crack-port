/* The C music player (cg_music.c) on the 68000, for bench_music.py: the music file is preloaded at $40000, the
 * player plays song A 899 ticks (intro 2), then song B 3000 ticks; the long word at $100 is 1 during each tick. */
#include "cg_music.h"

#define MUSIC_AT 0x40000
#define MUSIC_LEN 112640
static CmPlayer p;

#if !CM_DIRECT   /* the callback writes the registers as the direct version does (LC: the address of the file) */
static void wr(void *ctx, int reg, int width, cg_u32 v)
{
    if (ctx) return;
    if (width == 2) *(volatile cg_u32 *)(0xDFF000 + reg) = MUSIC_AT + v;
    else *(volatile cg_u16 *)(0xDFF000 + reg) = (cg_u16)v;
}
#define WR wr
#else
#define WR 0
#endif

int main(void)
{
    int i;
    cm_init(&p, (const cg_u8 *)MUSIC_AT, MUSIC_LEN, 0x20000, WR, 0);
    cm_song(&p, 0);
    for (i = 0; i < 899; i++) { *(volatile cg_u32 *)0x100 = 1; cm_tick(&p); *(volatile cg_u32 *)0x100 = 0; }
    cm_song(&p, 1);
    for (i = 0; i < 3000; i++) { *(volatile cg_u32 *)0x100 = 1; cm_tick(&p); *(volatile cg_u32 *)0x100 = 0; }
    return 0;
}
