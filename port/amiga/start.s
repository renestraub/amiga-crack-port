; Entry of the program, first bytes of the raw binary at LOADADR (port/amiga/boot/boot.s jumps here).
; In: a1 = trackdisk IORequest, a6 = ExecBase. Keeps both for C (td_io, exec_base), clears the BSS and
; calls main(). Returning ends in the bootblock's green screen.

        xref    _main
        xdef    _td_io
        xdef    _exec_base

        section CODE,code
start:  move.l  a1,_td_io
        move.l  a6,_exec_base
        lea     __bss,a0                ; port/amiga/link.ld: the BSS at $78000
        move.l  #__bsslen,d0            ; and has this length
        beq.s   .run
.clr:   clr.b   (a0)+
        subq.l  #1,d0
        bne.s   .clr
.run:   jsr     _main
        rts

        section DATA,data
_td_io:     dc.l    0
_exec_base: dc.l    0
