; Helpers that vbcc calls for operations the 68000 has no instruction for (the C core uses no C library).
; __divs: signed 32-bit division, d0 / d1 -> quotient in d0, remainder in d1 (C rules: truncated towards zero,
; the remainder has the sign of the dividend). Only d0/d1 change.

        xdef    __divs

        section CODE,code
__divs: movem.l d2-d5,-(sp)
        move.l  d0,d3                   ; dividend: sign of the remainder
        move.l  d1,d4
        eor.l   d0,d4                   ; sign of the quotient
        tst.l   d0
        bpl.s   .a
        neg.l   d0
.a:     tst.l   d1
        bpl.s   .b
        neg.l   d1
.b:     moveq   #0,d2                   ; remainder; unsigned long division, one quotient bit per step
        moveq   #31,d5
.loop:  add.l   d0,d0                   ; dividend << 1, top bit into X
        addx.l  d2,d2                   ; remainder = remainder << 1 | that bit
        cmp.l   d1,d2
        blo.s   .next
        sub.l   d1,d2
        addq.l  #1,d0                   ; quotient bit (bit 0 is free after the shift)
.next:  dbf     d5,.loop
        move.l  d2,d1
        tst.l   d4
        bpl.s   .c
        neg.l   d0
.c:     tst.l   d3
        bpl.s   .d
        neg.l   d1
.d:     movem.l (sp)+,d2-d5
        rts

; ---- OS calls (while the OS has the machine, see hw.c): td_read, td_write, td_motor_off, forbid, permit, gfx_open.
; int td_read(void *buf, long offset, long length): trackdisk CMD_READ (offset, length multiples of 512), returns io_Error.
        xdef    _td_read
        xdef    _td_motor_off
        xdef    _forbid
        xref    _td_io
        xref    _exec_base

_td_read:
        movem.l a2/a6,-(sp)
        move.l  _exec_base,a6
        move.l  _td_io,a1
        move.w  #2,28(a1)               ; io_Command = CMD_READ
        move.l  12(sp),40(a1)           ; io_Data   (arguments after the saved a2/a6 and the return address)
        move.l  16(sp),44(a1)           ; io_Offset
        move.l  20(sp),36(a1)           ; io_Length
        jsr     -456(a6)                ; DoIO
        move.l  _td_io,a1
        moveq   #0,d0
        move.b  31(a1),d0               ; io_Error
        movem.l (sp)+,a2/a6
        rts

_td_motor_off:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        move.l  _td_io,a1
        move.w  #9,28(a1)               ; TD_MOTOR
        clr.l   36(a1)                  ; off
        jsr     -456(a6)
        move.l  (sp)+,a6
        rts

_forbid:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        jsr     -132(a6)                ; Forbid
        move.l  (sp)+,a6
        rts

; void permit(void)
        xdef    _permit
_permit:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        jsr     -138(a6)                ; Permit
        move.l  (sp)+,a6
        rts

; int td_write(const void *buf, long offset, long length): CMD_WRITE, then CMD_UPDATE (the track buffer to disk);
; returns io_Error (28 = write protected)
        xdef    _td_write
_td_write:
        movem.l a2/a6,-(sp)
        move.l  _exec_base,a6
        move.l  _td_io,a1
        move.w  #3,28(a1)               ; io_Command = CMD_WRITE
        move.l  12(sp),40(a1)           ; io_Data
        move.l  16(sp),44(a1)           ; io_Offset
        move.l  20(sp),36(a1)           ; io_Length
        jsr     -456(a6)                ; DoIO
        move.l  _td_io,a1
        moveq   #0,d0
        move.b  31(a1),d0
        bne.s   .done
        move.w  #4,28(a1)               ; CMD_UPDATE
        jsr     -456(a6)
        move.l  _td_io,a1
        moveq   #0,d0
        move.b  31(a1),d0
.done:  movem.l (sp)+,a2/a6
        rts

; music_level4: the level 4 interrupt handler (vector $70, set by hw.c music_start) for the C music player
; (port/core/cg_music.c). Like the original's audio_int / audio_int_work: the first of the audio request bits 7..10
; in INTREQR (channel 0 first; a bit counts even when its interrupt is disabled, as there) goes to
; cm_audio_irq(&music_player, channel), which gives that Paula channel its loop part and clears and disables its
; interrupt; no bit: nothing. One channel per interrupt: another pending one enters again right after the rte.
; Saves the registers a vbcc function may change (d0/d1/a0/a1); cm_audio_irq saves the others it uses.
        xdef    _music_level4
        xref    _cm_audio_irq
        xref    _music_player
_music_level4:
        movem.l d0-d1/a0-a1,-(sp)
        move.w  $dff01e,d0              ; INTREQR
        lsr.w   #7,d0                   ; the audio bits 7..10 to 0..3
        moveq   #0,d1                   ; channel
.find:  btst    d1,d0
        bne.s   .found
        addq.w  #1,d1
        cmp.w   #4,d1
        bne.s   .find
        bra.s   .out                    ; no audio request
.found: move.l  d1,-(sp)                ; int hw
        pea     _music_player           ; CmPlayer *p
        jsr     _cm_audio_irq
        addq.l  #8,sp
.out:   movem.l (sp)+,d0-d1/a0-a1
        rte

; void *gfx_open(void): OpenLibrary("graphics.library", 0) (for GfxBase->LOFlist, see hw.c)
        xdef    _gfx_open
_gfx_open:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        lea     gfxname(pc),a1
        moveq   #0,d0
        jsr     -552(a6)                ; OpenLibrary
        move.l  (sp)+,a6
        rts
gfxname: dc.b   'graphics.library',0
        even

; void lz_unpack(const cg_u8 *s, cg_u8 *d, const cg_u8 *end): the packing of port/tools/amiga/lzpack.py
; (token: literal count << 4 | match length - 4, 15 = more bytes follow; literals; offset big-endian; ...).
; The byte loops use dbf with the high word counted separately (sub.l #$10000), so any length works.
        xdef    _lz_unpack
_lz_unpack:
        movem.l d2/a2-a3,-(sp)
        move.l  16(sp),a0               ; s (3 saved registers + the return address)
        move.l  20(sp),a1               ; d
        move.l  24(sp),a2               ; end
.tok:   moveq   #0,d0
        move.b  (a0)+,d0                ; token
        move.l  d0,d1
        lsr.l   #4,d1                   ; literal count
        cmp.w   #15,d1
        bne.s   .lit
.lx:    moveq   #0,d2
        move.b  (a0)+,d2
        add.l   d2,d1
        cmp.b   #255,d2
        beq.s   .lx
.lit:   tst.l   d1
        beq.s   .ld
        subq.l  #1,d1
.lc:    move.b  (a0)+,(a1)+
        dbf     d1,.lc
        sub.l   #$10000,d1
        bpl.s   .lc
.ld:    cmp.l   a2,a1
        bhs.s   .done
        moveq   #0,d2                   ; offset
        move.b  (a0)+,d2
        lsl.w   #8,d2
        move.b  (a0)+,d2
        move.l  a1,a3
        sub.l   d2,a3
        and.w   #15,d0
        move.l  d0,d1                   ; match length - 4
        cmp.w   #15,d0
        bne.s   .mc
.mx:    moveq   #0,d2
        move.b  (a0)+,d2
        add.l   d2,d1
        cmp.b   #255,d2
        beq.s   .mx
.mc:    addq.l  #3,d1                   ; length - 1
.mcl:   move.b  (a3)+,(a1)+
        dbf     d1,.mcl
        sub.l   #$10000,d1
        bpl.s   .mcl
        bra.s   .tok
.done:  movem.l (sp)+,d2/a2-a3
        rts
