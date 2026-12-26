/* Own floppy loader for the bare-metal Amiga version: reads the ADF layout (880 KB, 2 x 80 tracks x 11 sectors of 512
 * bytes, no file system) straight from the drive with disk DMA, without the OS (no trackdisk.device, no interrupts).
 * The caller owns the machine (interrupts and OS DMA off; the loader sets only the disk bits of ADKCON and DSKEN).
 *
 * Asynchronous: rd_start() begins a read, rd_poll() advances it (call it from the frame loop, or just in a loop; a call
 * never takes longer than about 3 ms: one sector decode or the scan of a track). The drive timing is done with CIA-B
 * timer B (one-shot, 1.4 us ticks), so the loader needs no vertical blank and no interrupt. rd_read() is the blocking
 * form (like trackdisk's CMD_READ: offset and length multiples of 512).
 *
 * Reads: port of the usual trackloader scheme: whole track
 * into a 12.8 KB chip RAM buffer from the first sync mark ($4489), sectors found by their header, checksums checked,
 * 3 retries per track, each track its own count (the second one recalibrates the head to track 0). Two buffers (since 2026-12-22): the next track
 * of a request is read into one while the other is decoded.
 * Writes (v2, rd_write): a whole track at a time, blocking, no read back (the caller verifies what it needs to: main.c
 * reads the hall of fame back); the track's data is MFM-encoded by mfm.c into the first track buffer.
 * Design and limits: docs/C_CORE.md (Amiga version, own disk loader). */
#ifndef RAWDISK_H
#define RAWDISK_H

#define RD_BUF_SIZE 12800L   /* one track buffer: 0x1900 words of raw MFM */
#define RD_BUFS_SIZE (2 * RD_BUF_SIZE)   /* the loader's two track buffers (rd_init): chip RAM, even address */

#define RD_BUSY (-1)         /* rd_poll: not finished */
#define RD_OK 0
#define RD_E_BUSY 1          /* rd_start while a read runs, or bad arguments (offset / length not a multiple of 512, beyond the disk) */
#define RD_E_NODISK 2        /* no track 0 sensed after 90 steps (no disk / no drive) */
#define RD_E_SYNC 3          /* no data from the disk (no sync mark within the timeout) */
#define RD_E_DATA 4          /* a sector missing or a checksum wrong after the retries; rd_info() tells which track */
/* rd_write only (rd_info() = track * 256): */
#define RD_E_WPROT 5         /* the disk is write protected (/WPRO): nothing written */
#define RD_E_CHANGE 6        /* the disk was removed (/CHNG low: since the last step, or during the write) */
#define RD_E_WDMA 7          /* the write DMA did not end (no DSKBLK within 600 ms) */

void rd_init(void *trackbufs, int cyl);            /* the buffers (RD_BUFS_SIZE), and the cylinder the head is at (-1: unknown, the first read
                                                      calibrates); a read starts the motor if it is off; it stays on until
                                                      rd_off (also across rd_init); clears the track cache */
void rd_park(int cyl);                             /* blocking: the head to cylinder cyl (after a read, motor on or off); use it to leave
                                                      the head where the OS's trackdisk believes it is */
int rd_start(void *dst, long offset, long length); /* dst even address; 0 or RD_E_BUSY */
int rd_poll(void);                                 /* RD_BUSY, RD_OK or an error */
int rd_read(void *dst, long offset, long length);  /* start + poll until done */
void rd_off(void);                                 /* the motor off (also when a read failed) */
int rd_busy(void);
int rd_cyl(void);                                  /* the cylinder the head is at (-1: not known) */
long rd_info(void);                                /* of the last error: track * 256 + retries used; also statistics: see rawdisk.c */
extern long rd_tracks;                             /* tracks decoded since rd_init */
/* v2: write track `track` (0..159) whole: 11 sectors from the MFM_TRACK_BYTES (5632) bytes at src (src may lie in the
 * second track buffer, MEM_TRACKS + RD_BUF_SIZE, not in the first: the MFM goes there). Blocking (spin-up, seek, one
 * revolution: about 0.3..1.3 s); the motor stays on (rd_off). Checks, in this order: /CHNG before any step (a disk taken
 * out since the last access), /CHNG and /WPRO after the seek, the write DMA's end, /CHNG after the write. RD_OK or RD_E_*; any error but
 * RD_E_WPROT may have changed the track. Clears the track cache. */
int rd_write(const void *src, int track);
extern long rd_writes;                             /* tracks written (statistics, for the tests) */

/* Faked read errors for the tests (only with -DRD_FAULT: make amiga-loadtest, FAULT= port/scripts/amiga.sh): the next
 * `count` reads of a track fail (RD_FAULT_ALWAYS: every read). RD_F_DATA: the track's last sector the request needs is
 * missing (found after the others are decoded: RD_E_DATA); RD_F_SYNC: no sync mark (RD_E_SYNC, at once, without the
 * timeout). Up to RD_FAULTS entries; the table keeps its counts across rd_init (a game build sets it from
 * RD_FAULT_INIT, the generated fault.h). */
#ifdef RD_FAULT
#define RD_FAULTS 8
#define RD_FAULT_ALWAYS 255
#define RD_F_DATA 1
#define RD_F_SYNC 2
/* rd_write (v2): RD_F_WPROT the disk seems write protected, RD_F_CHANGE removed (before the write), RD_F_WDMA the DMA
 * never ends (not started), RD_F_WBAD one data bit of sector 0 written wrong (its checksum fails on reading),
 * RD_F_WSKIP nothing written but RD_OK returned (the old data stays) */
#define RD_F_WPROT 3
#define RD_F_CHANGE 4
#define RD_F_WDMA 5
#define RD_F_WBAD 6
#define RD_F_WSKIP 7
void rd_fault(int i, int track, int count, int kind);   /* entry i (count 0 = off) */
extern long rd_faults;                                   /* faked errors so far */
#endif

#endif
