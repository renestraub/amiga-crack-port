/* MFM encoding of a whole AmigaDOS track for the own disk writer (rawdisk.c rd_write). Pure C (no hardware, no libc):
 * also built on the host by the tests (port/amiga/test/disksave_test.c, make test).
 *
 * The track as the write DMA sends it (MFM_TRACK_LONGS longs = 12800 bytes, RD_BUF_SIZE):
 *   pre-gap (MFM_PREGAP longs of $AAAAAAAA) | 11 sectors of 272 longs (rawdisk.c's format: $AAAA $AAAA | $4489 $4489 |
 *   info odd / even ($FF, track, sector, sectors to the gap) | label (4 + 4 longs, 0) | header checksum odd / even |
 *   data checksum odd / even | 128 odd data longs | 128 even data longs) | post-gap (MFM_POSTGAP longs)
 * The write starts anywhere in the rotation (no index sync) and is longer than a revolution of a drive at 300 rpm
 * (12500 bytes; vAmiga's track 12668 bytes; a slow drive at -2 % 12755): its end overwrites the start of the pre-gap,
 * never a sector (that would need a revolution shorter than the sectors, 11968 bytes = 313 rpm), and no sector of the
 * track's old contents survives behind the new ones. */
#ifndef MFM_H
#define MFM_H
#include "cg_game.h"   /* cg_u8, cg_u32 */

#define MFM_SECTOR_LONGS 272   /* 1088 bytes */
#define MFM_PREGAP 175         /* longs (700 bytes) */
#define MFM_POSTGAP 33         /* longs (132 bytes) */
#define MFM_TRACK_LONGS (MFM_PREGAP + 11 * MFM_SECTOR_LONGS + MFM_POSTGAP)   /* 3200 longs = 12800 bytes */
#define MFM_TRACK_BYTES 5632   /* the data of a track: 11 sectors of 512 bytes */

/* the 5632 data bytes (big-endian longs, as the Amiga's memory holds them) of track `track` (0..159) as MFM into out
 * (MFM_TRACK_LONGS longs); data and out must not overlap */
void mfm_track(cg_u32 *out, const cg_u8 *data, int track);

#endif
