/* Boot test of the new Amiga chain (port/amiga): C compiled with vbcc, linked as a raw binary, loaded by
 * our bootblock. Shows moving colour bars (COLOR00 changed per raster line) until the left mouse button
 * is pressed, then returns: the bootblock shows a green screen. A red screen means the disk could not
 * be loaded. `frame` lies in the BSS, so the bars also check that the startup code cleared it. */
#define CUSTOM    ((volatile unsigned short *)0xdff000)
#define VHPOSR    (CUSTOM[0x006 / 2])
#define VPOSR     (CUSTOM[0x004 / 2])
#define COLOR00   (CUSTOM[0x180 / 2])
#define CIAA_PRA  (*(volatile unsigned char *)0xbfe001)

static unsigned short frame;           /* BSS */

static unsigned short line(void)
{
    return ((VPOSR & 1) << 8) | (VHPOSR >> 8);
}

int main(void)
{
    while (CIAA_PRA & 0x40) {          /* left mouse button not pressed */
        unsigned short y, last = 0xffff;
        while (line() != 300) ;        /* wait for the bottom of the PAL frame */
        frame++;
        while ((y = line()) != 299) {  /* one frame: new colour on every raster line */
            if (y != last) {
                unsigned short c = (unsigned short)((y + frame) & 63);
                COLOR00 = c < 16 ? c << 8 : c < 32 ? (c - 16) << 4 : c < 48 ? (c - 32) : (c - 48) * 0x111;
                last = y;
            }
        }
    }
    return 0;
}
