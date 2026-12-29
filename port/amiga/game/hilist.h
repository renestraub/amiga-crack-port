/* The hall of fame list on the Amiga disk (v2): two copies, each on a track of its own at the end of the disk
 * (HL_TRACK1 = 159, HL_TRACK2 = 158: from the end downwards; make_gamedata.py puts the default list into both and keeps
 * the disk's data below them). A track is always written whole (rawdisk.c rd_write), so a failed or interrupted write
 * damages at most the copy it writes; the other one keeps the list as it was.
 *
 * A copy (HL_IMAGE bytes from the track's sector 0, the rest of the track 0), big-endian:
 *   0  magic 'CRH1'   4  sequence (1 more at each save)   8  length (HL_LIST = 1536)   12  checksum
 *   16 the list: 128 entries of 12 bytes (8 name characters, score / 10: the original Hiscore file; 100 used)
 * The checksum (hl_sum) runs over the sequence, the length and the list, so a copy put together from sectors of two
 * saves is found out (the disk's own sector checksums would pass it).
 * Load: a copy is good when its magic, length and checksum are right and its first 100 entries make sense (names in
 * the font's characters 32..90, scores 0..2^31-1 in falling order: the screens use them unchecked; the fields have a
 * fixed width and show the last digits: the list 5 + '0', stored scores above 99999 wrap; the HUD 6 + '0'); of two good copies
 * the one with the higher sequence wins, of none the default list (built into the program). Save: sequence + 1,
 * the first copy written and read back, then the second.
 * Pure C (no hardware): the host tests build it too (port/amiga/test/disksave_test.c). */
#ifndef HILIST_H
#define HILIST_H
#include "cg_hiscore.h"   /* CgHiEntry */

#define HL_TRACK1 159
#define HL_TRACK2 158
#define HL_MAGIC 0x43524831u   /* 'CRH1' */
#define HL_LIST 1536           /* 128 x 12 bytes */
#define HL_HEAD 16
#define HL_IMAGE (HL_HEAD + HL_LIST)   /* 1552 bytes */
#define HL_READ 2048           /* the sectors a copy takes (4 x 512): what a load reads */
#define HL_USED 100            /* entries the game uses */

cg_u32 hl_sum(const cg_u8 *img);                                   /* the checksum of a copy (bytes 4..11, the list) */
void hl_pack(cg_u8 *img, const CgHiEntry *list, cg_u32 seq);       /* list -> copy (HL_IMAGE bytes) */
int hl_check(const cg_u8 *img, cg_u32 *seq);                       /* 1 = a good copy (its sequence to *seq) */
void hl_unpack(const cg_u8 *bytes, CgHiEntry *list);               /* HL_LIST bytes (a good copy + HL_HEAD, or the
                                                                      default list) -> list (128 entries) */
int hl_equal(const cg_u8 *img, const CgHiEntry *list, cg_u32 seq); /* 1 = a good copy of exactly this list and sequence
                                                                      (the read back after a save) */
int hl_newer(cg_u32 a, cg_u32 b);                                  /* 1 = sequence a is later than b (across a wrap) */
/* of the two copies read (NULL: unreadable), the one to use: 1, 2, or 0 = none good; *seq its sequence (0 for none) */
int hl_pick(const cg_u8 *c1, const cg_u8 *c2, cg_u32 *seq);

#endif
