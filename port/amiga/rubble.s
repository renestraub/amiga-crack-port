; Item 39 (port/amiga/game/rubble.h): the copies of the falling brick pieces with the CPU.
; A piece is 16 x 4 pixels at a word column (CG_RUB_WIDE): one word per row and plane, no shifting, no mask.

PLANE   equ     40                      ; the screen, interleaved (game.c): a row's planes one after another,
ROWB    equ     240                     ; then the next row
PICPL   equ     26                      ; the background picture in the same order (6 planes, the last one empty)
PICROW  equ     156
TILEPL  equ     16                      ; a brick tile: 2 bytes per row, 8 rows per plane

; void rub_list(const cg_u16 *list): entries of 5 words: code (rub_code[]), source, destination; a code 0 ends the list
        xdef    _rub_list
        xdef    _rub_code

        section CODE,code
_rub_list:
        move.l  a2,-(sp)
        move.l  8(sp),a2
next:   move.w  (a2)+,d0
        beq.s   done
        movem.l (a2)+,a0-a1
base:   jmp     base(pc,d0.w)
done:   move.l  (sp)+,a2
        rts

PUT     macro                           ; row \1 of 5 planes: \2 = bytes per source row, \3 = bytes per source plane
        move.w  \1*\2(a0),\1*ROWB(a1)
        move.w  \1*\2+\3(a0),\1*ROWB+PLANE(a1)
        move.w  \1*\2+2*\3(a0),\1*ROWB+2*PLANE(a1)
        move.w  \1*\2+3*\3(a0),\1*ROWB+3*PLANE(a1)
        move.w  \1*\2+4*\3(a0),\1*ROWB+4*PLANE(a1)
        endm

pic4:   PUT     3,PICROW,PICPL
pic3:   PUT     2,PICROW,PICPL
pic2:   PUT     1,PICROW,PICPL
pic1:   PUT     0,PICROW,PICPL
        bra     next
til4:   PUT     3,2,TILEPL
til3:   PUT     2,2,TILEPL
til2:   PUT     1,2,TILEPL
til1:   PUT     0,2,TILEPL
        bra     next

; the codes by [kind * 4 + rows - 1]: kind 0 = from the picture (restore), 1 = from a tile (draw)
        cnop    0,2
_rub_code:
        dc.w    pic1-base,pic2-base,pic3-base,pic4-base
        dc.w    til1-base,til2-base,til3-base,til4-base

; void rub_cell(const cg_u16 *tile, cg_u8 *screen): a whole brick cell, 16 x 8 pixels, 5 planes
        xdef    _rub_cell
_rub_cell:
        move.l  4(sp),a0
        move.l  8(sp),a1
PL      set     0
        rept    5
ROW     set     0
        rept    8
        move.w  (a0)+,PL+ROW(a1)
ROW     set     ROW+ROWB
        endr
PL      set     PL+PLANE
        endr
        rts

; void rub_pieces(const CgPiece *p, RubOld *e, cg_u16 *o): the list of one frame (logic phase): for every piece whose visible
; rows changed, first the rows it has left (from the picture), then the piece; e = what is on the screen then.
; (in C this took about twice the time; the structures: cg_game.h CgPiece, game/rubble.h RubOld, 10 bytes each)
        xref    _mem_g_screen           ; memmap.h SCREEN, MEM_G_PIC (PICBUF): placed by the build (make_memmap.py)
        xref    _mem_g_pic
NPIECE  equ     22                      ; CG_RUB_N

REST    macro                           ; d0 = rows, d1 = first row: put back from the picture
        add.w   d0,d0
        move.w  -2(a5,d0.w),(a2)+
        move.w  d1,d0
        mulu    #PICROW,d0
        add.w   d6,d0
        lea     0(a4,d0.w),a6
        move.l  a6,(a2)+
        mulu    #ROWB,d1
        add.l   d6,d1                   ; 32 bits: more than 32767 from row 137 on
        lea     0(a3,d1.l),a6
        move.l  a6,(a2)+
        endm

        xdef    _rub_pieces
_rub_pieces:
        movem.l d2-d7/a2-a6,-(sp)
        movem.l 48(sp),a0-a2            ; 11 saved registers + the return address
        lea     _mem_g_screen,a3
        lea     _mem_g_pic-6*PICROW-2,a4    ; the picture lies at x 16, y 6
        lea     _rub_code(pc),a5
        moveq   #NPIECE-1,d7
.loop:  moveq   #0,d2
        move.b  6(a0),d2                ; new: first row (top), rows (n)
        moveq   #0,d3
        move.b  7(a0),d3
        movem.w (a1),d4-d6              ; old: first row, rows; the screen byte (movem.w extends them to 32 bits)
        cmp.w   d4,d2
        bne.s   .chg
        cmp.w   d5,d3
        beq     .next
.chg:   tst.w   d5
        beq     .draw
        move.w  d2,d0                   ; the old rows above the new place
        sub.w   d4,d0
        bmi.s   .all
        tst.w   d3
        beq.s   .all
        cmp.w   d5,d0
        blt.s   .part
.all:   move.w  d5,d0
        move.w  d4,d1
        REST
        bra.s   .draw
.part:  tst.w   d0
        beq.s   .below
        move.w  d4,d1
        REST
.below: move.w  d2,d1                   ; and those below it
        add.w   d3,d1
        move.w  d4,d0
        add.w   d5,d0
        sub.w   d1,d0
        ble.s   .draw
        REST
.draw:  tst.w   d3
        beq.s   .keep
        move.w  d3,d0
        add.w   d0,d0
        move.w  6(a5,d0.w),(a2)+        ; rub_code[4 + rows - 1]
        moveq   #0,d0
        move.b  8(a0),d0                ; skip
        add.w   d0,d0
        move.l  6(a1),a6
        add.w   d0,a6
        move.l  a6,(a2)+
        move.w  d2,d0
        mulu    #ROWB,d0
        add.l   d6,d0
        lea     0(a3,d0.l),a6
        move.l  a6,(a2)+
.keep:  movem.w d2-d3,(a1)
.next:  lea     10(a0),a0
        lea     10(a1),a1
        dbf     d7,.loop
        clr.w   (a2)
        movem.l (sp)+,d2-d7/a2-a6
        rts
