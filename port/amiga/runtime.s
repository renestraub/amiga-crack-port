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
.b:     cmp.l   #$ffff,d1               ; v2: a divisor of 1..65535 and a quotient that fits 16 bits (the
        bhi.s   .long                   ; dividend's high word below the divisor): one divu.w (at most ~140
        tst.w   d1                      ; cycles instead of ~1000 for the loop; the same result)
        beq.s   .long                   ; (0: the loop, as before, no trap)
        move.l  d0,d2
        swap    d2
        cmp.w   d1,d2
        bhs.s   .long
        divu.w  d1,d0                   ; d0 = remainder : quotient
        move.l  d0,d1
        clr.w   d1
        swap    d1                      ; the remainder
        and.l   #$ffff,d0               ; the quotient
        bra.s   .sign
.long:  moveq   #0,d2                   ; remainder; unsigned long division, one quotient bit per step
        moveq   #31,d5
.loop:  add.l   d0,d0                   ; dividend << 1, top bit into X
        addx.l  d2,d2                   ; remainder = remainder << 1 | that bit
        cmp.l   d1,d2
        blo.s   .next
        sub.l   d1,d2
        addq.l  #1,d0                   ; quotient bit (bit 0 is free after the shift)
.next:  dbf     d5,.loop
        move.l  d2,d1
.sign:  tst.l   d4
        bpl.s   .c
        neg.l   d0
.c:     tst.l   d3
        bpl.s   .d
        neg.l   d1
.d:     movem.l (sp)+,d2-d5
        rts

; ---- an exception nobody handles (address error, illegal instruction, ...): magenta screen (hw.c sys_init sets the vectors)
        xdef    _fault
_fault: move.w  #$f0f,$dff180
        bra.s   _fault

; cg_u32 lz_sum(const cg_u32 *p, cg_u32 n): the sum of n longs (mod 2^32), the packed files' checksum
; (lzpack.py lz_sum; code review 2026-12-26 L14). 4 longs per pass, ~18.5 cycles a long: a 20 KB picture ~13 ms,
; the 92 KB music ~60 ms (at load time only).
        xdef    _lz_sum
_lz_sum:
        move.l  4(sp),a0                ; p
        move.l  8(sp),d1                ; n
        moveq   #0,d0
        moveq   #3,d2
        and.l   d1,d2                   ; n mod 4: the single longs first
        lsr.l   #2,d1                   ; the passes of 4
        bra.s   .s1e
.s1:    add.l   (a0)+,d0
.s1e:   dbf     d2,.s1
        bra.s   .s4e
.s4:    add.l   (a0)+,d0
        add.l   (a0)+,d0
        add.l   (a0)+,d0
        add.l   (a0)+,d0
.s4e:   subq.l  #1,d1
        bpl.s   .s4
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
