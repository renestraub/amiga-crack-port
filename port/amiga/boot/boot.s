; Bootblock of the new Amiga version (port/amiga). The OS is used for one thing: trackdisk.device reads the program
; from fixed disk blocks into any free chip memory (AllocMem: a fixed place as in the original's boot_block.S, $11000..$7C000
; with AllocAbs, is not free on an A1200 with Kickstart 3.1). Then the OS is shut down for good: supervisor mode, no interrupts, no DMA, a stack of
; our own, the vectors at 0, and the program is copied down to LOADADR, over the memory the OS used. The program owns
; the machine: $400..$7FFFF (docs/C_CORE.md, "Boot").
; Assembled by port/tools/amiga/make_adf.py with:
;   LOADADR  address of the program (raw binary, linked for this address)
;   LOADSIZE bytes to read (multiple of 512)
;   OFFSET   disk byte offset of the program (multiple of 512)
;   STACKLO, STACKTOP  the stack: STACKLO gets the end loop, the rest $A5A5A5A5 (shows how much was used)
; The checksum at offset 4 is filled in by make_adf.py.

        section boot,code
        dc.b    'DOS',0
        dc.l    0                       ; checksum
        dc.l    880                     ; root block (not used)

boot:   move.l  a1,a5                   ; trackdisk IORequest
        move.l  #LOADSIZE+STACKTOP+$400,d0
        moveq   #2,d1                   ; MEMF_CHIP
        jsr     -198(a6)                ; AllocMem
        tst.l   d0
        beq.s   error
        move.l  d0,a3                   ; a3 = the program's temporary place, always above STACKTOP (so the stack's fill and
        lea     STACKTOP(a3),a3         ; the copy down to LOADADR, upwards, cannot overwrite what is still to be copied)

        move.l  a5,a1
        move.w  #2,28(a1)               ; io_Command = CMD_READ
        move.l  #LOADSIZE,36(a1)        ; io_Length
        move.l  a3,40(a1)               ; io_Data
        move.l  #OFFSET,44(a1)          ; io_Offset
        jsr     -456(a6)                ; DoIO
        move.l  a5,a1
        tst.b   31(a1)                  ; io_Error
        bne.s   error

        move.w  #9,28(a1)               ; TD_MOTOR
        clr.l   36(a1)                  ; off
        jsr     -456(a6)                ; DoIO

; the bootblock lies somewhere in the memory that is overwritten: the rest runs from a copy behind the program
        lea     stage2(pc),a0
        move.l  a3,a1
        add.l   #LOADSIZE,a1
        move.l  a1,a5
        move.w  #(s2end-stage2)/2-1,d0
.cp:    move.w  (a0)+,(a1)+
        dbf     d0,.cp
        move.w  296(a6),d7              ; ExecBase->AttnFlags: bit 0 = 68010+, 1 = 68020+, 3 = 68040+
        jsr     -30(a6)                 ; Supervisor(a5): never returns

error:  move.w  #$f00,$dff180           ; error: red screen
        bra.s   error

; ---- position independent, in supervisor mode, a3 = the program; a6 = ExecBase and the OS are gone from here on
stage2: move.w  #$2700,sr               ; until the program is in place
        lea     $dff000,a4
        move.w  #$7fff,$9a(a4)          ; INTENA: no interrupts
        move.w  #$7fff,$9c(a4)          ; INTREQ
.blt:   btst    #6,2(a4)                ; the OS's last blit ends
        bne.s   .blt
        move.w  #$7fff,$96(a4)          ; DMACON: all DMA off
        clr.w   $180(a4)                ; black
        move.w  #$0020,$1dc(a4)         ; BEAMCON0 (ECS / AGA; no such registers on an A500): PAL, normal sync
        move.w  #$0c00,$106(a4)         ; BPLCON3 and BPLCON4 (AGA): colour bank 0, sprite palettes as on the A500
        move.w  #$0011,$10c(a4)
        clr.w   $1fc(a4)                ; FMODE (AGA): 16-bit fetches for bitplanes and sprites
        btst    #0,d7
        beq.s   .vok
        moveq   #0,d0
        dc.w    $4e7b,$0801             ; movec d0,vbr (68010+: SetPatch or an accelerator may have moved the vectors)
.vok:   lea     STACKLO,a0
        move.l  #$33fc00f0,(a0)+        ; done: move.w #$0f0,$dff180  (the program returned: green screen)
        move.l  #$00dff180,(a0)+
        move.l  #$60f64e71,(a0)+        ;       bra.s done
        lea     STACKTOP,a1
        move.l  a1,sp
        move.l  #$a5a5a5a5,d0
.fill:  move.l  d0,(a0)+
        cmp.l   a1,a0
        blo.s   .fill
        move.l  a3,a0
        lea     LOADADR,a1
        move.l  #LOADSIZE/4,d0
.prg:   move.l  (a0)+,(a1)+
        subq.l  #1,d0
        bne.s   .prg
        btst    #3,d7                   ; code was written: the instruction caches must forget the old memory
        beq.s   .n40
        dc.w    $f4f8                   ; cpusha bc (68040+)
        bra.s   .run
.n40:   btst    #1,d7
        beq.s   .run
        dc.w    $4e7a,$0002             ; movec cacr,d0 (68020 / 68030)
        or.w    #$0808,d0               ; clear both caches, enabled or not as before
        dc.w    $4e7b,$0002             ; movec d0,cacr
.run:   pea     STACKLO                 ; return address
        move.w  #$2000,sr               ; interrupts let through again (INTENA is 0: none until the music enables its own)
        jmp     LOADADR
s2end:
