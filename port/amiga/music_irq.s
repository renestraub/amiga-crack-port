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

; music_vbl_irq: the level 3 interrupt handler (vector $6C, set by hw.c vbl_irq_on) that ticks the music once per vertical
; blank, as the original's player was. Only the vertical blank is enabled (bit 5); the request is cleared here.
; Saves the registers a vbcc function may change (d0/d1/a0/a1). The level 4 audio interrupt may interrupt it, as in the
; original: cm_audio_irq only touches the channel's loop part.
        xdef    _music_vbl_irq
        xref    _music_tick_irq
_music_vbl_irq:
        movem.l d0-d1/a0-a1,-(sp)
        move.w  #$0020,$dff09c          ; INTREQ: clear VERTB (twice: a fast CPU may see the old request)
        move.w  #$0020,$dff09c
        jsr     _music_tick_irq
        movem.l (sp)+,d0-d1/a0-a1
        rte
