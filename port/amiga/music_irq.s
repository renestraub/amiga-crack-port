; The level 4 interrupt handler of the C music player (only in programs that play music: it needs music_player of
; port/amiga/game/hw.c and cg_music.c).

        section CODE,code
; music_level4: the level 4 interrupt handler (vector $70, set by hw.c music_start) for the C music player
; (port/core/cg_music.c). Like the original's audio_int / audio_int_work: the first of the audio request bits 7..10
; in INTREQR (channel 0 first; a bit counts even when its interrupt is disabled, as there) goes to
; cm_audio_irq(&music_player, channel), which gives that Paula channel its loop part and clears and disables its
; interrupt; no bit: nothing. One channel per interrupt: another pending one enters again right after the rte.
; Saves the registers a vbcc function may change (d0/d1/a0/a1); cm_audio_irq saves the others it uses.
        xdef    _music_level4
        xref    _cm_audio_irq
        xref    _music_player
_music_level4:
        movem.l d0-d1/a0-a1,-(sp)
        move.w  $dff01e,d0              ; INTREQR
        lsr.w   #7,d0                   ; the audio bits 7..10 to 0..3
        moveq   #0,d1                   ; channel
.find:  btst    d1,d0
        bne.s   .found
        addq.w  #1,d1
        cmp.w   #4,d1
        bne.s   .find
        bra.s   .out                    ; no audio request
.found: move.l  d1,-(sp)                ; int hw
        pea     _music_player           ; CmPlayer *p
        jsr     _cm_audio_irq
        addq.l  #8,sp
.out:   movem.l (sp)+,d0-d1/a0-a1
        rte

; v2: music_vbl_on / music_vbl_off: while the OS has the machine for a disk transfer (hw.c sys_release), an exec
; vertical blank interrupt server ticks the music (music_tick) once per frame, so the music plays on between the
; menu and the hall of fame. The server may change d0/d1/a0/a1/a5/a6 (music_tick, vbcc, saves the others it uses);
; it ends with Z set, so the servers after it run too.
        xdef    _music_vbl_on
        xdef    _music_vbl_off
        xref    _music_tick
        xref    _exec_base
_music_vbl_on:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        lea     vblint,a1
        moveq   #5,d0                   ; INTB_VERTB
        jsr     -168(a6)                ; AddIntServer
        move.l  (sp)+,a6
        rts

_music_vbl_off:
        move.l  a6,-(sp)
        move.l  _exec_base,a6
        lea     vblint,a1
        moveq   #5,d0
        jsr     -174(a6)                ; RemIntServer
        move.l  (sp)+,a6
        rts

vblcode:
        jsr     _music_tick
        moveq   #0,d0                   ; Z set: the next server
        rts

        section DATA,data
vblint: dc.l    0,0                     ; ln_Succ, ln_Pred
        dc.b    2,0                     ; ln_Type = NT_INTERRUPT, ln_Pri 0 (after graphics' server, priority 10)
        dc.l    vblname                 ; ln_Name
        dc.l    0                       ; is_Data
        dc.l    vblcode                 ; is_Code
vblname: dc.b   'crack music',0
        even
