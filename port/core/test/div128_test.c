/* DIV128 (cg_music.c) against the division of the compiler: v / 128 with a divisor the compiler cannot see, so
 * the real division runs (vbcc on the 68000: the runtime's __divs; the host: its divide instruction).
 * Values: every product of the modulator step, table byte (-128..127) x depth (-32768..32767); on the 68000
 * (slow in the emulator) every table byte x depth -300..300 and the extremes, and every v in -70000..70000.
 * (-128 x -32768: quotient 32768, divs.w overflows in the original; impossible there, the depths are 7..33.)
 * Host: cc -std=c99 -Iport/core port/core/test/div128_test.c && ./a.out
 * 68000: port/core/test/test_div128.py (builds this with vbcc, runs it in the emulator, also times both). */
#include "cg_music.c"

static volatile cg_s32 k128 = 128;    /* the divisor, unknown to the compiler: a real division */
static cg_u32 checked, bad;
static cg_s32 first_bad;

static void check(cg_s32 v)
{
    cg_s32 q = v / k128;
    checked++;
    if (DIV128(v) != q && !bad++) first_bad = v;
}

#ifdef __VBCC__   /* the 68000 program (bench layout of port/amiga/link.ld): results at $100.., phases at $10C */
#define OUT(a) (*(volatile cg_u32 *)(a))
#define DEPTHS 300
static volatile cg_s32 sink;
#else
#include <stdio.h>
#define DEPTHS 32768
#endif

int main(void)
{
    static const cg_s32 extreme[] = {-32768, -32767, -16384, -129, -128, -127, 127, 128, 129, 16383, 32767};
    cg_s32 b, dep, v;
    unsigned i;
    for (b = -128; b <= 127; b++) {
        for (dep = -DEPTHS; dep < DEPTHS; dep++) check(b * dep);
        for (i = 0; i < sizeof extreme / sizeof extreme[0]; i++) check(b * extreme[i]);
    }
    for (v = -70000; v <= 70000; v++) check(v);
#ifdef __VBCC__
    OUT(0x100) = checked; OUT(0x104) = bad; OUT(0x108) = (cg_u32)first_bad;
    {   cg_s32 n;   /* timing: 10000 x the division routine, then 10000 x DIV128 (the same values) */
        OUT(0x10C) = 1;
        for (n = -5000; n < 5000; n++) sink = (n * 419) / k128;
        OUT(0x10C) = 2;
        for (n = -5000; n < 5000; n++) { cg_s32 x = n * 419; sink = DIV128(x); }
        OUT(0x10C) = 3;
        for (n = -5000; n < 5000; n++) sink = n * 419;   /* the loop alone */
        OUT(0x10C) = 0; }
#else
    printf("DIV128: %lu values, %lu different%s", (unsigned long)checked, (unsigned long)bad, bad ? "" : "\n");
    if (bad) printf(", first %ld\n", (long)first_bad);
#endif
    return bad != 0;
}
