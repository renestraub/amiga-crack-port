; Bootblock of the new Amiga version (port/amiga). The OS is used for one thing: trackdisk.device reads the program
; from fixed disk blocks into any free chip memory (AllocMem: a fixed place as in the original's boot_block.S, $11000..$7C000
; with AllocAbs, is not free on an A1200 with Kickstart 3.1). Then the OS is shut down for good: supervisor mode, no interrupts, no DMA, a stack of
; our own, the vectors at 0, and the program is copied down to LOADADR, over the memory the OS used. The program owns
; the machine: $400..$7FFFF (docs/C_CORE.md, "Boot").
; v2: a loading screen instead of the Kickstart's (LOADING. PLEASE WAIT and a bar under it, drawn by the copper with 1-2
; bitplanes of 160 pixels; the text in a colour gradient per line, as intro 2's copyright line). It is built in the free memory below the program's temporary place, shown at once (graphics
; LoadView(NULL), then our copper list), and the bar grows by BOOTSTEP/256 pixels per track read, up to BOOTPX. Stage 2
; copies it to BOOTSCR (memmap.h MEM_BOOTSCR): the program keeps it on and fills the rest of the bar while it loads
; until intro 2 starts (hw.c boot_screen; v2: no intro 1).
; Assembled by port/tools/amiga/make_adf.py with:
;   LOADADR  address of the program (raw binary, linked for this address)
;   LOADSIZE bytes to read (multiple of 512)
;   OFFSET   disk byte offset of the program (multiple of 512, in the first track)
;   STACKLO  the end loop (main's return address); STACKFILL, STACKTOP  the stack, filled with $A5A5A5A5 (shows how much was used)
;   BOOTSCR, BOOTCOP  the loading screen's place in the program's time and the offset of its copper list in it
;   BOOTPX, BOOTSTEP  the bar's end after the boot block's reads, its growth per read (1/256 pixels)
;   and boot_text.bin in the current folder: the text, 20 bytes x 7 rows (make_gamedata.py; zeros without it)
; The checksum at offset 4 is filled in by make_adf.py.

TXTY    = $8d                           ; the text's first line (7 lines: the font's glyph rows 1..7)
BARY    = $9c                           ; the bar's first line
BARH    = 4                             ; and its lines

        section boot,code
        dc.b    'DOS',0
        dc.l    0                       ; checksum
        dc.l    880                     ; root block (not used)

boot:   move.l  a1,a5                   ; trackdisk IORequest
        move.l  #LOADSIZE+STACKTOP+$400,d0
        moveq   #2,d1                   ; MEMF_CHIP
        jsr     -198(a6)                ; AllocMem
        tst.l   d0
        beq     error
        move.l  d0,a2                   ; a2 = the loading screen, in the first STACKTOP bytes nothing else uses
        move.l  d0,a3                   ; a3 = the program's temporary place, always above STACKTOP (so the stack's fill and
        lea     STACKTOP(a3),a3         ; the copy down to LOADADR, upwards, cannot overwrite what is still to be copied)

        lea     scr(pc),a0              ; the loading screen
        move.l  a2,a1
        move.w  #SCRSIZE/2-1,d0
.cs:    move.w  (a0)+,(a1)+
        dbf     d0,.cs
        move.l  a2,a0
        bsr     patch
        lea     gfxname(pc),a1          ; the OS's display off: LoadView(NULL), two frames for it
        moveq   #0,d0
        jsr     -552(a6)                ; OpenLibrary
        tst.l   d0
        beq.s   .ng
        move.l  a6,a4
        move.l  d0,a6
        sub.l   a1,a1
        jsr     -222(a6)                ; LoadView
        jsr     -270(a6)                ; WaitTOF
        jsr     -270(a6)
        move.l  a4,a6
.ng:    lea     BOOTCOP(a2),a0          ; ours from the next vertical blank on
        move.l  a0,$dff080              ; COP1LC
        move.w  #$0020,$dff096          ; no sprites (the OS's pointer)
        move.w  #$8380,$dff096          ; copper, bitplanes

        move.l  #LOADSIZE,d5            ; d5 = bytes still to read, d6 = disk offset, a4 = where, d4 = this read
        move.l  #OFFSET,d6
        move.l  a3,a4
        move.l  #11*512-OFFSET,d4       ; the first read to the end of track 0, then one track per read
        moveq   #0,d3                   ; the bar's end (1/256 pixels)
.rd:    cmp.l   d4,d5
        bhs.s   .n
        move.l  d5,d4
.n:     move.l  a5,a1
        move.w  #2,28(a1)               ; io_Command = CMD_READ
        move.l  d4,36(a1)               ; io_Length
        move.l  a4,40(a1)               ; io_Data
        move.l  d6,44(a1)               ; io_Offset
        jsr     -456(a6)                ; DoIO
        tst.b   31(a5)                  ; io_Error
        bne     error
        add.l   d4,a4
        add.l   d4,d6
        add.w   #BOOTSTEP,d3            ; the bar grows
        move.w  d3,d0
        lsr.w   #8,d0
        sub.l   d4,d5
        bsr.s   bar
        move.l  #11*512,d4
        tst.l   d5
        bne.s   .rd

        move.l  a5,a1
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

bar:    move.l  a2,a0                   ; the bar's first d0 pixels on (the row at the screen's start)
        move.w  d0,d1
        lsr.w   #3,d1
        bra.s   .f
.l:     st      (a0)+
.f:     dbf     d1,.l
        and.w   #7,d0
        moveq   #-1,d1
        lsr.b   d0,d1
        not.b   d1
        or.b    d1,(a0)
        rts

gfxname: dc.b   'graphics.library',0
        even

; ---- position independent, in supervisor mode, a3 = the program, a2 = the loading screen; a6 = ExecBase and the OS are
; gone from here on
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
        move.l  a2,a0                   ; the loading screen to BOOTSCR (below; the copy upwards: a2 lies above)
        lea     BOOTSCR,a1
        move.w  #SCRSIZE/2-1,d0
.sc:    move.w  (a0)+,(a1)+
        dbf     d0,.sc
        lea     BOOTSCR,a0
        bsr     patch
        move.l  #BOOTSCR+BOOTCOP,$80(a4) ; COP1LC, and the copper there at once (the old list is overwritten now)
        move.w  d0,$88(a4)              ; COPJMP1
        move.w  #$8380,$96(a4)          ; copper, bitplanes
        btst    #0,d7
        beq.s   .vok
        moveq   #0,d0
        dc.w    $4e7b,$0801             ; movec d0,vbr (68010+: SetPatch or an accelerator may have moved the vectors)
.vok:   lea     STACKLO,a0
        move.l  #$33fc00f0,(a0)+        ; done: move.w #$0f0,$dff180  (the program returned: green screen)
        move.l  #$00dff180,(a0)+
        move.l  #$60f64e71,(a0)+        ;       bra.s done
        lea     STACKFILL,a0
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

patch:  lea     s_txt-scr(a0),a1        ; the bitplane pointers of the copper list for the loading screen at a0
        move.l  a1,d0
        lea     c_txt+2-scr(a0),a1
        bsr.s   .pw
        move.l  a0,d0                   ; the bar: plane 1 = its row (the part done), plane 2 = s_trk (all of it)
        lea     c_bar+2-scr(a0),a1
        bsr.s   .pw
        moveq   #s_trk-scr,d0
        add.l   a0,d0
.pw:    swap    d0                      ; d0 into the values of two moves at a1 (PTH, PTL), a1 to the next pair
        move.w  d0,(a1)
        swap    d0
        move.w  d0,4(a1)
        addq.l  #8,a1
        rts
s2end:

; ---- the loading screen (SCRSIZE bytes; its layout is also in memmap.h: the bar's row at the start, the copper list at
; BOOTCOP)
scr:    dcb.b   20,0                    ; the bar's row: the pixels done (160)
s_trk:  dcb.b   20,$ff                  ; the whole bar
s_txt:  incbin  "boot_text.bin"         ; LOADING. PLEASE WAIT (20 bytes x 7 rows)
s_cop:  dc.w    $08e,$2c81,$090,$2cc1   ; DIWSTRT, DIWSTOP: 320 x 256 from $2C81
        dc.w    $092,$0060,$094,$00a8   ; DDFSTRT, DDFSTOP: 160 pixels in the middle (x 80..239)
        dc.w    $102,0,$104,0,$108,0,$10a,0   ; BPLCON1, BPLCON2, BPL1MOD, BPL2MOD
        dc.w    $106,$0c00,$10c,$0011,$1fc,0  ; BPLCON3, BPLCON4, FMODE (AGA: as stage 2)
        dc.w    $100,$0200              ; BPLCON0: no bitplanes
        dc.w    $180,$0000,$182,$0eee   ; black, the text (its first glyph line; then the gradient below)
        dc.w    $184,$0333,$186,$055e   ; the bar: to do, done (the gradient's blue)
        dc.w    (TXTY<<8)+$21,$fffe
c_txt:  dc.w    $0e0,0,$0e2,0           ; BPL1PT = s_txt (patch)
        dc.w    $100,$1200              ; 1 plane
        dc.w    ((TXTY+1)<<8)+$21,$fffe,$182,$0cce   ; the text's colour per line: intro2.c GRAD (white to blue)
        dc.w    ((TXTY+2)<<8)+$21,$fffe,$182,$0bbe
        dc.w    ((TXTY+3)<<8)+$21,$fffe,$182,$099e
        dc.w    ((TXTY+4)<<8)+$21,$fffe,$182,$077e
        dc.w    ((TXTY+5)<<8)+$21,$fffe,$182,$055e
        dc.w    ((TXTY+6)<<8)+$21,$fffe,$182,$033e
        dc.w    ((TXTY+7)<<8)+$21,$fffe
        dc.w    $100,$0200
        dc.w    (BARY<<8)+$21,$fffe
c_bar:  dc.w    $0e0,0,$0e2,0,$0e4,0,$0e6,0   ; BPL1PT = the bar's row, BPL2PT = s_trk (patch)
        dc.w    $108,-20,$10a,-20       ; every line the same row
        dc.w    $100,$2200              ; 2 planes
        dc.w    ((BARY+BARH)<<8)+$21,$fffe
        dc.w    $100,$0200
        dc.w    $ffff,$fffe
s_end:
SCRSIZE = s_end-scr

        ifne    s_cop-scr-BOOTCOP
        fail    "the copper list's offset differs from BOOTCOP (memmap.h)"
        endif
        ifgt    BOOTSCR+SCRSIZE-STACKFILL
        fail    "the loading screen overlaps the stack (memmap.h MEM_BOOTSCR, MEM_STACK)"
        endif
