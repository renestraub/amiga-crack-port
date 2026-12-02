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
