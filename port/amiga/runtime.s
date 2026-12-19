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

; ---- OS call: Forbid (sys_takeover; the OS is still alive but never runs another task).
        xdef    _forbid
        xref    _exec_base

_forbid:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        jsr     -132(a6)                ; Forbid
        move.l  (sp)+,a6
        rts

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


; cg_u32 get_vbr(void): the vector base register of a 68010 or later (the 68000 has none: vectors at 0). Called only
; when ExecBase->AttnFlags says 68010+ (hw.c sys_init): Supervisor() runs the movec in supervisor mode.
        xdef    _get_vbr
_get_vbr:
        movem.l a5-a6,-(sp)
        move.l  4.w,a6
        lea     .vbr(pc),a5
        jsr     -30(a6)                 ; Supervisor
        movem.l (sp)+,a5-a6
        rts
.vbr:   dc.w    $4e7a,$0801             ; movec vbr,d0 (written as data: the assembler is a 68000 one)
        rte
