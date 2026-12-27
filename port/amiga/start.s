; Entry of the program, first bytes of the raw binary at LOADADR (port/amiga/boot/boot.s jumps here: supervisor mode, no
; OS, no interrupts, own stack). Clears the BSS and calls main(). Returning ends in the boot code's green screen.

        xref    _main

        section CODE,code
start:  lea     __bss,a0                ; port/amiga/link.ld: the BSS after code + data
        move.l  #__bsslen,d0            ; and has this length
        beq.s   .run
.clr:   clr.b   (a0)+
        subq.l  #1,d0
        bne.s   .clr
.run:   jsr     _main
        rts
