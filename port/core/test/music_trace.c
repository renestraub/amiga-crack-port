/* Trace of the C music player (cg_music.c) for port/core/test/compare_music.py: the music file, then song A for
 * TICKS_A ticks, song B for TICKS_B ticks, the cleanup; one line per call ("call N"), then one per Paula register
 * write ("reg width value", hex; an LC value is an offset into the file).
 *     music_trace Music [ticks_a ticks_b] */
#include <stdio.h>
#include <stdlib.h>
#include "cg_music.h"

static void wr(void *ctx, int reg, int width, cg_u32 v) { (void)ctx; printf("%x %d %x\n", reg, width, v); }

int main(int argc, char **argv)
{
    static cg_u8 buf[1 << 18];
    CmPlayer p;
    FILE *f;
    long n, ta = 899, tb = 12000, i, call = 0;
    if (argc < 2 || !(f = fopen(argv[1], "rb"))) { fprintf(stderr, "usage: music_trace Music [ticks_a ticks_b]\n"); return 2; }
    n = (long)fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (argc > 3) { ta = atol(argv[2]); tb = atol(argv[3]); }
    cm_init(&p, buf, (cg_u32)n, 0x20000, wr, 0);
    printf("call %ld\n", call++); cm_song(&p, 0);
    for (i = 0; i < ta; i++) { printf("call %ld\n", call++); cm_tick(&p); }
    printf("call %ld\n", call++); cm_song(&p, 1);
    for (i = 0; i < tb; i++) { printf("call %ld\n", call++); cm_tick(&p); }
    printf("call %ld\n", call++); cm_cleanup(&p);
    if (p.error) fprintf(stderr, "bad pattern command\n");
    return 0;
}
