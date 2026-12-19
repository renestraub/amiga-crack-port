; Entry of the program, first bytes of the raw binary at LOADADR (port/amiga/boot/boot.s jumps here).
; In: a1 = trackdisk IORequest (not used any more), a6 = ExecBase. Keeps ExecBase for C (exec_base), clears the BSS and
; calls main(). Returning ends in the bootblock's green screen.

        xref    _main
        xdef    _exec_base

        section CODE,code
start:  move.l  a6,_exec_base
        lea     __bss,a0                ; port/amiga/link.ld: the BSS at $78000
        move.l  #__bsslen,d0            ; and has this length
        beq.s   .run
.clr:   clr.b   (a0)+
        subq.l  #1,d0
        bne.s   .clr
.run:   jsr     _main
        rts

        section DATA,data
_exec_base: dc.l    0
