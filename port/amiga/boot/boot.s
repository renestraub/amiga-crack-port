; Bootblock of the new Amiga version (port/amiga). Same idea as the original amiga/source/boot_block.S:
; reserve the memory with AllocAbs, read the program from fixed disk blocks into it with trackdisk DoIO,
; switch the motor off and jump to it. The program gets a1 = trackdisk IORequest, a6 = ExecBase, so it
; can load more data itself.
; Assembled by port/tools/amiga/make_adf.py with:
;   LOADADR  load address of the program (raw binary, linked for this address)
;   LOADSIZE bytes to read (multiple of 512)
;   OFFSET   disk byte offset of the program (multiple of 512)
;   MEMLO, MEMSIZE  memory reserved with AllocAbs (contains LOADADR .. LOADADR+LOADSIZE)
; The checksum at offset 4 is filled in by make_adf.py.

        section boot,code
        dc.b    'DOS',0
        dc.l    0                       ; checksum
        dc.l    880                     ; root block (not used)

boot:   move.l  a1,a5                   ; trackdisk IORequest
        lea     MEMLO,a1
        move.l  #MEMSIZE,d0
        jsr     -204(a6)                ; AllocAbs(d0 size, a1 location)
        tst.l   d0
        beq.s   error

        move.l  a5,a1
        move.w  #2,28(a1)               ; io_Command = CMD_READ
        move.l  #LOADSIZE,36(a1)        ; io_Length
        move.l  #LOADADR,40(a1)         ; io_Data
        move.l  #OFFSET,44(a1)          ; io_Offset
        jsr     -456(a6)                ; DoIO
        move.l  a5,a1
        tst.b   31(a1)                  ; io_Error
        bne.s   error

        move.w  #9,28(a1)               ; TD_MOTOR
        clr.l   36(a1)                  ; off
        jsr     -456(a6)                ; DoIO

        move.l  a5,a1
        jsr     LOADADR                 ; the program (a1 = IORequest, a6 = ExecBase)
done:   move.w  #$0f0,$dff180           ; returned: green screen
        bra.s   done

error:  move.w  #$f00,$dff180           ; error: red screen
        bra.s   error
