; =====================================================================================================================
; The music player of Crack with its songs (intro 2: song A, then B; menu and hall of fame: song B)
; Reconstructed from the original file amiga/data/Sound/Music (absolute code for $20000) by
; port/tools/amiga/music_source.py. Assembled at $20000 it is that file byte for byte; vasm -DMUSIC=... assembles it
; for any address (every address inside the player is a label). Called by the program: entry +$04 init_a, +$08
; init_b, +$0C tick (once per frame, 50 Hz), +$14 cleanup; word +$18 volume (master volume, $80 = full).
;
; Data model
; - 4 channels (ch0..ch3, CH_SIZE bytes). A channel plays on a Paula channel (normally its own, see command 3).
; - 5 modulators per channel (M0..M4, MOD_SIZE bytes): a modulator steps through a 256-byte table of signed bytes,
;   phase in 1/16 entries ($1000 = 256 entries), value = table[phase / 16] * depth / 128, phase += speed per tick.
;   Every tick it writes base + value to its target; a one-shot modulator stops at the end of its table, a looping
;   one starts again. The targets are fixed (chan_init) and form two chains:
;     volume: M3 base (the instrument's volume level) -> M3 -> M0 base -> M0 (envelope) -> CH_VOL
;     period: M4 base (the note's Paula period)       -> M4 (arpeggio) -> M1 base -> M1 (vibrato) -> CH_PER
;   M2 writes to CH_M2_OUT, which nothing reads. The tables (tab_*) are at the end of the file.
; - A pattern is a list of word commands (macros p_*): p_end, p_seq / p_seq_trig (note sequence), p_route, p_instr
;   (call an instrument routine), p_wait (ticks), p_note (a Paula period; the comment gives the note name, C-2 = 428).
; - A pattern list per channel (dc.l pattern pointers, 0 = start again); song B's lists begin inside song A's, after
;   its pattern_end (wait 65535 ticks).
; - An instrument is a routine (A0 = the channel): it sets CH_SAMPLE / CH_LEN (the sample played once), CH_LOOP /
;   CH_LOOPLEN (what Paula repeats afterwards; the silent sample for one-shots), the volume level (M3 base), and
;   configures modulators, mostly with the helpers mods_off, arp_on, env_*. CH_TIE set: the next sample starts
;   without the tick of silence.
; - A note sequence is a list of (factor, ticks) pairs: period = factor * CH_SEQ_MUL / 428, 0 = start again.
;
; One tick: do_patterns (commands until a wait), do_sequences, do_modulators, do_paula (start samples, set volume
; and period). A new sample: one tick with the channel's DMA off, then sample + length into Paula with the channel's
; audio interrupt on; the interrupt (audio_int) fires when Paula has taken them and gives Paula the loop part.
; =====================================================================================================================

	ifnd	MUSIC
MUSIC	equ	$20000
	endif

MOD_ON	equ	$00		; byte: the modulator runs
MOD_ONCE	equ	$01		; byte: one-shot (stops at the end of the table)
MOD_PHASE	equ	$02		; word: position in the table, 1/16 entries
MOD_TABLE	equ	$04		; long: the table (256 signed bytes)
MOD_SPEED	equ	$08		; word: phase step per tick
MOD_DEPTH	equ	$0A		; word: value = table * depth / 128
MOD_BASE	equ	$0C		; word: base, written by the previous modulator of the chain
MOD_VALUE	equ	$0E		; word: the current value
MOD_TARGET	equ	$10		; long: where base + value goes
MOD_SIZE	equ	$14

M0	equ	$00		; volume envelope -> CH_VOL
M1	equ	$14		; vibrato -> CH_PER
M2	equ	$28		; -> CH_M2_OUT (unused)
M3	equ	$3C		; volume level (base) -> M0 base
M4	equ	$50		; note period (base), arpeggio -> M1 base

CH_VOL	equ	$64		; word: volume 0..64 (M0)
CH_PER	equ	$66		; word: Paula period (M1)
CH_SAMPLE	equ	$68		; long: the sample, played once
CH_SAMPLE_OLD	equ	$6C		; long: the last one (a new sample is started)
CH_LEN	equ	$70		; word: its length in words
CH_LOOP	equ	$72		; long: then repeated: loop start
CH_LOOPLEN	equ	$76		; word: loop length in words
CH_TRIG	equ	$78		; byte: 0 playing, 1 stop for a tick, $80 start the sample
CH_TIE	equ	$79		; byte: instrument: start without the tick of silence
CH_TIE_OLD	equ	$7A		; byte: CH_TIE of the last instrument
CH_PAULA	equ	$7C		; long: $DFF000 + 16 * Paula channel (registers at AUD_xx)
CH_HW	equ	$80		; byte: the Paula channel
CH_M2_OUT	equ	$82		; word: target of M2 (not used)
CH_SEQ	equ	$84		; byte: a note sequence runs
CH_SEQ_TRIG	equ	$85		; byte: every step starts the note
CH_SEQ_START	equ	$86		; long: the sequence
CH_SEQ_MUL	equ	$8A		; word: period = factor * CH_SEQ_MUL / 428
CH_SEQ_POS	equ	$8C		; long: the next pair
CH_SEQ_WAIT	equ	$90		; word: ticks to the next pair
CH_LIST	equ	$92		; long: start of the pattern list
CH_LIST_POS	equ	$96		; long: next entry of the list
CH_PAT_POS	equ	$9A		; long: next command of the pattern
CH_WAIT	equ	$9E		; word: ticks to the next command
CH_IRQ_SRC	equ	$A0		; long: the channel whose loop part this Paula channel takes
CH_SIZE	equ	$A4

AUD_LC	equ	$A0		; Paula registers relative to $DFF000 + 16 * channel
AUD_LEN	equ	$A4
AUD_PER	equ	$A6
AUD_VOL	equ	$A8

INTREQR	equ	$DFF01E
DMACON	equ	$DFF096
INTENA	equ	$DFF09A
INTREQ	equ	$DFF09C
CIAAPRA	equ	$BFE001
AUD0LC	equ	$DFF0A0
AUD0LEN	equ	$DFF0A4
AUD1LC	equ	$DFF0B0
AUD1LEN	equ	$DFF0B4
AUD2LC	equ	$DFF0C0
AUD2LEN	equ	$DFF0C4
AUD3LC	equ	$DFF0D0
AUD3LEN	equ	$DFF0D4
VEC_LEVEL3	equ	$6C		; vertical blank
VEC_LEVEL4	equ	$70		; audio

p_end	macro			; end of the pattern: the next one of the list
	dc.w	0
	endm
p_seq	macro			; note sequence \1, factor \2 (the note started once)
	dc.w	1
	dc.l	\1
	dc.w	\2
	endm
p_seq_trig	macro		; note sequence \1, factor \2, every step starts the note
	dc.w	2
	dc.l	\1
	dc.w	\2
	endm
p_route	macro			; channel \1 plays on Paula channel \2
	dc.w	3
	dc.b	\1,\2
	endm
p_instr	macro			; instrument routine \1
	dc.w	4
	dc.l	\1
	endm
p_wait	macro			; wait \1 ticks
	dc.w	5,\1
	endm
p_note	macro			; a note: Paula period \1 (>= $80)
	dc.w	\1
	endm

	org	MUSIC
music:

; the entries
	bra.w	demo                                             ; $0000
	bra.w	init_a                                           ; $0004
	bra.w	init_b                                           ; $0008
	bra.w	tick                                             ; $000C
	bra.w	fade_out                                         ; $0010
	bra.w	cleanup                                          ; $0014

; variables
volume:
	dc.w	$0000
fading:
	dc.w	$0000
old_level3:
	dc.w	$00FC,$0CD8
old_level4:
	dc.w	$0002,$085E

; channel 0 (CH_SIZE bytes: 5 modulators, then the CH_ fields). The values are set at run time;
; these are left over in the original file (pointers among them stay numbers: the player sets
; them before it reads them, e.g. MOD_TABLE $0003B4F4 = tab_rise at $20000)
ch0:
; M0: volume envelope -> CH_VOL
	dc.b	$00                   ; MOD_ON
	dc.b	$01                   ; MOD_ONCE
	dc.w	$0000                 ; MOD_PHASE
	dc.l	$0003B4F4             ; MOD_TABLE
	dc.w	$0028                 ; MOD_SPEED
	dc.w	$0000                 ; MOD_DEPTH
	dc.w	$0028                 ; MOD_BASE
	dc.w	$0000                 ; MOD_VALUE
	dc.l	$00020088             ; MOD_TARGET
; M1: vibrato -> CH_PER
	dc.b	$00                   ; M1+MOD_ON
	dc.b	$01                   ; M1+MOD_ONCE
	dc.w	$0000                 ; M1+MOD_PHASE
	dc.l	$00000000             ; M1+MOD_TABLE
	dc.w	$0000                 ; M1+MOD_SPEED
	dc.w	$0000                 ; M1+MOD_DEPTH
	dc.w	$00A4                 ; M1+MOD_BASE
	dc.w	$0000                 ; M1+MOD_VALUE
	dc.l	$0002008A             ; M1+MOD_TARGET
; M2: -> CH_M2_OUT (unused)
	dc.b	$00                   ; M2+MOD_ON
	dc.b	$00                   ; M2+MOD_ONCE
	dc.w	$0000                 ; M2+MOD_PHASE
	dc.l	$00000000             ; M2+MOD_TABLE
	dc.w	$0000                 ; M2+MOD_SPEED
	dc.w	$0000                 ; M2+MOD_DEPTH
	dc.w	$0000                 ; M2+MOD_BASE
	dc.w	$0000                 ; M2+MOD_VALUE
	dc.l	$000200A6             ; M2+MOD_TARGET
; M3: volume level (base) -> M0 base
	dc.b	$00                   ; M3+MOD_ON
	dc.b	$00                   ; M3+MOD_ONCE
	dc.w	$0000                 ; M3+MOD_PHASE
	dc.l	$00000000             ; M3+MOD_TABLE
	dc.w	$0000                 ; M3+MOD_SPEED
	dc.w	$0000                 ; M3+MOD_DEPTH
	dc.w	$0028                 ; M3+MOD_BASE
	dc.w	$0000                 ; M3+MOD_VALUE
	dc.l	$00020030             ; M3+MOD_TARGET
; M4: note period (base), pitch shimmer -> M1 base
	dc.b	$00                   ; M4+MOD_ON
	dc.b	$00                   ; M4+MOD_ONCE
	dc.w	$0DB0                 ; M4+MOD_PHASE
	dc.l	$0003B5F4             ; M4+MOD_TABLE
	dc.w	$0190                 ; M4+MOD_SPEED
	dc.w	$0000                 ; M4+MOD_DEPTH
	dc.w	$00A4                 ; M4+MOD_BASE
	dc.w	$0000                 ; M4+MOD_VALUE
	dc.l	$00020044             ; M4+MOD_TARGET
; the channel fields
	dc.w	$0028                 ; CH_VOL
	dc.w	$00A4                 ; CH_PER
	dc.l	$000397D1             ; CH_SAMPLE
	dc.l	smp_197D1             ; CH_SAMPLE_OLD
	dc.w	$0D91                 ; CH_LEN
	dc.l	$00034668             ; CH_LOOP
	dc.w	$3646                 ; CH_LOOPLEN
	dc.b	$00                   ; CH_TRIG
	dc.b	$00                   ; CH_TIE
	dc.b	$00                   ; CH_TIE_OLD
	dc.b	$00                   ; (unused)
	dc.l	$00DFF000             ; CH_PAULA
	dc.b	$00                   ; CH_HW
	dc.b	$00                   ; (unused)
	dc.w	$0000                 ; CH_M2_OUT
	dc.b	$00                   ; CH_SEQ
	dc.b	$00                   ; CH_SEQ_TRIG
	dc.l	$00000000             ; CH_SEQ_START
	dc.w	$0000                 ; CH_SEQ_MUL
	dc.l	$00000000             ; CH_SEQ_POS
	dc.w	$0000                 ; CH_SEQ_WAIT
	dc.l	$0002176C             ; CH_LIST
	dc.l	$00021774             ; CH_LIST_POS
	dc.l	$00020E8A             ; CH_PAT_POS
	dc.w	$0162                 ; CH_WAIT
	dc.l	$00020024             ; CH_IRQ_SRC

; channel 1 (CH_SIZE bytes: 5 modulators, then the CH_ fields). The values are set at run time;
; these are left over in the original file (pointers among them stay numbers: the player sets
; them before it reads them, e.g. MOD_TABLE $0003B4F4 = tab_rise at $20000)
ch1:
; M0: volume envelope -> CH_VOL
	dc.b	$01                   ; MOD_ON
	dc.b	$01                   ; MOD_ONCE
	dc.w	$0258                 ; MOD_PHASE
	dc.l	$0003B3F4             ; MOD_TABLE
	dc.w	$0028                 ; MOD_SPEED
	dc.w	$000A                 ; MOD_DEPTH
	dc.w	$0019                 ; MOD_BASE
	dc.w	$0007                 ; MOD_VALUE
	dc.l	$0002012C             ; MOD_TARGET
; M1: vibrato -> CH_PER
	dc.b	$00                   ; M1+MOD_ON
	dc.b	$01                   ; M1+MOD_ONCE
	dc.w	$0000                 ; M1+MOD_PHASE
	dc.l	$00000000             ; M1+MOD_TABLE
	dc.w	$0000                 ; M1+MOD_SPEED
	dc.w	$0000                 ; M1+MOD_DEPTH
	dc.w	$021A                 ; M1+MOD_BASE
	dc.w	$0000                 ; M1+MOD_VALUE
	dc.l	$0002012E             ; M1+MOD_TARGET
; M2: -> CH_M2_OUT (unused)
	dc.b	$00                   ; M2+MOD_ON
	dc.b	$00                   ; M2+MOD_ONCE
	dc.w	$0000                 ; M2+MOD_PHASE
	dc.l	$00000000             ; M2+MOD_TABLE
	dc.w	$0000                 ; M2+MOD_SPEED
	dc.w	$0000                 ; M2+MOD_DEPTH
	dc.w	$0000                 ; M2+MOD_BASE
	dc.w	$0000                 ; M2+MOD_VALUE
	dc.l	$0002014A             ; M2+MOD_TARGET
; M3: volume level (base) -> M0 base
	dc.b	$00                   ; M3+MOD_ON
	dc.b	$00                   ; M3+MOD_ONCE
	dc.w	$0000                 ; M3+MOD_PHASE
	dc.l	$00000000             ; M3+MOD_TABLE
	dc.w	$0000                 ; M3+MOD_SPEED
	dc.w	$0000                 ; M3+MOD_DEPTH
	dc.w	$0019                 ; M3+MOD_BASE
	dc.w	$0000                 ; M3+MOD_VALUE
	dc.l	$000200D4             ; M3+MOD_TARGET
; M4: note period (base), pitch shimmer -> M1 base
	dc.b	$00                   ; M4+MOD_ON
	dc.b	$00                   ; M4+MOD_ONCE
	dc.w	$0900                 ; M4+MOD_PHASE
	dc.l	$0003B5F4             ; M4+MOD_TABLE
	dc.w	$0190                 ; M4+MOD_SPEED
	dc.w	$0000                 ; M4+MOD_DEPTH
	dc.w	$021A                 ; M4+MOD_BASE
	dc.w	$0000                 ; M4+MOD_VALUE
	dc.l	$000200E8             ; M4+MOD_TARGET
; the channel fields
	dc.w	$0020                 ; CH_VOL
	dc.w	$021A                 ; CH_PER
	dc.l	$0002B300             ; CH_SAMPLE
	dc.l	smp_0B300             ; CH_SAMPLE_OLD
	dc.w	$063B                 ; CH_LEN
	dc.l	$0002BDF6             ; CH_LOOP
	dc.w	$00C0                 ; CH_LOOPLEN
	dc.b	$00                   ; CH_TRIG
	dc.b	$00                   ; CH_TIE
	dc.b	$00                   ; CH_TIE_OLD
	dc.b	$00                   ; (unused)
	dc.l	$00DFF010             ; CH_PAULA
	dc.b	$01                   ; CH_HW
	dc.b	$00                   ; (unused)
	dc.w	$0000                 ; CH_M2_OUT
	dc.b	$00                   ; CH_SEQ
	dc.b	$00                   ; CH_SEQ_TRIG
	dc.l	$00000000             ; CH_SEQ_START
	dc.w	$0000                 ; CH_SEQ_MUL
	dc.l	$00000000             ; CH_SEQ_POS
	dc.w	$0000                 ; CH_SEQ_WAIT
	dc.l	$000217F0             ; CH_LIST
	dc.l	$00021800             ; CH_LIST_POS
	dc.l	$000211AA             ; CH_PAT_POS
	dc.w	$0001                 ; CH_WAIT
	dc.l	$000200C8             ; CH_IRQ_SRC

; channel 2 (CH_SIZE bytes: 5 modulators, then the CH_ fields). The values are set at run time;
; these are left over in the original file (pointers among them stay numbers: the player sets
; them before it reads them, e.g. MOD_TABLE $0003B4F4 = tab_rise at $20000)
ch2:
; M0: volume envelope -> CH_VOL
	dc.b	$00                   ; MOD_ON
	dc.b	$01                   ; MOD_ONCE
	dc.w	$0000                 ; MOD_PHASE
	dc.l	$00000000             ; MOD_TABLE
	dc.w	$0000                 ; MOD_SPEED
	dc.w	$0000                 ; MOD_DEPTH
	dc.w	$0040                 ; MOD_BASE
	dc.w	$0000                 ; MOD_VALUE
	dc.l	$000201D0             ; MOD_TARGET
; M1: vibrato -> CH_PER
	dc.b	$00                   ; M1+MOD_ON
	dc.b	$01                   ; M1+MOD_ONCE
	dc.w	$0000                 ; M1+MOD_PHASE
	dc.l	$00000000             ; M1+MOD_TABLE
	dc.w	$0000                 ; M1+MOD_SPEED
	dc.w	$0000                 ; M1+MOD_DEPTH
	dc.w	$0153                 ; M1+MOD_BASE
	dc.w	$0000                 ; M1+MOD_VALUE
	dc.l	$000201D2             ; M1+MOD_TARGET
; M2: -> CH_M2_OUT (unused)
	dc.b	$00                   ; M2+MOD_ON
	dc.b	$00                   ; M2+MOD_ONCE
	dc.w	$0000                 ; M2+MOD_PHASE
	dc.l	$00000000             ; M2+MOD_TABLE
	dc.w	$0000                 ; M2+MOD_SPEED
	dc.w	$0000                 ; M2+MOD_DEPTH
	dc.w	$0000                 ; M2+MOD_BASE
	dc.w	$0000                 ; M2+MOD_VALUE
	dc.l	$000201EE             ; M2+MOD_TARGET
; M3: volume level (base) -> M0 base
	dc.b	$00                   ; M3+MOD_ON
	dc.b	$00                   ; M3+MOD_ONCE
	dc.w	$0000                 ; M3+MOD_PHASE
	dc.l	$00000000             ; M3+MOD_TABLE
	dc.w	$0000                 ; M3+MOD_SPEED
	dc.w	$0000                 ; M3+MOD_DEPTH
	dc.w	$0040                 ; M3+MOD_BASE
	dc.w	$0000                 ; M3+MOD_VALUE
	dc.l	$00020178             ; M3+MOD_TARGET
; M4: note period (base), pitch shimmer -> M1 base
	dc.b	$00                   ; M4+MOD_ON
	dc.b	$00                   ; M4+MOD_ONCE
	dc.w	$0000                 ; M4+MOD_PHASE
	dc.l	$00000000             ; M4+MOD_TABLE
	dc.w	$0000                 ; M4+MOD_SPEED
	dc.w	$0000                 ; M4+MOD_DEPTH
	dc.w	$0153                 ; M4+MOD_BASE
	dc.w	$0000                 ; M4+MOD_VALUE
	dc.l	$0002018C             ; M4+MOD_TARGET
; the channel fields
	dc.w	$0040                 ; CH_VOL
	dc.w	$0153                 ; CH_PER
	dc.l	$00028892             ; CH_SAMPLE
	dc.l	smp_08892             ; CH_SAMPLE_OLD
	dc.w	$0769                 ; CH_LEN
	dc.l	$000202B8             ; CH_LOOP
	dc.w	$0010                 ; CH_LOOPLEN
	dc.b	$00                   ; CH_TRIG
	dc.b	$00                   ; CH_TIE
	dc.b	$00                   ; CH_TIE_OLD
	dc.b	$00                   ; (unused)
	dc.l	$00DFF020             ; CH_PAULA
	dc.b	$02                   ; CH_HW
	dc.b	$00                   ; (unused)
	dc.w	$0000                 ; CH_M2_OUT
	dc.b	$00                   ; CH_SEQ
	dc.b	$00                   ; CH_SEQ_TRIG
	dc.l	$00000000             ; CH_SEQ_START
	dc.w	$0000                 ; CH_SEQ_MUL
	dc.l	$00000000             ; CH_SEQ_POS
	dc.w	$0000                 ; CH_SEQ_WAIT
	dc.l	$00021888             ; CH_LIST
	dc.l	$00021898             ; CH_LIST_POS
	dc.l	$00020FCA             ; CH_PAT_POS
	dc.w	$0001                 ; CH_WAIT
	dc.l	$0002016C             ; CH_IRQ_SRC

; channel 3 (CH_SIZE bytes: 5 modulators, then the CH_ fields). The values are set at run time;
; these are left over in the original file (pointers among them stay numbers: the player sets
; them before it reads them, e.g. MOD_TABLE $0003B4F4 = tab_rise at $20000)
ch3:
; M0: volume envelope -> CH_VOL
	dc.b	$01                   ; MOD_ON
	dc.b	$01                   ; MOD_ONCE
	dc.w	$1018                 ; MOD_PHASE
	dc.l	$0003B4F4             ; MOD_TABLE
	dc.w	$0028                 ; MOD_SPEED
	dc.w	$0015                 ; MOD_DEPTH
	dc.w	$0014                 ; MOD_BASE
	dc.w	$0014                 ; MOD_VALUE
	dc.l	$00020274             ; MOD_TARGET
; M1: vibrato -> CH_PER
	dc.b	$00                   ; M1+MOD_ON
	dc.b	$01                   ; M1+MOD_ONCE
	dc.w	$0000                 ; M1+MOD_PHASE
	dc.l	$00000000             ; M1+MOD_TABLE
	dc.w	$0000                 ; M1+MOD_SPEED
	dc.w	$0000                 ; M1+MOD_DEPTH
	dc.w	$00B4                 ; M1+MOD_BASE
	dc.w	$0000                 ; M1+MOD_VALUE
	dc.l	$00020276             ; M1+MOD_TARGET
; M2: -> CH_M2_OUT (unused)
	dc.b	$00                   ; M2+MOD_ON
	dc.b	$00                   ; M2+MOD_ONCE
	dc.w	$0000                 ; M2+MOD_PHASE
	dc.l	$00000000             ; M2+MOD_TABLE
	dc.w	$0000                 ; M2+MOD_SPEED
	dc.w	$0000                 ; M2+MOD_DEPTH
	dc.w	$0000                 ; M2+MOD_BASE
	dc.w	$0000                 ; M2+MOD_VALUE
	dc.l	$00020292             ; M2+MOD_TARGET
; M3: volume level (base) -> M0 base
	dc.b	$00                   ; M3+MOD_ON
	dc.b	$00                   ; M3+MOD_ONCE
	dc.w	$0000                 ; M3+MOD_PHASE
	dc.l	$00000000             ; M3+MOD_TABLE
	dc.w	$0000                 ; M3+MOD_SPEED
	dc.w	$0000                 ; M3+MOD_DEPTH
	dc.w	$0014                 ; M3+MOD_BASE
	dc.w	$0000                 ; M3+MOD_VALUE
	dc.l	$0002021C             ; M3+MOD_TARGET
; M4: note period (base), pitch shimmer -> M1 base
	dc.b	$00                   ; M4+MOD_ON
	dc.b	$00                   ; M4+MOD_ONCE
	dc.w	$0000                 ; M4+MOD_PHASE
	dc.l	$00000000             ; M4+MOD_TABLE
	dc.w	$0000                 ; M4+MOD_SPEED
	dc.w	$0000                 ; M4+MOD_DEPTH
	dc.w	$00B4                 ; M4+MOD_BASE
	dc.w	$0000                 ; M4+MOD_VALUE
	dc.l	$00020230             ; M4+MOD_TARGET
; the channel fields
	dc.w	$0028                 ; CH_VOL
	dc.w	$00B4                 ; CH_PER
	dc.l	$00023BAE             ; CH_SAMPLE
	dc.l	smp_03BAE             ; CH_SAMPLE_OLD
	dc.w	$2673                 ; CH_LEN
	dc.l	$00023BBE             ; CH_LOOP
	dc.w	$266B                 ; CH_LOOPLEN
	dc.b	$00                   ; CH_TRIG
	dc.b	$01                   ; CH_TIE
	dc.b	$01                   ; CH_TIE_OLD
	dc.b	$00                   ; (unused)
	dc.l	$00DFF030             ; CH_PAULA
	dc.b	$03                   ; CH_HW
	dc.b	$00                   ; (unused)
	dc.w	$0000                 ; CH_M2_OUT
	dc.b	$00                   ; CH_SEQ
	dc.b	$00                   ; CH_SEQ_TRIG
	dc.l	$00000000             ; CH_SEQ_START
	dc.w	$0000                 ; CH_SEQ_MUL
	dc.l	$00000000             ; CH_SEQ_POS
	dc.w	$0000                 ; CH_SEQ_WAIT
	dc.l	$00021940             ; CH_LIST
	dc.l	$00021948             ; CH_LIST_POS
	dc.l	$00020F00             ; CH_PAT_POS
	dc.w	$0161                 ; CH_WAIT
	dc.l	$00020210             ; CH_IRQ_SRC
	dc.w	$0000,$0000

; the silent sample (16 words): the loop part of one-shot instruments
silence:
	dc.w	$0000,$0000,$0000,$0000,$0000,$0000,$0000,$0000
	dc.w	$0000,$0000,$0000,$0000,$0000,$0000,$0000,$0000

; ---------------------------------------------------------------------------------------------------- the player

; entry +$00: the stand-alone demo of the original file: song A until a click, fade out, song B
; until a click, fade out (ticked by its own vertical blank server, vbl_hook)
demo:
	bsr.w	audio_ints_off                                   ; $02D8
	bsr.w	init_a                                           ; $02DC
	bsr.w	vbl_hook                                         ; $02E0
	bsr.w	wait_click                                       ; $02E4
	bsr.w	fade_out                                         ; $02E8
	bsr.w	audio_ints_off                                   ; $02EC
	bsr.w	init_b                                           ; $02F0
	bsr.w	vbl_hook                                         ; $02F4
	bsr.w	wait_click                                       ; $02F8
	bsr.w	fade_out                                         ; $02FC
	clr.l	D0                                               ; $0300
	rts                                                    ; $0302

; entry +$04: start song A (the lists of song A, then song_start)
init_a:
	bsr.w	lists_a                                          ; $0304
	bra.w	song_start                                       ; $0308

; entry +$08: start song B
init_b:
	bsr.w	lists_b                                          ; $030C

; volume $80, no fade; every channel to the start of its list (rewind) and reset
; (chan_init); the audio interrupt on (audio_hook)
song_start:
	move.w	#$80,volume.l                                   ; $0310
	clr.w	fading.l                                         ; $0318
	bsr.w	rewind                                           ; $031E
	bsr.w	chan_init                                        ; $0322
	bra.w	audio_hook                                       ; $0326

; CH_LIST of the 4 channels := song A
lists_a:
	move.l	#list_a_ch0,ch0+CH_LIST.l                       ; $032A
	move.l	#list_a_ch1,ch1+CH_LIST.l                       ; $0334
	move.l	#list_a_ch2,ch2+CH_LIST.l                       ; $033E
	move.l	#list_a_ch3,ch3+CH_LIST.l                       ; $0348
	rts                                                    ; $0352

; CH_LIST of the 4 channels := song B (inside song A's lists, after its pattern_end)
lists_b:
	move.l	#list_b_ch0,ch0+CH_LIST.l                       ; $0354
	move.l	#list_b_ch1,ch1+CH_LIST.l                       ; $035E
	move.l	#list_b_ch2,ch2+CH_LIST.l                       ; $0368
	move.l	#list_b_ch3,ch3+CH_LIST.l                       ; $0372
	rts                                                    ; $037C

; every channel to the start of its list and its first pattern
rewind:
	bsr.w	rewind_lists                                     ; $037E
	moveq	#$3,D0                                           ; $0382
L0384:
	bsr.w	next_pattern                                     ; $0384
	dbra	D0,L0384                                          ; $0388
	rts                                                    ; $038C

; CH_LIST_POS := CH_LIST, CH_WAIT := 0, for the 4 channels
rewind_lists:
	movea.l	#ch0+CH_LIST,A0                                ; $038E
	movea.l	#ch0+CH_LIST_POS,A1                            ; $0394
	movea.l	#ch0+CH_WAIT,A2                                ; $039A
	moveq	#$3,D0                                           ; $03A0
L03A2:
	clr.w	(A2)                                             ; $03A2
	move.l	(A0),(A1)                                       ; $03A4
	adda.l	#$a4,A0                                         ; $03A6
	adda.l	#$a4,A1                                         ; $03AC
	adda.l	#$a4,A2                                         ; $03B2
	dbra	D0,L03A2                                          ; $03B8
	rts                                                    ; $03BC

; channel D0: the next pattern of its list into CH_PAT_POS. A 0 in the list (the end):
; every channel starts its list again (rewind, chan_init), D0 := 4 (do_patterns starts over)
next_pattern:
	bsr.w	chan_ptr                                         ; $03BE
	movea.l	(CH_LIST_POS,A0),A2                            ; $03C2
	tst.l	(A2)                                             ; $03C6
	movea.l	(A2)+,A3                                       ; $03C8
	bne.w	L03DA                                            ; $03CA
	bsr.w	rewind                                           ; $03CE
	bsr.w	chan_init                                        ; $03D2
	moveq	#$4,D0                                           ; $03D6
	rts                                                    ; $03D8
L03DA:
	move.l	A3,(CH_PAT_POS,A0)                              ; $03DA
	move.l	A2,(CH_LIST_POS,A0)                             ; $03DE
	rts                                                    ; $03E2

; A0 := channel structure D0 (0..3)
chan_ptr:
	move.w	D0,D1                                           ; $03E4
	dbra	D1,L03F4                                          ; $03E6
	movea.l	#ch0,A0                                        ; $03EA
	bra.w	L0416                                            ; $03F0
L03F4:
	dbra	D1,L0402                                          ; $03F4
	movea.l	#ch1,A0                                        ; $03F8
	bra.w	L0416                                            ; $03FE
L0402:
	dbra	D1,L0410                                          ; $0402
	movea.l	#ch2,A0                                        ; $0406
	bra.w	L0416                                            ; $040C
L0410:
	movea.l	#ch3,A0                                        ; $0410
L0416:
	rts                                                    ; $0416

; A0 := $DFF000 + 16 * D0: Paula channel D0 at AUD_xx (AUD_LC = $A0 ...)
paula_ptr:
	move.l	#$dff00,D1                                      ; $0418
	or.w	D0,D1                                             ; $041E
	lsl.l	#4,D1                                            ; $0420
	movea.l	D1,A0                                          ; $0422
	rts                                                    ; $0424

; reset the 4 channels: modulators off, M0 and M1 one-shot, M2-M4 looping, period 400;
; the modulator targets: M0 -> CH_VOL, M1 -> CH_PER, M2 -> CH_M2_OUT (unused),
; M3 -> M0 base (volume level), M4 -> M1 base (period); instrument rest (silence);
; channel k plays on Paula channel k (CH_HW, CH_PAULA, CH_IRQ_SRC = itself)
chan_init:
	clr.l	D2                                               ; $0426
	moveq	#$3,D0                                           ; $0428
L042A:
	bsr.w	chan_ptr                                         ; $042A
	clr.b	(MOD_ON,A0)                                      ; $042E
	clr.b	(M1+MOD_ON,A0)                                   ; $0432
	clr.b	(M2+MOD_ON,A0)                                   ; $0436
	clr.b	(M3+MOD_ON,A0)                                   ; $043A
	clr.b	(M4+MOD_ON,A0)                                   ; $043E
	clr.w	(MOD_VALUE,A0)                                   ; $0442
	clr.w	(M1+MOD_VALUE,A0)                                ; $0446
	clr.w	(M2+MOD_VALUE,A0)                                ; $044A
	clr.w	(M3+MOD_VALUE,A0)                                ; $044E
	clr.w	(M4+MOD_VALUE,A0)                                ; $0452
	clr.w	(M2+MOD_BASE,A0)                                 ; $0456
	clr.w	(M3+MOD_BASE,A0)                                 ; $045A
	move.w	#400,(M4+MOD_BASE,A0)                           ; $045E
	move.b	#$1,(MOD_ONCE,A0)                               ; $0464
	move.b	#$1,(M1+MOD_ONCE,A0)                            ; $046A
	clr.b	(M2+MOD_ONCE,A0)                                 ; $0470
	clr.b	(M3+MOD_ONCE,A0)                                 ; $0474
	clr.b	(M4+MOD_ONCE,A0)                                 ; $0478
	lea	(CH_VOL,A0),A1                                     ; $047C
	move.l	A1,(MOD_TARGET,A0)                              ; $0480
	lea	(CH_PER,A0),A1                                     ; $0484
	move.l	A1,(M1+MOD_TARGET,A0)                           ; $0488
	lea	(CH_M2_OUT,A0),A1                                  ; $048C
	move.l	A1,(M2+MOD_TARGET,A0)                           ; $0490
	lea	(MOD_BASE,A0),A1                                   ; $0494
	move.l	A1,(M3+MOD_TARGET,A0)                           ; $0498
	lea	(M1+MOD_BASE,A0),A1                                ; $049C
	move.l	A1,(M4+MOD_TARGET,A0)                           ; $04A0
	clr.b	(CH_SEQ,A0)                                      ; $04A4
	bsr.w	instr_A10                                        ; $04A8
	clr.b	(CH_TRIG,A0)                                     ; $04AC
	move.l	A0,(CH_IRQ_SRC,A0)                              ; $04B0
	move.b	D0,(CH_HW,A0)                                   ; $04B4
	movea.l	A0,A2                                          ; $04B8
	bsr.w	paula_ptr                                        ; $04BA
	move.l	A0,(CH_PAULA,A2)                                ; $04BE
	movea.l	A2,A0                                          ; $04C2
	dbra	D0,L042A                                          ; $04C4
	rts                                                    ; $04C8

; the demo only: the level 3 vector -> vbl_server, vertical blank interrupt on
vbl_hook:
	move.l	VEC_LEVEL3.l,old_level3.l                       ; $04CA
	move.l	#vbl_server,VEC_LEVEL3.l                        ; $04D4
	move.w	#$c020,INTENA.l                                 ; $04DE
	rts                                                    ; $04E6

; the level 4 vector -> audio_int (old one saved), the 4 audio interrupts on (INTENA
; $C780: also the master bit). The loop parts of the samples depend on it.
audio_hook:
	move.l	VEC_LEVEL4.l,old_level4.l                       ; $04E8
	move.l	#audio_int,VEC_LEVEL4.l                         ; $04F2
	move.w	#$c780,INTENA.l                                 ; $04FC
	rts                                                    ; $0504

; the demo only: wait for a left mouse click (press and release)
wait_click:
	btst	#$6,CIAAPRA.l                                     ; $0506
	bne.w	wait_click                                       ; $050E
L0512:
	btst	#$6,CIAAPRA.l                                     ; $0512
	beq.w	L0512                                            ; $051A
	rts                                                    ; $051E

; entry +$10: fade out (the vertical blank server lowers volume to 0), then the level 3
; vector back and cleanup (the demo only: it needs vbl_server)
fade_out:
	move.w	#$1,fading.l                                    ; $0520
L0528:
	tst.w	fading.l                                         ; $0528
	bne.w	L0528                                            ; $052E
	move.l	old_level3.l,VEC_LEVEL3.l                       ; $0532

; entry +$14: audio interrupts off, the level 4 vector back, audio DMA off
cleanup:
	move.w	#$780,INTENA.l                                  ; $053C
	move.l	old_level4.l,VEC_LEVEL4.l                       ; $0544
	move.w	#$f,DMACON.l                                    ; $054E
	rts                                                    ; $0556

; the 4 audio interrupts off
audio_ints_off:
	move.w	#$780,INTENA.l                                  ; $0558
	rts                                                    ; $0560

; the demo's vertical blank interrupt: tick; while fading volume - 1 per frame; then on to
; the old level 3 vector
vbl_server:
	movem.l	D0-D7/A0-A6,-(A7)                              ; $0562
	bsr.w	tick                                             ; $0566
	movem.l	(A7)+,D0-D7/A0-A6                              ; $056A
	move.l	old_level3.l,-(A7)                              ; $056E
	tst.w	fading.l                                         ; $0574
	beq.w	L058E                                            ; $057A
	subq.w	#1,volume.l                                     ; $057E
	bne.w	L058E                                            ; $0584
	clr.w	fading.l                                         ; $0588
L058E:
	rts                                                    ; $058E

; entry +$0C: one 50 Hz step: patterns, note sequences, modulators, Paula
tick:
	bsr.w	do_patterns                                      ; $0590
	bsr.w	do_sequences                                     ; $0594
	bsr.w	do_modulators                                    ; $0598
	bra.w	do_paula                                         ; $059C

; per channel: count CH_WAIT down; at 0 read pattern commands (words) until a wait:
; 0 end of pattern (next_pattern), 1 / 2 note sequence (pointer, factor; 2: every step
; starts the note anew), 3 route (2 bytes: channel, Paula channel), 4 instrument (pointer
; to its routine), 5 wait (ticks), >= $80 note (the Paula period), else bad_command
do_patterns:
	moveq	#$3,D0                                           ; $05A0
L05A2:
	bsr.w	chan_ptr                                         ; $05A2
L05A6:
	tst.w	(CH_WAIT,A0)                                     ; $05A6
	beq.w	L05B8                                            ; $05AA
	subq.w	#1,(CH_WAIT,A0)                                 ; $05AE
	dbra	D0,L05A2                                          ; $05B2
	rts                                                    ; $05B6
L05B8:
	movea.l	(CH_PAT_POS,A0),A1                             ; $05B8
L05BC:
	move.w	(A1)+,D1                                        ; $05BC
	tst.w	D1                                               ; $05BE
	bne.w	L05D4                                            ; $05C0
	bsr.w	next_pattern                                     ; $05C4
	cmpi.w	#$4,D0                                          ; $05C8
	beq.w	do_patterns                                      ; $05CC
	bra.w	L05B8                                            ; $05D0
L05D4:
	cmpi.w	#$1,D1                                          ; $05D4
	beq.w	cmd_seq                                          ; $05D8
	cmpi.w	#$2,D1                                          ; $05DC
	beq.w	cmd_seq_trig                                     ; $05E0
	cmpi.w	#$4,D1                                          ; $05E4
	beq.w	cmd_instr                                        ; $05E8
	cmpi.w	#$5,D1                                          ; $05EC
	beq.w	cmd_wait                                         ; $05F0
	cmpi.w	#$3,D1                                          ; $05F4
	beq.w	cmd_route                                        ; $05F8
	move.w	D1,D2                                           ; $05FC
	andi.w	#$ff80,D2                                       ; $05FE
	bne.w	cmd_note                                         ; $0602

; a command 6..$7F: endless loop (adds to the word at address $180: a debug trap)
bad_command:
	addq.w	#1,$180.l                                       ; $0606
	bra.w	bad_command                                      ; $060C

; command 1: note sequence, the note started once
cmd_seq:
	clr.b	(CH_SEQ_TRIG,A0)                                 ; $0610
	bra.w	L061E                                            ; $0614

; command 2: note sequence, every step starts the note
cmd_seq_trig:
	move.b	#$1,(CH_SEQ_TRIG,A0)                            ; $0618
L061E:
	move.b	#$1,(CH_SEQ,A0)                                 ; $061E
	move.l	(A1),(CH_SEQ_START,A0)                          ; $0624
	move.l	(A1)+,(CH_SEQ_POS,A0)                           ; $0628
	move.w	(A1)+,(CH_SEQ_MUL,A0)                           ; $062C
	clr.w	(CH_SEQ_WAIT,A0)                                 ; $0630
	bsr.w	note_on                                          ; $0634
	bra.w	L05BC                                            ; $0638

; command 4: call the instrument routine (A0 = the channel); a new sample: CH_TRIG := 1
; (DMA off for one tick, then the new sample), or $80 (at once) if the last instrument
; was tied (CH_TIE)
cmd_instr:
	movea.l	(A1)+,A2                                       ; $063C
	movem.l	D0/A0-A1,-(A7)                                 ; $063E
	jsr	(A2)                                               ; $0642
	movem.l	(A7)+,D0/A0-A1                                 ; $0644
	movea.l	(CH_SAMPLE,A0),A4                              ; $0648
	cmpa.l	(CH_SAMPLE_OLD,A0),A4                           ; $064C
	beq.w	L0670                                            ; $0650
	move.l	A4,(CH_SAMPLE_OLD,A0)                           ; $0654
	tst.b	(CH_TIE_OLD,A0)                                  ; $0658
	beq.w	L066A                                            ; $065C
	move.b	#$80,(CH_TRIG,A0)                               ; $0660
	bra.w	L0670                                            ; $0666
L066A:
	move.b	#$1,(CH_TRIG,A0)                                ; $066A
L0670:
	move.b	(CH_TIE,A0),(CH_TIE_OLD,A0)                     ; $0670
	bra.w	L05BC                                            ; $0676

; command 3: channel X plays on Paula channel Y (its DMA off, CH_HW / CH_PAULA of X; the
; audio interrupt of Y takes X's loop part: CH_IRQ_SRC of channel Y := X)
cmd_route:
	movem.l	D0/A0,-(A7)                                    ; $067A
	clr.w	D0                                               ; $067E
	move.b	(A1)+,D0                                        ; $0680
	bsr.w	chan_ptr                                         ; $0682
	move.b	#$1,(CH_TRIG,A0)                                ; $0686
	movea.l	A0,A2                                          ; $068C
	move.b	(A1)+,D0                                        ; $068E
	clr.w	D2                                               ; $0690
	bset	D0,D2                                             ; $0692
	move.w	D2,DMACON.l                                     ; $0694
	move.b	D0,(CH_HW,A2)                                   ; $069A
	bsr.w	paula_ptr                                        ; $069E
	move.l	A0,(CH_PAULA,A2)                                ; $06A2
	bsr.w	chan_ptr                                         ; $06A6
	move.l	A2,(CH_IRQ_SRC,A0)                              ; $06AA
	movem.l	(A7)+,D0/A0                                    ; $06AE
	bra.w	L05BC                                            ; $06B2

; command 5: CH_WAIT := n, on with the next channel
cmd_wait:
	move.w	(A1)+,(CH_WAIT,A0)                              ; $06B6
	move.l	A1,(CH_PAT_POS,A0)                              ; $06BA
	bra.w	L05A6                                            ; $06BE

; a note: M4 base (the period) := the word, no note sequence, note_on
cmd_note:
	move.w	D1,(M4+MOD_BASE,A0)                             ; $06C2
	clr.b	(CH_SEQ,A0)                                      ; $06C6
	bsr.w	note_on                                          ; $06CA
	bra.w	L05BC                                            ; $06CE

; per channel with a note sequence (CH_SEQ): every CH_SEQ_WAIT ticks the next pair
; (factor, ticks): period := factor * CH_SEQ_MUL / 428 into the M4 base; a 0 starts the
; sequence again; CH_SEQ_TRIG: note_on at every step
do_sequences:
	moveq	#$3,D0                                           ; $06D2
L06D4:
	bsr.w	chan_ptr                                         ; $06D4
	tst.b	(CH_SEQ,A0)                                      ; $06D8
	bne.w	L06E6                                            ; $06DC
L06E0:
	dbra	D0,L06D4                                          ; $06E0
	rts                                                    ; $06E4
L06E6:
	tst.w	(CH_SEQ_WAIT,A0)                                 ; $06E6
	beq.w	L06F6                                            ; $06EA
L06EE:
	subq.w	#1,(CH_SEQ_WAIT,A0)                             ; $06EE
	bra.w	L06E0                                            ; $06F2
L06F6:
	movea.l	(CH_SEQ_POS,A0),A1                             ; $06F6
	tst.w	(A1)                                             ; $06FA
	bne.w	L070A                                            ; $06FC
	move.l	(CH_SEQ_START,A0),(CH_SEQ_POS,A0)               ; $0700
	bra.w	L06F6                                            ; $0706
L070A:
	move.w	(A1)+,D4                                        ; $070A
	mulu.w	(CH_SEQ_MUL,A0),D4                              ; $070C
	divu.w	#428,D4                                         ; $0710
	move.w	D4,(M4+MOD_BASE,A0)                             ; $0714
	move.w	(A1)+,(CH_SEQ_WAIT,A0)                          ; $0718
	move.l	A1,(CH_SEQ_POS,A0)                              ; $071C
	tst.b	(CH_SEQ_TRIG,A0)                                 ; $0720
	beq.w	L06EE                                            ; $0724
	bsr.w	note_on                                          ; $0728
	bra.w	L06EE                                            ; $072C

; M0 and M1 phase := 0 (envelope and vibrato from the start); CH_TRIG := 1, or $80 if tied
note_on:
	clr.w	(MOD_PHASE,A0)                                   ; $0730
	clr.w	(M1+MOD_PHASE,A0)                                ; $0734
	tst.b	(CH_TIE,A0)                                      ; $0738
	bne.w	L0748                                            ; $073C
	move.b	#$1,(CH_TRIG,A0)                                ; $0740
	rts                                                    ; $0746
L0748:
	move.b	#$80,(CH_TRIG,A0)                               ; $0748
	rts                                                    ; $074E

; per channel, M4 down to M0 (A0 = the modulator): if on, value := table[phase / 16]
; * depth / 128 and phase += speed (phase $1000 = the table's end: a one-shot
; modulator stops there, a looping one wraps); then always *target := base + value
do_modulators:
	moveq	#$3,D0                                           ; $0750
L0752:
	bsr.w	chan_ptr                                         ; $0752
	adda.l	#$50,A0                                         ; $0756
	moveq	#$4,D1                                           ; $075C
L075E:
	tst.b	(MOD_ON,A0)                                      ; $075E
	bne.w	L0784                                            ; $0762
L0766:
	move.w	(MOD_VALUE,A0),D2                               ; $0766
	add.w	(MOD_BASE,A0),D2                                 ; $076A
	movea.l	(MOD_TARGET,A0),A2                             ; $076E
	move.w	D2,(A2)                                         ; $0772
	suba.l	#$14,A0                                         ; $0774
	dbra	D1,L075E                                          ; $077A
	dbra	D0,L0752                                          ; $077E
	rts                                                    ; $0782
L0784:
	cmpi.w	#$1000,(MOD_PHASE,A0)                           ; $0784
	blt.w	L079C                                            ; $078A
	tst.b	(MOD_ONCE,A0)                                    ; $078E
	bne.w	L0766                                            ; $0792
	subi.w	#$1000,(MOD_PHASE,A0)                           ; $0796
L079C:
	clr.l	D3                                               ; $079C
	move.w	(MOD_PHASE,A0),D3                               ; $079E
	lsr.w	#4,D3                                            ; $07A2
	movea.l	(MOD_TABLE,A0),A2                              ; $07A4
	move.b	(0,A2,D3.l),D2                                  ; $07A8
	ext.w	D2                                               ; $07AC
	muls.w	(MOD_DEPTH,A0),D2                               ; $07AE
	divs.w	#128,D2                                         ; $07B2
	move.w	D2,(MOD_VALUE,A0)                               ; $07B6
	move.w	(MOD_SPEED,A0),D2                               ; $07BA
	add.w	D2,(MOD_PHASE,A0)                                ; $07BE
	bra.w	L0766                                            ; $07C2

; per channel (A2 = its Paula registers): CH_TRIG 1: DMA and audio interrupt off, volume 0,
; CH_TRIG := $80 (one tick of silence); CH_TRIG $80: sample (CH_SAMPLE, CH_LEN) into Paula,
; its audio interrupt on (it fires when Paula has taken the sample: audio_int sets the
; loop part), CH_TRIG := 0; then always: DMA on, AUD_VOL := CH_VOL * volume / 128,
; AUD_PER := CH_PER
do_paula:
	moveq	#$3,D0                                           ; $07C6
L07C8:
	bsr.w	chan_ptr                                         ; $07C8
	movea.l	(CH_PAULA,A0),A2                               ; $07CC
	clr.w	D3                                               ; $07D0
	move.b	(CH_HW,A0),D3                                   ; $07D2
	tst.b	(CH_TRIG,A0)                                     ; $07D6
	beq.w	L0834                                            ; $07DA
	bmi.w	L0802                                            ; $07DE
	move.b	#$80,(CH_TRIG,A0)                               ; $07E2
	clr.w	D2                                               ; $07E8
	bset	D3,D2                                             ; $07EA
	move.w	D2,DMACON.l                                     ; $07EC
	lsl.w	#7,D2                                            ; $07F2
	move.w	D2,INTENA.l                                     ; $07F4
	clr.w	(AUD_VOL,A2)                                     ; $07FA
	bra.w	L0858                                            ; $07FE
L0802:
	clr.b	(CH_TRIG,A0)                                     ; $0802
	clr.w	D2                                               ; $0806
	bset	D3,D2                                             ; $0808
	move.w	#$8000,(AUD_LEN,A2)                             ; $080A
	lsl.w	#7,D2                                            ; $0810
	move.w	D2,INTREQ.l                                     ; $0812
	ori.w	#$8000,D2                                        ; $0818
	move.w	D2,INTENA.l                                     ; $081C
	move.w	(CH_LEN,A0),(AUD_LEN,A2)                        ; $0822
	move.l	(CH_SAMPLE,A0),(AUD_LC,A2)                      ; $0828
	move.w	(CH_PER,A0),(AUD_PER,A2)                        ; $082E
L0834:
	move.w	#$8000,D2                                       ; $0834
	bset	D3,D2                                             ; $0838
	move.w	D2,DMACON.l                                     ; $083A
	move.w	(CH_VOL,A0),D4                                  ; $0840
	mulu.w	volume.l,D4                                     ; $0844
	divu.w	#128,D4                                         ; $084A
	move.w	D4,(AUD_VOL,A2)                                 ; $084E
	move.w	(CH_PER,A0),(AUD_PER,A2)                        ; $0852
L0858:
	dbra	D0,L07C8                                          ; $0858
	rts                                                    ; $085C

; level 4 interrupt
audio_int:
	movem.l	D2/A2,-(A7)                                    ; $085E
	bsr.w	audio_int_work                                   ; $0862
	movem.l	(A7)+,D2/A2                                    ; $0866
	rte                                                    ; $086A

; the Paula channel whose audio interrupt fired gets the loop part (CH_LOOP, CH_LOOPLEN)
; of the channel in its CH_IRQ_SRC as its next sample; its interrupt off again
audio_int_work:
	move.w	INTREQR.l,D2                                    ; $086C
	btst	#$7,D2                                            ; $0872
	bne.w	L0894                                            ; $0876
	btst	#$8,D2                                            ; $087A
	bne.w	L08BC                                            ; $087E
	btst	#$9,D2                                            ; $0882
	bne.w	L08E4                                            ; $0886
	btst	#$a,D2                                            ; $088A
	bne.w	L090C                                            ; $088E
	rts                                                    ; $0892
L0894:
	movea.l	ch0+CH_IRQ_SRC.l,A2                            ; $0894
	move.w	(CH_LOOPLEN,A2),AUD0LEN.l                       ; $089A
	move.l	(CH_LOOP,A2),AUD0LC.l                           ; $08A2
	move.w	#$80,INTREQ.l                                   ; $08AA
	move.w	#$80,INTENA.l                                   ; $08B2
	rts                                                    ; $08BA
L08BC:
	movea.l	ch1+CH_IRQ_SRC.l,A2                            ; $08BC
	move.w	(CH_LOOPLEN,A2),AUD1LEN.l                       ; $08C2
	move.l	(CH_LOOP,A2),AUD1LC.l                           ; $08CA
	move.w	#$100,INTREQ.l                                  ; $08D2
	move.w	#$100,INTENA.l                                  ; $08DA
	rts                                                    ; $08E2
L08E4:
	movea.l	ch2+CH_IRQ_SRC.l,A2                            ; $08E4
	move.w	(CH_LOOPLEN,A2),AUD2LEN.l                       ; $08EA
	move.l	(CH_LOOP,A2),AUD2LC.l                           ; $08F2
	move.w	#$200,INTREQ.l                                  ; $08FA
	move.w	#$200,INTENA.l                                  ; $0902
	rts                                                    ; $090A
L090C:
	movea.l	ch3+CH_IRQ_SRC.l,A2                            ; $090C
	move.w	(CH_LOOPLEN,A2),AUD3LEN.l                       ; $0912
	move.l	(CH_LOOP,A2),AUD3LC.l                           ; $091A
	move.w	#$400,INTREQ.l                                  ; $0922
	move.w	#$400,INTENA.l                                  ; $092A
	rts                                                    ; $0932

; the end of a song part: wait 65535 ticks (about 22 minutes)
pattern_end:
	p_instr	instr_A10
	p_wait	65535
	p_end

; a note sequence
seq_940:
	dc.w	428,8		; factor, ticks
	dc.w	240,4		; factor, ticks
	dc.w	214,4		; factor, ticks
	dc.w	360,8		; factor, ticks
	dc.w	320,4		; factor, ticks
	dc.w	285,4		; factor, ticks
	dc.w	0			; start again

; ------------------------------------------------------------------------------- helpers and instruments (A0 = the channel)

; instrument helper: modulators M0, M1, M3, M4 off, their values and depths 0
mods_off:
	clr.b	(MOD_ON,A0)                                      ; $095A
	clr.b	(M1+MOD_ON,A0)                                   ; $095E
	clr.b	(M3+MOD_ON,A0)                                   ; $0962
	clr.b	(M4+MOD_ON,A0)                                   ; $0966
	clr.w	(MOD_VALUE,A0)                                   ; $096A
	clr.w	(M1+MOD_VALUE,A0)                                ; $096E
	clr.w	(M3+MOD_VALUE,A0)                                ; $0972
	clr.w	(M4+MOD_VALUE,A0)                                ; $0976
	clr.w	(MOD_DEPTH,A0)                                   ; $097A
	clr.w	(M1+MOD_DEPTH,A0)                                ; $097E
	clr.w	(M3+MOD_DEPTH,A0)                                ; $0982
	clr.w	(M4+MOD_DEPTH,A0)                                ; $0986
	rts                                                    ; $098A

; instrument helper: M4 (period) = tab_arp, looping, speed 400, depth 7: the period jumps by
; +0 / +4 / +1 (tab_arp * 7 / 128), 25 table entries per tick: a fast pitch shimmer
arp_on:
	move.b	#$1,(M4+MOD_ON,A0)                              ; $098C
	clr.b	(M4+MOD_ONCE,A0)                                 ; $0992
	move.l	#tab_arp,(M4+MOD_TABLE,A0)                      ; $0996
	clr.w	(M4+MOD_PHASE,A0)                                ; $099E
	move.w	#7,(M4+MOD_DEPTH,A0)                            ; $09A2
	move.w	#400,(M4+MOD_SPEED,A0)                          ; $09A8
	rts                                                    ; $09AE

; instrument helper: M0 (volume) = one-shot falling envelope tab_fall, speed 200
env_fall_fast:
	move.b	#$1,(MOD_ON,A0)                                 ; $09B0
	move.b	#$1,(MOD_ONCE,A0)                               ; $09B6
	move.l	#tab_fall,(MOD_TABLE,A0)                        ; $09BC
	clr.w	(MOD_PHASE,A0)                                   ; $09C4
	move.w	#200,(MOD_SPEED,A0)                             ; $09C8
	rts                                                    ; $09CE

; instrument helper: M0 (volume) = one-shot falling envelope tab_fall, speed 40
env_fall_slow:
	move.b	#$1,(MOD_ON,A0)                                 ; $09D0
	move.b	#$1,(MOD_ONCE,A0)                               ; $09D6
	move.l	#tab_fall,(MOD_TABLE,A0)                        ; $09DC
	clr.w	(MOD_PHASE,A0)                                   ; $09E4
	move.w	#40,(MOD_SPEED,A0)                              ; $09E8
	rts                                                    ; $09EE

; instrument helper: M0 (volume) = one-shot envelope tab_curve, speed 150 (no instrument
; of these songs uses it)
env_curve:
	move.b	#$1,(MOD_ON,A0)                                 ; $09F0
	move.b	#$1,(MOD_ONCE,A0)                               ; $09F6
	move.l	#tab_curve,(MOD_TABLE,A0)                       ; $09FC
	clr.w	(MOD_PHASE,A0)                                   ; $0A04
	move.w	#150,(MOD_SPEED,A0)                             ; $0A08
	rts                                                    ; $0A0E

; rest: the silent sample
; volume level 0 (M3 base)
; no envelope
; used 49x in A0, A1, A2, A3, B0, B1, B2, B3 (song + channel); notes 856
instr_A10:
	bsr.w	mods_off                                         ; $0A10
	move.l	#silence,(CH_SAMPLE,A0)                         ; $0A14
	move.l	#silence,(CH_LOOP,A0)                           ; $0A1C
	move.w	#16,(CH_LEN,A0)                                 ; $0A24
	move.w	#16,(CH_LOOPLEN,A0)                             ; $0A2A
	clr.w	(M3+MOD_BASE,A0)                                 ; $0A30
	move.b	#$1,(CH_TIE,A0)                                 ; $0A34
	rts                                                    ; $0A3A

; sample smp_02F34 (3194 bytes), then loops smp_02F80 (3118 bytes), tied (no tick of silence before it)
; volume level 20 (M3 base)
; envelope tab_rise (one-shot, 41 ticks): volume 0 -> 40, pitch shimmer (arp_on)
; used 2x in A0, A1 (song + channel); notes 180
instr_A3C:
	bsr.w	instr_A60                                        ; $0A3C
	bsr.w	env_fall_fast                                    ; $0A40
	move.l	#tab_rise,(MOD_TABLE,A0)                        ; $0A44
	move.w	#20,(M3+MOD_BASE,A0)                            ; $0A4C
	move.w	#21,(MOD_DEPTH,A0)                              ; $0A52
	move.w	#100,(MOD_SPEED,A0)                             ; $0A58
	rts                                                    ; $0A5E

; sample smp_02F34 (3194 bytes), then loops smp_02F80 (3118 bytes), tied (no tick of silence before it)
; volume level 40 (M3 base)
; pitch shimmer (arp_on)
; used 4x in A0, A1 (song + channel); notes 180, 202
instr_A60:
	bsr.w	mods_off                                         ; $0A60
	move.l	#smp_02F34,(CH_SAMPLE,A0)                       ; $0A64
	move.l	#smp_02F80,(CH_LOOP,A0)                         ; $0A6C
	move.w	#1597,(CH_LEN,A0)                               ; $0A74
	move.w	#1559,(CH_LOOPLEN,A0)                           ; $0A7A
	move.w	#40,(M3+MOD_BASE,A0)                            ; $0A80
	move.b	#$1,(CH_TIE,A0)                                 ; $0A86
	bsr.w	arp_on                                           ; $0A8C
	rts                                                    ; $0A90

; sample smp_019B4 (5504 bytes), then silence (one-shot), tied (no tick of silence before it)
; volume level 54 (M3 base)
; pitch shimmer (arp_on)
; the other modulators stay as the last instrument left them (no mods_off)
; used 4x in A0, A1 (song + channel); notes 180, 202
instr_A92:
	move.l	#smp_019B4,(CH_SAMPLE,A0)                       ; $0A92
	move.l	#silence,(CH_LOOP,A0)                           ; $0A9A
	move.w	#2752,(CH_LEN,A0)                               ; $0AA2
	move.w	#16,(CH_LOOPLEN,A0)                             ; $0AA8
	move.w	#54,(M3+MOD_BASE,A0)                            ; $0AAE
	move.b	#$1,(CH_TIE,A0)                                 ; $0AB4
	bsr.w	arp_on                                           ; $0ABA
	rts                                                    ; $0ABE

; modifier: keeps the current sample
; volume level 15 (M3 base)
; envelope tab_rise (one-shot, 103 ticks): volume 0 -> 30
; used 1x in B0 (song + channel); notes 164
instr_AC0:
	bsr.w	env_fall_slow                                    ; $0AC0
	move.l	#tab_rise,(MOD_TABLE,A0)                        ; $0AC4
	move.w	#15,(M3+MOD_BASE,A0)                            ; $0ACC
	move.w	#16,(MOD_DEPTH,A0)                              ; $0AD2
	rts                                                    ; $0AD8

; not called by any pattern (an unused instrument: fade-in, volume level 54)
instr_ADA_unused:
	bsr.w	env_fall_fast                                    ; $0ADA
	move.l	#tab_rise,(MOD_TABLE,A0)                        ; $0ADE
	move.w	#54,(M3+MOD_BASE,A0)                            ; $0AE6
	move.w	#10,(MOD_DEPTH,A0)                              ; $0AEC
	rts                                                    ; $0AF2

; modifier: keeps the current sample
; volume level 15 (M3 base)
; envelope tab_fall (one-shot, 103 ticks): volume 30 -> 0
; used 4x in A3, B0, B1, B3 (song + channel); notes 164..428
instr_AF4:
	bsr.w	env_fall_slow                                    ; $0AF4
	move.w	#15,(M3+MOD_BASE,A0)                            ; $0AF8
	move.w	#16,(MOD_DEPTH,A0)                              ; $0AFE
	rts                                                    ; $0B04

; sample smp_03BAE (19686 bytes), then loops smp_03BBE (19670 bytes), tied (no tick of silence before it)
; volume level 20 (M3 base)
; envelope tab_rise (one-shot, 103 ticks): volume 0 -> 40
; used 4x in A3, B3 (song + channel); notes 180
instr_B06:
	bsr.w	mods_off                                         ; $0B06
	move.l	#smp_03BAE,(CH_SAMPLE,A0)                       ; $0B0A
	move.l	#smp_03BBE,(CH_LOOP,A0)                         ; $0B12
	move.w	#9843,(CH_LEN,A0)                               ; $0B1A
	move.w	#9835,(CH_LOOPLEN,A0)                           ; $0B20
	bsr.w	env_fall_slow                                    ; $0B26
	move.l	#tab_rise,(MOD_TABLE,A0)                        ; $0B2A
	move.w	#20,(M3+MOD_BASE,A0)                            ; $0B32
	move.w	#21,(MOD_DEPTH,A0)                              ; $0B38
	move.b	#$1,(CH_TIE,A0)                                 ; $0B3E
	rts                                                    ; $0B44

; sample smp_03BAE (19686 bytes), then loops smp_03BBE (19670 bytes), tied (no tick of silence before it)
; volume level 32 (M3 base)
; envelope tab_rise (one-shot, 103 ticks): volume 0 -> 64
; used 1x in B3 (song + channel); notes 180
instr_B46:
	bsr.w	instr_B06                                        ; $0B46
	move.w	#32,(M3+MOD_BASE,A0)                            ; $0B4A
	move.w	#33,(MOD_DEPTH,A0)                              ; $0B50
	rts                                                    ; $0B56

; sample smp_197D1 (6946 bytes), then loops smp_14668 (27788 bytes)
; volume level 40 (M3 base)
; no envelope
; used 10x in B0 (song + channel); notes 164
instr_B58:
	bsr.w	mods_off                                         ; $0B58
	move.l	#smp_197D1,(CH_SAMPLE,A0)                       ; $0B5C
	move.l	#smp_14668,(CH_LOOP,A0)                         ; $0B64
	move.w	#3473,(CH_LEN,A0)                               ; $0B6C
	move.w	#13894,(CH_LOOPLEN,A0)                          ; $0B72
	move.b	#$0,(CH_TIE,A0)                                 ; $0B78
	move.w	#40,(M3+MOD_BASE,A0)                            ; $0B7E
	rts                                                    ; $0B84

; sample smp_11C94 (10626 bytes), then loops smp_11CEE (10536 bytes)
; volume level 64 (M3 base)
; no envelope
; used 6x in B0, B1 (song + channel); notes 214
instr_B86:
	bsr.w	mods_off                                         ; $0B86
	move.l	#smp_11C94,(CH_SAMPLE,A0)                       ; $0B8A
	move.l	#smp_11CEE,(CH_LOOP,A0)                         ; $0B92
	move.w	#5313,(CH_LEN,A0)                               ; $0B9A
	move.w	#5268,(CH_LOOPLEN,A0)                           ; $0BA0
	move.w	#64,(M3+MOD_BASE,A0)                            ; $0BA6
	clr.b	(CH_TIE,A0)                                      ; $0BAC
	rts                                                    ; $0BB0

; sample smp_0FCFE (8086 bytes), then silence (one-shot)
; volume level 64 (M3 base)
; no envelope
; used 66x in B0, B1, B2, B3 (song + channel); notes 160..190
instr_BB2:
	bsr.w	mods_off                                         ; $0BB2
	move.l	#smp_0FCFE,(CH_SAMPLE,A0)                       ; $0BB6
	move.l	#silence,(CH_LOOP,A0)                           ; $0BBE
	move.w	#4043,(CH_LEN,A0)                               ; $0BC6
	move.w	#16,(CH_LOOPLEN,A0)                             ; $0BCC
	move.w	#64,(M3+MOD_BASE,A0)                            ; $0BD2
	clr.b	(CH_TIE,A0)                                      ; $0BD8
	rts                                                    ; $0BDC

; sample smp_0D036 (11464 bytes), then silence (one-shot)
; volume level 64 (M3 base)
; no envelope
; used 34x in B0, B1, B2, B3 (song + channel); notes 180
instr_BDE:
	bsr.w	mods_off                                         ; $0BDE
	move.l	#smp_0D036,(CH_SAMPLE,A0)                       ; $0BE2
	move.l	#silence,(CH_LOOP,A0)                           ; $0BEA
	move.w	#5732,(CH_LEN,A0)                               ; $0BF2
	move.w	#16,(CH_LOOPLEN,A0)                             ; $0BF8
	move.w	#64,(M3+MOD_BASE,A0)                            ; $0BFE
	clr.b	(CH_TIE,A0)                                      ; $0C04
	rts                                                    ; $0C08

; sample smp_08892 (3794 bytes), then silence (one-shot)
; volume level 64 (M3 base)
; no envelope
; used 43x in A0, A1, B2 (song + channel); notes 160..360
instr_C0A:
	bsr.w	mods_off                                         ; $0C0A
	move.l	#smp_08892,(CH_SAMPLE,A0)                       ; $0C0E
	move.l	#silence,(CH_LOOP,A0)                           ; $0C16
	move.w	#1897,(CH_LEN,A0)                               ; $0C1E
	move.w	#16,(CH_LOOPLEN,A0)                             ; $0C24
	move.w	#64,(M3+MOD_BASE,A0)                            ; $0C2A
	clr.b	(CH_TIE,A0)                                      ; $0C30
	rts                                                    ; $0C34

; sample smp_08892 (3794 bytes), then silence (one-shot)
; volume level 35 (M3 base)
; no envelope
; used 32x in B2, B3 (song + channel); notes 142..360
instr_C36:
	bsr.w	instr_C0A                                        ; $0C36
	move.w	#35,(M3+MOD_BASE,A0)                            ; $0C3A
	rts                                                    ; $0C40

; sample smp_0C85E (2008 bytes), then loops smp_0C88E (1960 bytes)
; volume level 44 (M3 base)
; envelope tab_fall (one-shot, 21 ticks): volume 63 -> 25
; used 40x in B3 (song + channel); notes 180..269
instr_C42:
	bsr.w	mods_off                                         ; $0C42
	move.l	#smp_0C85E,(CH_SAMPLE,A0)                       ; $0C46
	move.l	#smp_0C88E,(CH_LOOP,A0)                         ; $0C4E
	move.w	#1004,(CH_LEN,A0)                               ; $0C56
	move.w	#980,(CH_LOOPLEN,A0)                            ; $0C5C
	clr.b	(CH_TIE,A0)                                      ; $0C62
	bsr.w	env_fall_fast                                    ; $0C66
	move.w	#44,(M3+MOD_BASE,A0)                            ; $0C6A
	move.w	#20,(MOD_DEPTH,A0)                              ; $0C70
	rts                                                    ; $0C76

; sample smp_0BF76 (2280 bytes), then loops smp_0BFAA (2228 bytes)
; volume level 44 (M3 base)
; envelope tab_fall (one-shot, 21 ticks): volume 63 -> 25
; used 28x in B3 (song + channel); notes 214, 285
instr_C78:
	bsr.w	mods_off                                         ; $0C78
	move.l	#smp_0BF76,(CH_SAMPLE,A0)                       ; $0C7C
	move.l	#smp_0BFAA,(CH_LOOP,A0)                         ; $0C84
	move.w	#1140,(CH_LEN,A0)                               ; $0C8C
	move.w	#1114,(CH_LOOPLEN,A0)                           ; $0C92
	clr.b	(CH_TIE,A0)                                      ; $0C98
	bsr.w	env_fall_fast                                    ; $0C9C
	move.w	#44,(M3+MOD_BASE,A0)                            ; $0CA0
	move.w	#20,(MOD_DEPTH,A0)                              ; $0CA6
	rts                                                    ; $0CAC

; sample smp_0B300 (3190 bytes), then loops smp_0BDF6 (384 bytes)
; volume level 25 (M3 base)
; envelope tab_fall (one-shot, 103 ticks): volume 34 -> 16
; used 22x in B0, B1 (song + channel); notes 320..720
instr_CAE:
	bsr.w	L0CBA                                            ; $0CAE
	move.w	#25,(M3+MOD_BASE,A0)                            ; $0CB2
	rts                                                    ; $0CB8
L0CBA:
	bsr.w	mods_off                                         ; $0CBA
	move.l	#smp_0B300,(CH_SAMPLE,A0)                       ; $0CBE
	move.l	#smp_0BDF6,(CH_LOOP,A0)                         ; $0CC6
	move.w	#1595,(CH_LEN,A0)                               ; $0CCE
	move.w	#192,(CH_LOOPLEN,A0)                            ; $0CD4
	clr.b	(CH_TIE,A0)                                      ; $0CDA
	bsr.w	env_fall_slow                                    ; $0CDE
	move.w	#15,(M3+MOD_BASE,A0)                            ; $0CE2
	move.w	#10,(MOD_DEPTH,A0)                              ; $0CE8
	rts                                                    ; $0CEE

; sample smp_0B300 (3190 bytes), then loops smp_0BDF6 (384 bytes)
; volume level 20 (M3 base)
; envelope tab_fall (one-shot, 103 ticks): volume 34 -> 6
; used 12x in B1, B3 (song + channel); notes 214..538
instr_CF0:
	bsr.w	L0CBA                                            ; $0CF0
	move.w	#20,(M3+MOD_BASE,A0)                            ; $0CF4
	move.w	#15,(MOD_DEPTH,A0)                              ; $0CFA
	rts                                                    ; $0D00

; sample smp_0A1A2 (4446 bytes), then loops smp_0A1FC (4356 bytes)
; volume level 20 (M3 base)
; envelope tab_fall (one-shot, 21 ticks): volume 34 -> 6
; used 10x in B0, B3 (song + channel); notes 214..320; also with the note sequence
instr_D02:
	bsr.w	mods_off                                         ; $0D02
	move.l	#smp_0A1A2,(CH_SAMPLE,A0)                       ; $0D06
	move.l	#smp_0A1FC,(CH_LOOP,A0)                         ; $0D0E
	move.w	#2223,(CH_LEN,A0)                               ; $0D16
	move.w	#2178,(CH_LOOPLEN,A0)                           ; $0D1C
	clr.b	(CH_TIE,A0)                                      ; $0D22
	bsr.w	env_fall_fast                                    ; $0D26
	move.w	#20,(M3+MOD_BASE,A0)                            ; $0D2A
	move.w	#15,(MOD_DEPTH,A0)                              ; $0D30
	rts                                                    ; $0D36

; sample smp_09764 (2622 bytes), then loops smp_09812 (2448 bytes)
; volume level 30 (M3 base)
; envelope tab_fall (one-shot, 21 ticks): volume 54 -> 6
; used 12x in B2, B3 (song + channel); notes 214..480
instr_D38:
	bsr.w	mods_off                                         ; $0D38
	move.l	#smp_09764,(CH_SAMPLE,A0)                       ; $0D3C
	move.l	#smp_09812,(CH_LOOP,A0)                         ; $0D44
	move.w	#1311,(CH_LEN,A0)                               ; $0D4C
	move.w	#1224,(CH_LOOPLEN,A0)                           ; $0D52
	clr.b	(CH_TIE,A0)                                      ; $0D58
	bsr.w	env_fall_fast                                    ; $0D5C
	move.w	#30,(M3+MOD_BASE,A0)                            ; $0D60
	move.w	#25,(MOD_DEPTH,A0)                              ; $0D66
	rts                                                    ; $0D6C

; ------------------------------------------------------------------------------------------------------ patterns
pat_0D6E:
	p_instr	instr_A10
	p_note	856     ; C-1
	p_wait	8
	p_end
pat_0D7C_unused:
	p_instr	instr_A10
	p_wait	128
	p_end
pat_0D88:
	p_instr	instr_A10
	p_wait	256
	p_end
pat_0D94:
	p_instr	instr_A10
	p_wait	256
	p_instr	instr_A3C
	p_note	180     ; D#3
	p_wait	36
	p_instr	instr_A92
	p_note	180     ; D#3
	p_wait	19
	p_instr	instr_A60
	p_note	202     ; C#3
	p_wait	36
	p_instr	instr_A92
	p_note	202     ; C#3
	p_wait	18
	p_instr	instr_A60
	p_note	180     ; D#3
	p_wait	19
	p_instr	instr_C0A
	p_note	180     ; D#3
	p_wait	28
	p_instr	instr_A10
	p_note	856     ; C-1
	p_wait	100
	p_end
pat_0DF4:
	p_instr	instr_A10
	p_wait	259
	p_instr	instr_A3C
	p_note	180     ; D#3
	p_wait	36
	p_instr	instr_A92
	p_note	180     ; D#3
	p_wait	19
	p_instr	instr_A60
	p_note	202     ; C#3
	p_wait	36
	p_instr	instr_A92
	p_note	202     ; C#3
	p_wait	18
	p_instr	instr_A60
	p_note	180     ; D#3
	p_wait	16
	p_instr	instr_C0A
	p_note	360     ; D#2
	p_wait	28
	p_instr	instr_A10
	p_note	856     ; C-1
	p_wait	100
	p_end
pat_0E54:
	p_instr	instr_A10
	p_wait	129
	p_instr	instr_B58
	p_instr	instr_AC0
	p_note	164     ; F-3 (~164)
	p_wait	128
	p_instr	instr_B58
	p_note	164     ; F-3 (~164)
	p_wait	512
	p_end
pat_0E7E:
	p_instr	instr_B58
	p_note	164     ; F-3 (~164)
	p_wait	512
	p_end
pat_0E8C:
	p_instr	instr_B86
	p_note	214     ; C-3
	p_wait	512
	p_end
pat_0E9A:
	p_instr	instr_B58
	p_note	164     ; F-3 (~164)
	p_wait	384
	p_instr	instr_AF4
	p_note	164     ; F-3 (~164)
	p_wait	128
	p_end
pat_0EB4:
	p_instr	instr_B06
	p_note	180     ; D#3
	p_wait	512
	p_instr	instr_AF4
	p_note	180     ; D#3
	p_wait	128
	p_end
pat_0ECE:
	p_instr	instr_B06
	p_note	180     ; D#3
	p_wait	704
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	32
	p_instr	instr_BDE
	p_note	180     ; D#3
	p_wait	32
	p_end
pat_0EF4:
	p_instr	instr_B06
	p_note	180     ; D#3
	p_wait	512
	p_end
pat_0F02_unused:
	p_instr	instr_B06
	p_note	180     ; D#3
	p_wait	256
	p_end
pat_0F10:
	p_instr	instr_B46
	p_note	180     ; D#3
	p_wait	512
	p_end
pat_0F1E:
	p_instr	instr_B06
	p_note	180     ; D#3
	p_wait	768
	p_instr	instr_AF4
	p_note	180     ; D#3
	p_wait	256
	p_end
pat_0F38:
	p_instr	instr_C0A
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	32
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	15
	p_instr	instr_BB2
	p_note	190     ; D-3
	p_wait	33
	p_instr	instr_BDE
	p_note	180     ; D#3
	p_wait	32
	p_end
pat_0F94:
	p_instr	instr_C0A
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	32
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	254     ; A-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	32
	p_note	169     ; E-3
	p_wait	16
	p_end
pat_0FE4:
	p_instr	instr_A10
	p_wait	2
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	30
	p_instr	instr_C36
	p_note	180     ; D#3
	p_wait	8
	p_note	240     ; A#2
	p_wait	8
	p_note	285     ; G-2
	p_wait	8
	p_note	360     ; D#2
	p_wait	8
	p_instr	instr_A10
	p_wait	1
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	31
	p_instr	instr_C36
	p_note	180     ; D#3
	p_wait	8
	p_note	240     ; A#2
	p_wait	8
	p_note	285     ; G-2
	p_wait	8
	p_note	360     ; D#2
	p_wait	8
	p_instr	instr_C0A
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	254     ; A-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	32
	p_note	254     ; A-2
	p_wait	16
	p_end
pat_1072:
	p_instr	instr_C0A
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	32
	p_note	339     ; E-2
	p_wait	32
	p_note	339     ; E-2
	p_wait	16
	p_note	254     ; A-2
	p_wait	32
	p_note	169     ; E-3
	p_wait	16
	p_instr	instr_D38
	p_note	480     ; A#1
	p_wait	4
	p_note	360     ; D#2
	p_wait	4
	p_note	269     ; G#2
	p_wait	4
	p_note	240     ; A#2
	p_wait	4
	p_note	452     ; B-1
	p_wait	4
	p_note	381     ; D-2
	p_wait	4
	p_note	254     ; A-2
	p_wait	4
	p_note	226     ; B-2
	p_wait	4
	p_end
pat_10F2:
	p_instr	instr_C0A
	p_note	254     ; A-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	8
	p_note	254     ; A-2
	p_wait	8
	p_note	254     ; A-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	254     ; A-2
	p_wait	16
	p_note	254     ; A-2
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	254     ; A-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_end
pat_113C:
	p_instr	instr_BDE
	p_note	180     ; D#3
	p_wait	32
	p_instr	instr_BB2
	p_note	160     ; F-3
	p_wait	16
	p_note	160     ; F-3
	p_wait	16
	p_instr	instr_BDE
	p_note	180     ; D#3
	p_wait	48
	p_instr	instr_BB2
	p_note	160     ; F-3
	p_wait	16
	p_end
pat_1174:
	p_instr	instr_CAE
	p_note	428     ; C-2
	p_wait	16
	p_note	428     ; C-2
	p_wait	16
	p_note	360     ; D#2
	p_wait	16
	p_note	320     ; F-2
	p_wait	8
	p_note	428     ; C-2
	p_wait	56
	p_note	480     ; A#1
	p_wait	16
	p_note	538     ; G#1
	p_wait	16
	p_note	538     ; G#1
	p_wait	16
	p_note	640     ; F-1
	p_wait	16
	p_note	508     ; A-1
	p_wait	24
	p_note	480     ; A#1
	p_wait	40
	p_note	452     ; B-1
	p_wait	16
	p_end
pat_11C4:
	p_instr	instr_CAE
	p_note	428     ; C-2
	p_wait	24
	p_note	428     ; C-2
	p_wait	8
	p_note	428     ; C-2
	p_wait	16
	p_note	480     ; A#1
	p_wait	24
	p_note	428     ; C-2
	p_wait	8
	p_note	428     ; C-2
	p_wait	16
	p_note	428     ; C-2
	p_wait	16
	p_note	480     ; A#1
	p_wait	16
	p_note	538     ; G#1
	p_wait	24
	p_note	640     ; F-1
	p_wait	8
	p_note	538     ; G#1
	p_wait	16
	p_note	508     ; A-1
	p_wait	8
	p_note	480     ; A#1
	p_wait	48
	p_note	480     ; A#1
	p_wait	8
	p_note	452     ; B-1
	p_wait	16
	p_end
pat_1226:
	p_instr	instr_D38
	p_note	214     ; C-3
	p_wait	4
	p_note	240     ; A#2
	p_wait	4
	p_note	285     ; G-2
	p_wait	4
	p_note	428     ; C-2
	p_wait	4
	p_instr	instr_C78
	p_note	214     ; C-3
	p_wait	16
	p_note	214     ; C-3
	p_wait	24
	p_instr	instr_C42
	p_note	240     ; A#2
	p_wait	24
	p_instr	instr_C78
	p_note	214     ; C-3
	p_wait	16
	p_note	214     ; C-3
	p_wait	48
	p_instr	instr_C42
	p_note	269     ; G#2
	p_wait	16
	p_note	269     ; G#2
	p_wait	40
	p_note	240     ; A#2
	p_wait	8
	p_note	240     ; A#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	32
	p_end
pat_129A:
	p_instr	instr_A10
	p_wait	1
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	31
	p_instr	instr_C36
	p_note	142     ; G-3
	p_wait	8
	p_note	180     ; D#3
	p_wait	8
	p_note	214     ; C-3
	p_wait	8
	p_note	142     ; G-3
	p_wait	8
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	32
	p_instr	instr_C36
	p_note	142     ; G-3
	p_wait	8
	p_note	180     ; D#3
	p_wait	8
	p_note	214     ; C-3
	p_wait	8
	p_note	142     ; G-3
	p_wait	8
	p_wait	16
	p_instr	instr_D02
	p_note	240     ; A#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	16
	p_note	285     ; G-2
	p_wait	8
	p_note	240     ; A#2
	p_wait	24
	p_note	285     ; G-2
	p_wait	16
	p_note	240     ; A#2
	p_wait	8
	p_note	214     ; C-3
	p_wait	24
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	32
	p_instr	instr_C36
	p_note	142     ; G-3
	p_wait	8
	p_note	180     ; D#3
	p_wait	8
	p_note	214     ; C-3
	p_wait	8
	p_note	142     ; G-3
	p_wait	8
	p_instr	instr_BB2
	p_note	180     ; D#3
	p_wait	32
	p_instr	instr_C36
	p_note	142     ; G-3
	p_wait	8
	p_note	180     ; D#3
	p_wait	8
	p_note	214     ; C-3
	p_wait	8
	p_note	142     ; G-3
	p_wait	8
	p_wait	16
	p_instr	instr_D02
	p_note	240     ; A#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	16
	p_note	285     ; G-2
	p_wait	8
	p_note	214     ; C-3
	p_wait	24
	p_note	240     ; A#2
	p_wait	16
	p_note	285     ; G-2
	p_wait	8
	p_note	320     ; F-2
	p_wait	24
	p_end
pat_13B6:
	p_instr	instr_CAE
	p_note	360     ; D#2
	p_wait	16
	p_note	360     ; D#2
	p_wait	8
	p_note	360     ; D#2
	p_wait	8
	p_note	360     ; D#2
	p_wait	16
	p_note	480     ; A#1
	p_wait	8
	p_note	360     ; D#2
	p_wait	16
	p_note	480     ; A#1
	p_wait	8
	p_note	360     ; D#2
	p_wait	16
	p_note	360     ; D#2
	p_wait	16
	p_note	480     ; A#1
	p_wait	16
	p_note	480     ; A#1
	p_wait	48
	p_note	720     ; D#1
	p_wait	16
	p_note	480     ; A#1
	p_wait	48
	p_note	452     ; B-1
	p_wait	16
	p_note	428     ; C-2
	p_wait	16
	p_note	428     ; C-2
	p_wait	8
	p_note	428     ; C-2
	p_wait	8
	p_note	428     ; C-2
	p_wait	16
	p_note	570     ; G-1
	p_wait	8
	p_note	428     ; C-2
	p_wait	16
	p_note	570     ; G-1
	p_wait	8
	p_note	428     ; C-2
	p_wait	16
	p_note	428     ; C-2
	p_wait	16
	p_note	428     ; C-2
	p_wait	8
	p_note	381     ; D-2
	p_wait	8
	p_note	570     ; G-1
	p_wait	48
	p_note	570     ; G-1
	p_wait	8
	p_note	538     ; G#1
	p_wait	40
	p_note	480     ; A#1
	p_wait	16
	p_note	452     ; B-1
	p_wait	16
	p_end
pat_1472:
	p_instr	instr_A10
	p_wait	16
	p_instr	instr_C42
	p_note	180     ; D#3
	p_wait	16
	p_note	180     ; D#3
	p_wait	24
	p_note	202     ; C#3
	p_wait	16
	p_instr	instr_C42
	p_note	180     ; D#3
	p_wait	24
	p_note	180     ; D#3
	p_wait	32
	p_instr	instr_A10
	p_wait	16
	p_instr	instr_C42
	p_note	240     ; A#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	24
	p_note	269     ; G#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	8
	p_note	240     ; A#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	16
	p_note	226     ; B-2
	p_wait	16
	p_instr	instr_A10
	p_wait	16
	p_instr	instr_C78
	p_note	214     ; C-3
	p_wait	16
	p_note	214     ; C-3
	p_wait	24
	p_instr	instr_C42
	p_note	240     ; A#2
	p_wait	16
	p_instr	instr_C78
	p_note	214     ; C-3
	p_wait	8
	p_note	214     ; C-3
	p_wait	16
	p_note	214     ; C-3
	p_wait	16
	p_instr	instr_C42
	p_note	269     ; G#2
	p_wait	16
	p_instr	instr_A10
	p_wait	16
	p_instr	instr_C78
	p_note	285     ; G-2
	p_wait	16
	p_note	285     ; G-2
	p_wait	40
	p_instr	instr_C42
	p_note	269     ; G#2
	p_wait	32
	p_note	240     ; A#2
	p_wait	24
	p_end
pat_155C:
	p_instr	instr_D02
	p_seq_trig	seq_940,428
	p_wait	64
	p_seq_trig	seq_940,640
	p_wait	64
	p_seq_trig	seq_940,570
	p_wait	64
	p_seq_trig	seq_940,428
	p_wait	64
	p_end
pat_1594:
	p_instr	instr_CF0
	p_note	428     ; C-2
	p_wait	16
	p_note	428     ; C-2
	p_wait	8
	p_note	480     ; A#1
	p_wait	8
	p_note	428     ; C-2
	p_wait	8
	p_note	360     ; D#2
	p_wait	16
	p_note	320     ; F-2
	p_wait	16
	p_note	320     ; F-2
	p_wait	16
	p_note	360     ; D#2
	p_wait	8
	p_note	320     ; F-2
	p_wait	8
	p_note	269     ; G#2
	p_wait	8
	p_note	320     ; F-2
	p_wait	16
	p_note	285     ; G-2
	p_wait	16
	p_note	240     ; A#2
	p_wait	16
	p_note	240     ; A#2
	p_wait	8
	p_note	285     ; G-2
	p_wait	8
	p_note	226     ; B-2
	p_wait	8
	p_note	214     ; C-3
	p_wait	16
	p_note	302     ; F#2
	p_wait	8
	p_note	320     ; F-2
	p_wait	8
	p_note	360     ; D#2
	p_wait	8
	p_note	320     ; F-2
	p_wait	8
	p_note	360     ; D#2
	p_wait	8
	p_note	428     ; C-2
	p_wait	8
	p_note	480     ; A#1
	p_wait	8
	p_end
pat_162C:
	p_instr	instr_C0A
	p_note	254     ; A-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	8
	p_note	254     ; A-2
	p_wait	8
	p_note	254     ; A-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	254     ; A-2
	p_wait	16
	p_note	254     ; A-2
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_note	169     ; E-3
	p_wait	8
	p_end
pat_1682:
	p_instr	instr_CF0
	p_note	428     ; C-2
	p_wait	24
	p_note	428     ; C-2
	p_wait	24
	p_note	480     ; A#1
	p_wait	16
	p_note	538     ; G#1
	p_wait	24
	p_note	538     ; G#1
	p_wait	24
	p_note	480     ; A#1
	p_wait	16
	p_end
pat_16AE:
	p_instr	instr_CF0
	p_instr	instr_AF4
	p_note	428     ; C-2
	p_wait	128
	p_end
pat_16C2:
	p_instr	instr_C0A
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	339     ; E-2
	p_wait	16
	p_note	169     ; E-3
	p_wait	16
	p_note	160     ; F-3
	p_wait	128
	p_end

; -------------------------------------------------------------------- the pattern lists (song B begins inside song A's)
list_a_ch0:
	dc.l	pat_0D6E                                          ; $1760
	dc.l	pat_0D94                                          ; $1764
	dc.l	pattern_end                                       ; $1768
list_b_ch0:
	dc.l	pat_0E54                                          ; $176C
	dc.l	pat_0E7E                                          ; $1770
	dc.l	pat_11C4                                          ; $1774
	dc.l	pat_11C4                                          ; $1778
	dc.l	pat_0E7E                                          ; $177C
	dc.l	pat_11C4                                          ; $1780
	dc.l	pat_11C4                                          ; $1784
	dc.l	pat_0E7E                                          ; $1788
	dc.l	pat_0E8C                                          ; $178C
	dc.l	pat_113C                                          ; $1790
	dc.l	pat_113C                                          ; $1794
	dc.l	pat_113C                                          ; $1798
	dc.l	pat_113C                                          ; $179C
	dc.l	pat_0E7E                                          ; $17A0
	dc.l	pat_11C4                                          ; $17A4
	dc.l	pat_11C4                                          ; $17A8
	dc.l	pat_155C                                          ; $17AC
	dc.l	pat_155C                                          ; $17B0
	dc.l	pat_113C                                          ; $17B4
	dc.l	pat_113C                                          ; $17B8
	dc.l	pat_113C                                          ; $17BC
	dc.l	pat_113C                                          ; $17C0
	dc.l	pat_0E7E                                          ; $17C4
	dc.l	pat_0E7E                                          ; $17C8
	dc.l	pat_0E8C                                          ; $17CC
	dc.l	pat_0E7E                                          ; $17D0
	dc.l	pat_11C4                                          ; $17D4
	dc.l	pat_11C4                                          ; $17D8
	dc.l	pat_0E9A                                          ; $17DC
	dc.l	pattern_end                                       ; $17E0
list_a_ch1:
	dc.l	pat_0D6E                                          ; $17E4
	dc.l	pat_0DF4                                          ; $17E8
	dc.l	pattern_end                                       ; $17EC
list_b_ch1:
	dc.l	pat_0D88                                          ; $17F0
	dc.l	pat_0D88                                          ; $17F4
	dc.l	pat_0D88                                          ; $17F8
	dc.l	pat_1174                                          ; $17FC
	dc.l	pat_1174                                          ; $1800
	dc.l	pat_0E8C                                          ; $1804
	dc.l	pat_1174                                          ; $1808
	dc.l	pat_1174                                          ; $180C
	dc.l	pat_0E8C                                          ; $1810
	dc.l	pat_13B6                                          ; $1814
	dc.l	pat_13B6                                          ; $1818
	dc.l	pat_113C                                          ; $181C
	dc.l	pat_113C                                          ; $1820
	dc.l	pat_113C                                          ; $1824
	dc.l	pat_113C                                          ; $1828
	dc.l	pat_1174                                          ; $182C
	dc.l	pat_1174                                          ; $1830
	dc.l	pat_0E8C                                          ; $1834
	dc.l	pat_1594                                          ; $1838
	dc.l	pat_1594                                          ; $183C
	dc.l	pat_1594                                          ; $1840
	dc.l	pat_1594                                          ; $1844
	dc.l	pat_1174                                          ; $1848
	dc.l	pat_1174                                          ; $184C
	dc.l	pat_13B6                                          ; $1850
	dc.l	pat_13B6                                          ; $1854
	dc.l	pat_1174                                          ; $1858
	dc.l	pat_1174                                          ; $185C
	dc.l	pat_0E8C                                          ; $1860
	dc.l	pat_1682                                          ; $1864
	dc.l	pat_1682                                          ; $1868
	dc.l	pat_1682                                          ; $186C
	dc.l	pat_16AE                                          ; $1870
	dc.l	pattern_end                                       ; $1874
list_a_ch2:
	dc.l	pat_0D6E                                          ; $1878
	dc.l	pattern_end                                       ; $187C
	dc.w	$0002,$0D88,$0002,$0D88
list_b_ch2:
	dc.l	pat_0D88                                          ; $1888
	dc.l	pat_0F94                                          ; $188C
	dc.l	pat_0F38                                          ; $1890
	dc.l	pat_0F94                                          ; $1894
	dc.l	pat_0F94                                          ; $1898
	dc.l	pat_0F94                                          ; $189C
	dc.l	pat_0F94                                          ; $18A0
	dc.l	pat_0FE4                                          ; $18A4
	dc.l	pat_0FE4                                          ; $18A8
	dc.l	pat_0F94                                          ; $18AC
	dc.l	pat_0F94                                          ; $18B0
	dc.l	pat_0F94                                          ; $18B4
	dc.l	pat_1072                                          ; $18B8
	dc.l	pat_0F94                                          ; $18BC
	dc.l	pat_1072                                          ; $18C0
	dc.l	pat_10F2                                          ; $18C4
	dc.l	pat_10F2                                          ; $18C8
	dc.l	pat_10F2                                          ; $18CC
	dc.l	pat_10F2                                          ; $18D0
	dc.l	pat_0FE4                                          ; $18D4
	dc.l	pat_0FE4                                          ; $18D8
	dc.l	pat_0F94                                          ; $18DC
	dc.l	pat_0F94                                          ; $18E0
	dc.l	pat_162C                                          ; $18E4
	dc.l	pat_162C                                          ; $18E8
	dc.l	pat_162C                                          ; $18EC
	dc.l	pat_162C                                          ; $18F0
	dc.l	pat_162C                                          ; $18F4
	dc.l	pat_162C                                          ; $18F8
	dc.l	pat_162C                                          ; $18FC
	dc.l	pat_162C                                          ; $1900
	dc.l	pat_0FE4                                          ; $1904
	dc.l	pat_0FE4                                          ; $1908
	dc.l	pat_0F94                                          ; $190C
	dc.l	pat_1072                                          ; $1910
	dc.l	pat_0F94                                          ; $1914
	dc.l	pat_1072                                          ; $1918
	dc.l	pat_0FE4                                          ; $191C
	dc.l	pat_0FE4                                          ; $1920
	dc.l	pat_0F94                                          ; $1924
	dc.l	pat_0F94                                          ; $1928
	dc.l	pat_16C2                                          ; $192C
	dc.l	pattern_end                                       ; $1930
list_a_ch3:
	dc.l	pat_0D6E                                          ; $1934
	dc.l	pat_0EB4                                          ; $1938
	dc.l	pattern_end                                       ; $193C
list_b_ch3:
	dc.l	pat_0ECE                                          ; $1940
	dc.l	pat_0EF4                                          ; $1944
	dc.l	pat_1226                                          ; $1948
	dc.l	pat_1226                                          ; $194C
	dc.l	pat_129A                                          ; $1950
	dc.l	pat_1226                                          ; $1954
	dc.l	pat_1226                                          ; $1958
	dc.l	pat_1472                                          ; $195C
	dc.l	pat_1472                                          ; $1960
	dc.l	pat_1682                                          ; $1964
	dc.l	pat_1682                                          ; $1968
	dc.l	pat_1682                                          ; $196C
	dc.l	pat_1682                                          ; $1970
	dc.l	pat_129A                                          ; $1974
	dc.l	pat_1226                                          ; $1978
	dc.l	pat_1226                                          ; $197C
	dc.l	pat_0F10                                          ; $1980
	dc.l	pat_113C                                          ; $1984
	dc.l	pat_113C                                          ; $1988
	dc.l	pat_113C                                          ; $198C
	dc.l	pat_113C                                          ; $1990
	dc.l	pat_129A                                          ; $1994
	dc.l	pat_1472                                          ; $1998
	dc.l	pat_1472                                          ; $199C
	dc.l	pat_129A                                          ; $19A0
	dc.l	pat_1226                                          ; $19A4
	dc.l	pat_1226                                          ; $19A8
	dc.l	pat_0F1E                                          ; $19AC
	dc.w	$0000,$0000

; ---------------------------------------------------------------- the samples (8 bit signed, read by Paula), then the tables
smp_019B4:
	incbin	"amiga/data/Sound/Music",$19B4,$1580
smp_02F34:
	incbin	"amiga/data/Sound/Music",$2F34,$4C
smp_02F80:
	incbin	"amiga/data/Sound/Music",$2F80,$C2E
smp_03BAE:
	incbin	"amiga/data/Sound/Music",$3BAE,$10
smp_03BBE:
	incbin	"amiga/data/Sound/Music",$3BBE,$4CD4
smp_08892:
	incbin	"amiga/data/Sound/Music",$8892,$ED2
smp_09764:
	incbin	"amiga/data/Sound/Music",$9764,$AE
smp_09812:
	incbin	"amiga/data/Sound/Music",$9812,$990
smp_0A1A2:
	incbin	"amiga/data/Sound/Music",$A1A2,$5A
smp_0A1FC:
	incbin	"amiga/data/Sound/Music",$A1FC,$1104
smp_0B300:
	incbin	"amiga/data/Sound/Music",$B300,$AF6
smp_0BDF6:
	incbin	"amiga/data/Sound/Music",$BDF6,$180
smp_0BF76:
	incbin	"amiga/data/Sound/Music",$BF76,$34
smp_0BFAA:
	incbin	"amiga/data/Sound/Music",$BFAA,$8B4
smp_0C85E:
	incbin	"amiga/data/Sound/Music",$C85E,$30
smp_0C88E:
	incbin	"amiga/data/Sound/Music",$C88E,$7A8
smp_0D036:
	incbin	"amiga/data/Sound/Music",$D036,$2CC8
smp_0FCFE:
	incbin	"amiga/data/Sound/Music",$FCFE,$1F96
smp_11C94:
	incbin	"amiga/data/Sound/Music",$11C94,$5A
smp_11CEE:
	incbin	"amiga/data/Sound/Music",$11CEE,$297A
smp_14668:
	incbin	"amiga/data/Sound/Music",$14668,$5169
smp_197D1:
	incbin	"amiga/data/Sound/Music",$197D1,$1B23

; modulator tables (256 signed bytes each, read by the CPU)
; an irregular curve (env_curve; no instrument of these songs uses it)
tab_curve:
	incbin	"amiga/data/Sound/Music",$1B2F4,$100
; falling ramp 127 -> -128 (env_fall_*, fade-out modifier)
tab_fall:
	incbin	"amiga/data/Sound/Music",$1B3F4,$100
; rising ramp -127 -> 127 (fade-in envelopes)
tab_rise:
	incbin	"amiga/data/Sound/Music",$1B4F4,$100
; arpeggio steps 0, 78, 32, ... (arp_on; with depth 7: period +0 / +4 / +1); runs on into the
; next 256 bytes, the end of the file
tab_arp:
	incbin	"amiga/data/Sound/Music",$1B5F4,$20C
