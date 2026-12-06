#!/usr/bin/env python3
"""Reconstruct the documented assembler source (vasm, Motorola syntax) of the original music player with its songs
(amiga/data/Sound/Music, absolute code for $20000) from the file and its relocation table (music_reloc.py).

The file, by offset:
  $0000  entry branches                    $0018  variables, the 4 channel structures, a silent sample
  $02D8  the player code                   $0934  pattern_end, a note sequence, helper and instrument routines
  $0D6E  the patterns                      $1760  the pattern lists of the 4 channels (song A, song B inside)
  $19B4  the samples                       $1B2F4 modulator tables (256 bytes each)
Code is disassembled (machine68k / Musashi) with the structure fields and hardware registers as names, patterns as
macros (one command per line), every address inside the file as a label (the 323 pointers of the relocation table
and the branch targets). The result is checked: assembled at $20000 it must be the original file byte for byte, at
$24000 the original with the table applied.

Written as port/amiga/music/player.s (2026-12-04); edit the documentation here (DOC, ROUTINES) and regenerate, or
edit player.s by hand from some point on (then this script is the record of how it was made).

    .buildtools/venv/bin/python port/tools/amiga/music_source.py --out port/amiga/music/player.s"""
import argparse, os, re, struct, subprocess, sys, tempfile
import machine68k as m

ROOT = __file__.rsplit('/port/tools/', 1)[0]
BASE = 0x20000
VASM = f'{ROOT}/.buildtools/amiga/vasmm68k_mot'
CH0, CH_SIZE = 0x24, 0xA4
SILENCE, CODE, PAT_END, SEQ, HELPERS, PATTERNS, LISTS, SAMPLES, TABLES, END = \
    0x2B8, 0x2D8, 0x934, 0x940, 0x95A, 0xD6E, 0x1760, 0x19B4, 0x1B2F4, 0x1B800

MOD = {0x0: 'MOD_ON', 0x1: 'MOD_ONCE', 0x2: 'MOD_PHASE', 0x4: 'MOD_TABLE', 0x8: 'MOD_SPEED', 0xA: 'MOD_DEPTH',
       0xC: 'MOD_BASE', 0xE: 'MOD_VALUE', 0x10: 'MOD_TARGET'}
CHF = {0x64: 'CH_VOL', 0x66: 'CH_PER', 0x68: 'CH_SAMPLE', 0x6C: 'CH_SAMPLE_OLD', 0x70: 'CH_LEN', 0x72: 'CH_LOOP',
       0x76: 'CH_LOOPLEN', 0x78: 'CH_TRIG', 0x79: 'CH_TIE', 0x7A: 'CH_TIE_OLD', 0x7C: 'CH_PAULA', 0x80: 'CH_HW',
       0x82: 'CH_M2_OUT', 0x84: 'CH_SEQ', 0x85: 'CH_SEQ_TRIG', 0x86: 'CH_SEQ_START', 0x8A: 'CH_SEQ_MUL',
       0x8C: 'CH_SEQ_POS', 0x90: 'CH_SEQ_WAIT', 0x92: 'CH_LIST', 0x96: 'CH_LIST_POS', 0x9A: 'CH_PAT_POS',
       0x9E: 'CH_WAIT', 0xA0: 'CH_IRQ_SRC'}
AUD = {0xA0: 'AUD_LC', 0xA4: 'AUD_LEN', 0xA6: 'AUD_PER', 0xA8: 'AUD_VOL'}
HW = {0xDFF01E: 'INTREQR', 0xDFF096: 'DMACON', 0xDFF09A: 'INTENA', 0xDFF09C: 'INTREQ', 0xBFE001: 'CIAAPRA',
      0xDFF0A0: 'AUD0LC', 0xDFF0A4: 'AUD0LEN', 0xDFF0B0: 'AUD1LC', 0xDFF0B4: 'AUD1LEN', 0xDFF0C0: 'AUD2LC',
      0xDFF0C4: 'AUD2LEN', 0xDFF0D0: 'AUD3LC', 0xDFF0D4: 'AUD3LEN', 0x6C: 'VEC_LEVEL3', 0x70: 'VEC_LEVEL4'}
VARS = {0x18: 'volume', 0x1A: 'fading', 0x1C: 'old_level3', 0x20: 'old_level4'}
TABLE_NAMES = {0x1B2F4: 'tab_curve', 0x1B3F4: 'tab_fall', 0x1B4F4: 'tab_rise', 0x1B5F4: 'tab_arp'}
TABLE_DOC = {0x1B2F4: 'an irregular curve (env_curve; no instrument of these songs uses it)',
             0x1B3F4: 'falling ramp 127 -> -128 (env_fall_*, fade-out modifier)',
             0x1B4F4: 'rising ramp -127 -> 127 (fade-in envelopes)',
             0x1B5F4: 'arpeggio steps 0, 78, 32, ... (arp_on; with depth 7: period +0 / +4 / +1); runs on into the\n'
                      '; next 256 bytes, the end of the file'}

# routines: offset -> (label, comment lines)
ROUTINES = {
    0x2D8: ('demo', ['entry +$00: the stand-alone demo of the original file: song A until a click, fade out, song B',
                     'until a click, fade out (ticked by its own vertical blank server, vbl_hook)']),
    0x304: ('init_a', ['entry +$04: start song A (the lists of song A, then song_start)']),
    0x30C: ('init_b', ['entry +$08: start song B']),
    0x310: ('song_start', ['volume $80, no fade; every channel to the start of its list (rewind) and reset',
                           '(chan_init); the audio interrupt on (audio_hook)']),
    0x32A: ('lists_a', ['CH_LIST of the 4 channels := song A']),
    0x354: ('lists_b', ['CH_LIST of the 4 channels := song B (inside song A\'s lists, after its pattern_end)']),
    0x37E: ('rewind', ['every channel to the start of its list and its first pattern']),
    0x38E: ('rewind_lists', ['CH_LIST_POS := CH_LIST, CH_WAIT := 0, for the 4 channels']),
    0x3BE: ('next_pattern', ['channel D0: the next pattern of its list into CH_PAT_POS. A 0 in the list (the end):',
                             'every channel starts its list again (rewind, chan_init), D0 := 4 (do_patterns starts over)']),
    0x3E4: ('chan_ptr', ['A0 := channel structure D0 (0..3)']),
    0x418: ('paula_ptr', ['A0 := $DFF000 + 16 * D0: Paula channel D0 at AUD_xx (AUD_LC = $A0 ...)']),
    0x426: ('chan_init', ['reset the 4 channels: modulators off, M0 and M1 one-shot, M2-M4 looping, period 400;',
                          'the modulator targets: M0 -> CH_VOL, M1 -> CH_PER, M2 -> CH_M2_OUT (unused),',
                          'M3 -> M0 base (volume level), M4 -> M1 base (period); instrument rest (silence);',
                          'channel k plays on Paula channel k (CH_HW, CH_PAULA, CH_IRQ_SRC = itself)']),
    0x4CA: ('vbl_hook', ['the demo only: the level 3 vector -> vbl_server, vertical blank interrupt on']),
    0x4E8: ('audio_hook', ['the level 4 vector -> audio_int (old one saved), the 4 audio interrupts on (INTENA',
                           '$C780: also the master bit). The loop parts of the samples depend on it.']),
    0x506: ('wait_click', ['the demo only: wait for a left mouse click (press and release)']),
    0x520: ('fade_out', ['entry +$10: fade out (the vertical blank server lowers volume to 0), then the level 3',
                         'vector back and cleanup (the demo only: it needs vbl_server)']),
    0x53C: ('cleanup', ['entry +$14: audio interrupts off, the level 4 vector back, audio DMA off']),
    0x558: ('audio_ints_off', ['the 4 audio interrupts off']),
    0x562: ('vbl_server', ['the demo\'s vertical blank interrupt: tick; while fading volume - 1 per frame; then on to',
                           'the old level 3 vector']),
    0x590: ('tick', ['entry +$0C: one 50 Hz step: patterns, note sequences, modulators, Paula']),
    0x5A0: ('do_patterns', ['per channel: count CH_WAIT down; at 0 read pattern commands (words) until a wait:',
                            '0 end of pattern (next_pattern), 1 / 2 note sequence (pointer, factor; 2: every step',
                            'starts the note anew), 3 route (2 bytes: channel, Paula channel), 4 instrument (pointer',
                            'to its routine), 5 wait (ticks), >= $80 note (the Paula period), else bad_command']),
    0x606: ('bad_command', ['a command 6..$7F: endless loop (adds to the word at address $180: a debug trap)']),
    0x610: ('cmd_seq', ['command 1: note sequence, the note started once']),
    0x618: ('cmd_seq_trig', ['command 2: note sequence, every step starts the note']),
    0x63C: ('cmd_instr', ['command 4: call the instrument routine (A0 = the channel); a new sample: CH_TRIG := 1',
                          '(DMA off for one tick, then the new sample), or $80 (at once) if the last instrument',
                          'was tied (CH_TIE)']),
    0x67A: ('cmd_route', ['command 3: channel X plays on Paula channel Y (its DMA off, CH_HW / CH_PAULA of X; the',
                          'audio interrupt of Y takes X\'s loop part: CH_IRQ_SRC of channel Y := X)']),
    0x6B6: ('cmd_wait', ['command 5: CH_WAIT := n, on with the next channel']),
    0x6C2: ('cmd_note', ['a note: M4 base (the period) := the word, no note sequence, note_on']),
    0x6D2: ('do_sequences', ['per channel with a note sequence (CH_SEQ): every CH_SEQ_WAIT ticks the next pair',
                             '(factor, ticks): period := factor * CH_SEQ_MUL / 428 into the M4 base; a 0 starts the',
                             'sequence again; CH_SEQ_TRIG: note_on at every step']),
    0x730: ('note_on', ['M0 and M1 phase := 0 (envelope and vibrato from the start); CH_TRIG := 1, or $80 if tied']),
    0x750: ('do_modulators', ['per channel, M4 down to M0 (A0 = the modulator): if on, value := table[phase / 16]',
                              '* depth / 128 and phase += speed (phase $1000 = the table\'s end: a one-shot',
                              'modulator stops there, a looping one wraps); then always *target := base + value']),
    0x7C6: ('do_paula', ['per channel (A2 = its Paula registers): CH_TRIG 1: DMA and audio interrupt off, volume 0,',
                         'CH_TRIG := $80 (one tick of silence); CH_TRIG $80: sample (CH_SAMPLE, CH_LEN) into Paula,',
                         'its audio interrupt on (it fires when Paula has taken the sample: audio_int sets the',
                         'loop part), CH_TRIG := 0; then always: DMA on, AUD_VOL := CH_VOL * volume / 128,',
                         'AUD_PER := CH_PER']),
    0x85E: ('audio_int', ['level 4 interrupt']),
    0x86C: ('audio_int_work', ['the Paula channel whose audio interrupt fired gets the loop part (CH_LOOP, CH_LOOPLEN)',
                               'of the channel in its CH_IRQ_SRC as its next sample; its interrupt off again']),
    0x95A: ('mods_off', ['instrument helper: modulators M0, M1, M3, M4 off, their values and depths 0']),
    0x98C: ('arp_on', ['instrument helper: M4 (period) = tab_arp, looping, speed 400, depth 7: the period jumps by',
                       '+0 / +4 / +1 (tab_arp * 7 / 128), 25 table entries per tick: a fast pitch shimmer']),
    0x9B0: ('env_fall_fast', ['instrument helper: M0 (volume) = one-shot falling envelope tab_fall, speed 200']),
    0x9D0: ('env_fall_slow', ['instrument helper: M0 (volume) = one-shot falling envelope tab_fall, speed 40']),
    0x9F0: ('env_curve', ['instrument helper: M0 (volume) = one-shot envelope tab_curve, speed 150 (no instrument',
                          'of these songs uses it)']),
}
CTX_MOD = (0x750, 0x7C6)       # A0 = a modulator
CTX_AUD = (0x7C6, 0x85E)       # A2 = Paula registers

DOC = r'''; =====================================================================================================================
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
'''

EQUATES = ['MOD_ON\tequ\t$00\t\t; byte: the modulator runs', 'MOD_ONCE\tequ\t$01\t\t; byte: one-shot (stops at the end of the table)',
           'MOD_PHASE\tequ\t$02\t\t; word: position in the table, 1/16 entries', 'MOD_TABLE\tequ\t$04\t\t; long: the table (256 signed bytes)',
           'MOD_SPEED\tequ\t$08\t\t; word: phase step per tick', 'MOD_DEPTH\tequ\t$0A\t\t; word: value = table * depth / 128',
           'MOD_BASE\tequ\t$0C\t\t; word: base, written by the previous modulator of the chain',
           'MOD_VALUE\tequ\t$0E\t\t; word: the current value', 'MOD_TARGET\tequ\t$10\t\t; long: where base + value goes',
           'MOD_SIZE\tequ\t$14', '',
           'M0\tequ\t$00\t\t; volume envelope -> CH_VOL', 'M1\tequ\t$14\t\t; vibrato -> CH_PER', 'M2\tequ\t$28\t\t; -> CH_M2_OUT (unused)',
           'M3\tequ\t$3C\t\t; volume level (base) -> M0 base', 'M4\tequ\t$50\t\t; note period (base), arpeggio -> M1 base', '',
           'CH_VOL\tequ\t$64\t\t; word: volume 0..64 (M0)', 'CH_PER\tequ\t$66\t\t; word: Paula period (M1)',
           'CH_SAMPLE\tequ\t$68\t\t; long: the sample, played once', 'CH_SAMPLE_OLD\tequ\t$6C\t\t; long: the last one (a new sample is started)',
           'CH_LEN\tequ\t$70\t\t; word: its length in words', 'CH_LOOP\tequ\t$72\t\t; long: then repeated: loop start',
           'CH_LOOPLEN\tequ\t$76\t\t; word: loop length in words', 'CH_TRIG\tequ\t$78\t\t; byte: 0 playing, 1 stop for a tick, $80 start the sample',
           'CH_TIE\tequ\t$79\t\t; byte: instrument: start without the tick of silence', 'CH_TIE_OLD\tequ\t$7A\t\t; byte: CH_TIE of the last instrument',
           'CH_PAULA\tequ\t$7C\t\t; long: $DFF000 + 16 * Paula channel (registers at AUD_xx)', 'CH_HW\tequ\t$80\t\t; byte: the Paula channel',
           'CH_M2_OUT\tequ\t$82\t\t; word: target of M2 (not used)', 'CH_SEQ\tequ\t$84\t\t; byte: a note sequence runs',
           'CH_SEQ_TRIG\tequ\t$85\t\t; byte: every step starts the note', 'CH_SEQ_START\tequ\t$86\t\t; long: the sequence',
           'CH_SEQ_MUL\tequ\t$8A\t\t; word: period = factor * CH_SEQ_MUL / 428', 'CH_SEQ_POS\tequ\t$8C\t\t; long: the next pair',
           'CH_SEQ_WAIT\tequ\t$90\t\t; word: ticks to the next pair', 'CH_LIST\tequ\t$92\t\t; long: start of the pattern list',
           'CH_LIST_POS\tequ\t$96\t\t; long: next entry of the list', 'CH_PAT_POS\tequ\t$9A\t\t; long: next command of the pattern',
           'CH_WAIT\tequ\t$9E\t\t; word: ticks to the next command', 'CH_IRQ_SRC\tequ\t$A0\t\t; long: the channel whose loop part this Paula channel takes',
           'CH_SIZE\tequ\t$A4', '',
           'AUD_LC\tequ\t$A0\t\t; Paula registers relative to $DFF000 + 16 * channel', 'AUD_LEN\tequ\t$A4', 'AUD_PER\tequ\t$A6', 'AUD_VOL\tequ\t$A8', '',
           'INTREQR\tequ\t$DFF01E', 'DMACON\tequ\t$DFF096', 'INTENA\tequ\t$DFF09A', 'INTREQ\tequ\t$DFF09C', 'CIAAPRA\tequ\t$BFE001',
           'AUD0LC\tequ\t$DFF0A0', 'AUD0LEN\tequ\t$DFF0A4', 'AUD1LC\tequ\t$DFF0B0', 'AUD1LEN\tequ\t$DFF0B4',
           'AUD2LC\tequ\t$DFF0C0', 'AUD2LEN\tequ\t$DFF0C4', 'AUD3LC\tequ\t$DFF0D0', 'AUD3LEN\tequ\t$DFF0D4',
           'VEC_LEVEL3\tequ\t$6C\t\t; vertical blank', 'VEC_LEVEL4\tequ\t$70\t\t; audio']

MACROS = ['p_end\tmacro\t\t\t; end of the pattern: the next one of the list', '\tdc.w\t0', '\tendm',
          'p_seq\tmacro\t\t\t; note sequence \\1, factor \\2 (the note started once)', '\tdc.w\t1', '\tdc.l\t\\1', '\tdc.w\t\\2', '\tendm',
          'p_seq_trig\tmacro\t\t; note sequence \\1, factor \\2, every step starts the note', '\tdc.w\t2', '\tdc.l\t\\1', '\tdc.w\t\\2', '\tendm',
          'p_route\tmacro\t\t\t; channel \\1 plays on Paula channel \\2', '\tdc.w\t3', '\tdc.b\t\\1,\\2', '\tendm',
          'p_instr\tmacro\t\t\t; instrument routine \\1', '\tdc.w\t4', '\tdc.l\t\\1', '\tendm',
          'p_wait\tmacro\t\t\t; wait \\1 ticks', '\tdc.w\t5,\\1', '\tendm',
          'p_note\tmacro\t\t\t; a note: Paula period \\1 (>= $80)', '\tdc.w\t\\1', '\tendm']

NOTES = ['C-', 'C#', 'D-', 'D#', 'E-', 'F-', 'F#', 'G-', 'G#', 'A-', 'A#', 'B-']
PERIODS = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453]   # ProTracker octave 1


def note_name(p):
    best = None
    for octv, mul in ((0, 2), (1, 1), (2, 0.5), (3, 0.25)):
        for i, q in enumerate(PERIODS):
            v = q * mul
            if best is None or abs(v - p) < best[0]:
                best = (abs(v - p), f'{NOTES[i]}{octv}')
    return best[1] + ('' if best[0] <= 2 else f' (~{p})')


def code_operands(d, start, end):
    """offsets of the absolute long operands of the code from start to end that point into the file"""
    mc = m.Machine(m.CPUType.M68000, 1024)
    mc.mem.w_block(BASE, d)
    out, pc = set(), BASE + start
    while pc < BASE + end:
        n, t = mc.cpu.disassemble(pc)
        for v in re.findall(r'\$([0-9a-f]{5,6})\b', t):
            a = int(v, 16)
            if BASE <= a < BASE + len(d):
                for i in range(2, n - 3, 2):
                    if struct.unpack('>I', d[pc - BASE + i:pc - BASE + i + 4])[0] == a:
                        out.add(pc - BASE + i)
        pc += n
    return out


def extra_pointers(d, reloc):
    """pointers the player never reads, so the relocation table lacks them: in the two unreferenced patterns, and
    absolute operands of instrument code that never runs (env_curve, the unused instrument at $ADA)"""
    return (pattern_pointers(d) | code_operands(d, HELPERS, PATTERNS)) - reloc


class Gen:
    def __init__(self, d, reloc):
        self.d, self.reloc = d, reloc | extra_pointers(d, reloc)
        self.W = lambda o: struct.unpack('>H', d[o:o + 2])[0]
        self.L = lambda o: struct.unpack('>I', d[o:o + 4])[0]
        self.instr, self.seqs, self.pats = set(), set(), set()
        self.labels = {}   # offset -> label (lines start there)
        self.find_song()

    def find_song(self):
        """patterns (from the lists, and the unreferenced ones between them), instruments, note sequences"""
        o = PATTERNS
        while o < LISTS:
            self.pats.add(o)
            o = self.pattern_end(o)
        self.pattern_end(PAT_END)
        self.pats.add(PAT_END)

    def pattern_end(self, o):
        while True:
            c = self.W(o)
            if c == 0:
                return o + 2
            if c in (1, 2):
                self.seqs.add(self.L(o + 2) - BASE)
                o += 8
            elif c == 3:
                o += 4
            elif c == 4:
                self.instr.add(self.L(o + 2) - BASE)
                o += 6
            elif c == 5:
                o += 4
            else:
                o += 2

    # ---------------------------------------------------------------- names
    def name(self, off):
        if off in VARS:
            return VARS[off]
        if CH0 <= off < CH0 + 4 * CH_SIZE:
            k, f = divmod(off - CH0, CH_SIZE)
            return f'ch{k}+{self.field(f)}' if f else f'ch{k}'
        return self.labels.get(off, f'music+${off:X}')

    def field(self, f):
        if f in CHF:
            return CHF[f]
        k, g = divmod(f, 0x14)
        if f < 0x64 and g in MOD:
            return f'M{k}+{MOD[g]}' if k else MOD[g]
        return f'${f:X}'

    def rel(self, v):
        return self.name(v - BASE)

    def listed(self):
        return {self.L(o) - BASE for o in range(LISTS, SAMPLES, 4) if self.L(o)}

    def make_labels(self):
        L = self.labels
        for off, (n, _) in ROUTINES.items():
            L[off] = n
        L.update({SILENCE: 'silence', PAT_END: 'pattern_end'})
        L.update(VARS)
        for o in sorted(self.instr):
            L.setdefault(o, f'instr_{o:03X}')
        for o in self.seqs:
            L.setdefault(o, f'seq_{o:03X}')
        listed = self.listed()
        for o in self.pats:
            L.setdefault(o, f'pat_{o:04X}' if o in listed else f'pat_{o:04X}_unused')
        for k, a in enumerate((0x1760, 0x17E4, 0x1878, 0x1934)):
            L[a] = f'list_a_ch{k}'
        for k, a in enumerate((0x176C, 0x17F0, 0x1888, 0x1940)):
            L[a] = f'list_b_ch{k}'
        for o, n in TABLE_NAMES.items():
            L[o] = n
        for v in (self.L(i) - BASE for i in self.reloc):   # samples and loops
            if SAMPLES <= v < TABLES:
                L.setdefault(v, f'smp_{v:05X}')
        for o in self.branch_targets():
            L.setdefault(o, f'L{o:04X}')
        self.unused = set()
        prev = None
        for off, n, t in self.code(HELPERS, PATTERNS, raw=True):
            if prev == 'rts' and off not in L:
                L[off] = f'instr_{off:03X}_unused'
                self.unused.add(off)
            prev = t.split()[0]
        for v in (self.L(i) - BASE for i in self.reloc):
            if v not in L and not (CH0 <= v < CH0 + 4 * CH_SIZE) and v not in VARS:
                L[v] = f'L{v:04X}'

    def branch_targets(self):
        out = set()
        for a, b in ((0, 0x18), (CODE, PAT_END), (HELPERS, PATTERNS)):
            for off, n, t in self.code(a, b, raw=True):
                op, _, args = t.partition(' ')
                if op in ('bra', 'bsr') or op.startswith('db') or \
                        re.fullmatch(r'b(eq|ne|lt|le|gt|ge|mi|pl|cc|cs|hi|ls|vc|vs)', op):
                    out.add(int(args.split(',')[-1].strip().lstrip('$'), 16) - BASE)
        return out

    # ---------------------------------------------------------------- code
    def code(self, start, end, raw=False):
        mc = m.Machine(m.CPUType.M68000, 1024)
        mc.mem.w_block(BASE, self.d)
        out, pc = [], BASE + start
        while pc < BASE + end:
            n, t = mc.cpu.disassemble(pc)
            out.append((pc - BASE, n, t if raw else self.code_line(pc - BASE, n, t)))
            pc += n
        return out

    def code_line(self, off, n, t):
        op, _, args = t.partition(' ')
        args = args.strip().replace(', ', ',')
        if op in ('bra', 'bsr') or re.fullmatch(r'b(eq|ne|lt|le|gt|ge|mi|pl|cc|cs|hi|ls|vc|vs)', op):
            op += '.s' if n == 2 else '.w'   # keep the displacement size of the original
            args = self.rel(int(args.lstrip('$'), 16))
        elif op.startswith('db'):
            reg, tgt = args.split(',')
            args = f'{reg},{self.rel(int(tgt.lstrip("$"), 16))}'
        else:
            for i in range(2, n - 3, 2):   # absolute operands of the relocation table
                if off + i in self.reloc:
                    v = self.L(off + i)
                    args = re.sub(rf'\${v:x}\b', self.rel(v), args)
            for a, nm in HW.items():
                args = re.sub(rf'\${a:x}\.l\b', f'{nm}.l', args)
            args = re.sub(r'\((A\d),(D\d\.[wl])\)', r'(0,\1,\2)', args)
            args = re.sub(r'\((-?\$[0-9a-f]+),(A[02])\)',
                          lambda mm: f'({self.disp(off, mm.group(1), mm.group(2))},{mm.group(2)})', args)
            args = self.decimal(op, args)
        return f'\t{op}\t{args}' if args else f'\t{op}'

    AMOUNTS = ('MOD_SPEED', 'MOD_DEPTH', 'MOD_BASE', 'CH_LEN', 'CH_LOOPLEN', 'CH_VOL', 'CH_PER', 'CH_SEQ_MUL',
               'CH_WAIT')

    def decimal(self, op, args):
        """amounts in decimal: an immediate stored into an amount field, the divisors and factors of the arithmetic;
        bit masks, flags and addresses stay hex"""
        m_ = re.fullmatch(r'#\$([0-9a-f]+),\((\S+),A0\)', args)
        if op.startswith('move') and m_ and m_.group(2).split('+')[-1] in self.AMOUNTS:
            return f'#{int(m_.group(1), 16)},({m_.group(2)},A0)'
        if op.startswith(('divu', 'divs', 'mulu', 'muls')):
            return re.sub(r'#\$([0-9a-f]+)', lambda mm: f'#{int(mm.group(1), 16)}', args)
        return args

    def disp(self, off, s, reg):
        if s.startswith('-'):
            return s
        v = int(s.lstrip('$'), 16)
        if reg == 'A2' and CTX_AUD[0] <= off < CTX_AUD[1]:
            return AUD.get(v, s)
        if reg == 'A0' and CTX_MOD[0] <= off < CTX_MOD[1]:
            return MOD.get(v, s)
        f = self.field(v)
        return s if f.startswith('$') else f

    # ---------------------------------------------------------------- data
    def words(self, start, end, per=8):
        out, i, buf, bstart = [], start, [], start

        def flush():
            if buf:
                out.append((bstart, 2 * len(buf), '\tdc.w\t' + ','.join(f'${w:04X}' for w in buf)))
                buf.clear()
        while i < end:
            if i in self.reloc:
                flush()
                out.append((i, 4, f'\tdc.l\t{self.rel(self.L(i))}'))
                i += 4
                continue
            if i in self.labels and i != start:
                flush()
            if not buf:
                bstart = i
            buf.append(self.W(i))
            i += 2
            if len(buf) == per:
                flush()
        flush()
        return out

    def channel(self, k):
        """channel k field by field (the initial contents are left over from the original; set at run time)"""
        mod_fields = [(0x0, 1, 'MOD_ON'), (0x1, 1, 'MOD_ONCE'), (0x2, 2, 'MOD_PHASE'), (0x4, 4, 'MOD_TABLE'),
                      (0x8, 2, 'MOD_SPEED'), (0xA, 2, 'MOD_DEPTH'), (0xC, 2, 'MOD_BASE'), (0xE, 2, 'MOD_VALUE'),
                      (0x10, 4, 'MOD_TARGET')]
        mod_doc = ['volume envelope -> CH_VOL', 'vibrato -> CH_PER', '-> CH_M2_OUT (unused)',
                   'volume level (base) -> M0 base', 'note period (base), pitch shimmer -> M1 base']
        fields = [(0x14 * i + f, n, (f'M{i}+{nm}' if i else nm), mod_doc[i] if f == 0 else None)
                  for i in range(5) for f, n, nm in mod_fields]
        sizes = {'CH_VOL': 2, 'CH_PER': 2, 'CH_SAMPLE': 4, 'CH_SAMPLE_OLD': 4, 'CH_LEN': 2, 'CH_LOOP': 4,
                 'CH_LOOPLEN': 2, 'CH_TRIG': 1, 'CH_TIE': 1, 'CH_TIE_OLD': 1, 'CH_PAULA': 4, 'CH_HW': 1,
                 'CH_M2_OUT': 2, 'CH_SEQ': 1, 'CH_SEQ_TRIG': 1, 'CH_SEQ_START': 4, 'CH_SEQ_MUL': 2, 'CH_SEQ_POS': 4,
                 'CH_SEQ_WAIT': 2, 'CH_LIST': 4, 'CH_LIST_POS': 4, 'CH_PAT_POS': 4, 'CH_WAIT': 2, 'CH_IRQ_SRC': 4}
        fields += [(f, sizes[nm], nm, None) for f, nm in sorted(CHF.items())]
        fields += [(0x7B, 1, '(unused)', None), (0x81, 1, '(unused)', None)]
        fields.sort()
        base, out, pos = CH0 + k * CH_SIZE, [], 0
        for f, n, nm, head in fields:
            assert f == pos, (k, hex(f), hex(pos))
            o = base + f
            for r in self.reloc:   # a pointer of the table must be a whole long field
                assert not (o <= r < o + n and (r != o or n != 4)), (hex(r), nm)
            if head:
                out.append((None, f'; M{f // 0x14}: {head}'))
            if f == 0x64:
                out.append((None, '; M: the channel fields'))
            if o in self.reloc:
                val = self.rel(self.L(o))
            else:
                val = '$' + self.d[o:o + n].hex().upper()
            out.append((o, n, f'\tdc.{"bwl"[n // 2]}\t{val:<22}; {nm}'))
            pos = f + n
        assert pos == CH_SIZE
        return out

    def pattern(self, o):
        out = []
        while True:
            c = self.W(o)
            if c == 0:
                out.append((o, 2, '\tp_end'))
                return out, o + 2
            if c in (1, 2):
                out.append((o, 8, f'\t{"p_seq" if c == 1 else "p_seq_trig"}\t{self.rel(self.L(o + 2))},{self.W(o + 6)}'))
                o += 8
            elif c == 3:
                out.append((o, 4, f'\tp_route\t{self.d[o + 2]},{self.d[o + 3]}'))
                o += 4
            elif c == 4:
                out.append((o, 6, f'\tp_instr\t{self.rel(self.L(o + 2))}'))
                o += 6
            elif c == 5:
                out.append((o, 4, f'\tp_wait\t{self.W(o + 2)}'))
                o += 4
            else:
                out.append((o, 2, f'\tp_note\t{c:<8}; {note_name(c)}'))
                o += 2

    def sequence(self, o):
        out = []
        while True:
            f = self.W(o)
            if f == 0:
                out.append((o, 2, '\tdc.w\t0\t\t\t; start again'))
                return out, o + 2
            out.append((o, 4, f'\tdc.w\t{f},{self.W(o + 2)}\t\t; factor, ticks'))
            o += 4

    def samples(self):
        cuts = sorted({o for o in self.labels if SAMPLES <= o < END} | {SAMPLES})
        return [(a, b - a, f'\tincbin\t"amiga/data/Sound/Music",${a:X},${b - a:X}')
                for a, b in zip(cuts, cuts[1:] + [END])]

    # ---------------------------------------------------------------- instruments
    def instr_docs(self):
        """comment lines per instrument: run it in the 68000 emulator on a channel as chan_init left it (after init_a),
        note the fields it writes and their values; from the patterns: songs, channels, uses, notes"""
        R, ret = m.Register, 0x1FF00
        mc = m.Machine(m.CPUType.M68000, 16384)
        mem, cpu = mc.mem, mc.cpu
        mem.w_block(BASE, self.d)
        mem.w16(ret, 0x60FE)

        def run(addr, a0=None):
            mem.w32(0x1EFFC, ret)
            cpu.w_reg(R.A7, 0x1EFFC)
            if a0 is not None:
                cpu.w_reg(R.A0, a0)
            cpu.w_pc(addr)
            while cpu.r_pc() != ret:
                cpu.execute(1000)
        run(BASE + 4)   # init_a: chan_init
        ch = BASE + CH0
        fresh = bytes(mem.r_block(ch, CH_SIZE))
        use = self.instr_use()
        docs = {}
        for ins in sorted(self.instr):
            mem.w_block(ch, fresh)
            wr = set()

            def tr(mode, width, addr, val):
                if mode == 'W' and ch <= addr < ch + CH_SIZE:
                    wr.add(addr - ch)
            mem.set_trace_func(tr)
            mem.set_trace_mode(True)
            run(BASE + ins, ch)
            mem.set_trace_mode(False)
            c = bytes(mem.r_block(ch, CH_SIZE))
            docs[ins] = self.instr_text(ins, c, wr, use.get(ins))
        return docs

    def instr_use(self):
        """per instrument: songs and channels, how often it is set, the notes it plays (from the pattern lists)"""
        use = {}
        for song, starts in (('A', (0x1760, 0x17E4, 0x1878, 0x1934)), ('B', (0x176C, 0x17F0, 0x1888, 0x1940))):
            for chn, o in enumerate(starts):
                cur = None
                while True:
                    p = self.L(o) - BASE
                    o += 4
                    if p in (PAT_END, -BASE):
                        break
                    q = p
                    while True:
                        c = self.W(q)
                        if c == 0:
                            break
                        if c == 4:
                            cur = self.L(q + 2) - BASE
                            u = use.setdefault(cur, {'songs': set(), 'n': 0, 'notes': set(), 'seq': False})
                            u['songs'].add(f'{song}{chn}')
                            u['n'] += 1
                        elif c in (1, 2) and cur is not None:
                            use[cur]['seq'] = True
                        elif c & 0xFF80 and cur is not None:
                            use[cur]['notes'].add(c)
                        q += {1: 8, 2: 8, 3: 4, 4: 6, 5: 4}.get(c, 2)
        return use

    def instr_text(self, ins, c, wr, u):
        w = lambda f: struct.unpack('>h', c[f:f + 2])[0]
        lng = lambda f: struct.unpack('>I', c[f:f + 4])[0] - BASE
        out = []
        if 0x68 in wr:
            smp, ln, lp, lpl = lng(0x68), w(0x70), lng(0x72), w(0x76)
            if smp == SILENCE:
                out.append('rest: the silent sample')
            else:
                t = f'sample {self.labels.get(smp, hex(smp))} ({2 * ln} bytes)'
                t += ', then silence (one-shot)' if lp == SILENCE else                     f', then loops {self.labels.get(lp, hex(lp))} ({2 * lpl} bytes)'
                out.append(t + (', tied (no tick of silence before it)' if c[0x79] else ''))
        else:
            out.append('modifier: keeps the current sample' + ('' if 0x0 in wr and 0x50 in wr else ''))
        if 0x48 in wr:
            out.append(f'volume level {w(0x48)} (M3 base)')
        mods = []
        for k in range(5):
            f = 0x14 * k
            if c[f]:
                tab = TABLE_NAMES.get(lng(f + 4) + 0, f'${lng(f + 4):X}')
                sp, dp = w(f + 8), w(f + 0xA)
                if k == 0:
                    t0 = struct.unpack('b', self.d[lng(f + 4):lng(f + 4) + 1])[0]
                    t1 = struct.unpack('b', self.d[lng(f + 4) + 255:lng(f + 4) + 256])[0]
                    v = w(0x48)
                    vol = lambda t: v + int(t * dp / 128)
                    mods.append(f'envelope {tab} ({"one-shot" if c[f + 1] else "looping"}, {-(-4096 // sp)} ticks): '
                                f'volume {vol(t0)} -> {vol(t1)}')
                elif k == 4 and tab == 'tab_arp':
                    mods.append('pitch shimmer (arp_on)')
                else:
                    mods.append(f'M{k} {tab} speed {sp} depth {dp}')
        if mods:
            out.append(', '.join(mods))
        elif 0x0 in wr:
            out.append('no envelope')
        if 0x0 not in wr and 0x68 in wr:
            out.append('the other modulators stay as the last instrument left them (no mods_off)')
        if u:
            notes = sorted(u['notes'])
            t = f'used {u["n"]}x in {", ".join(sorted(u["songs"]))} (song + channel)'
            if notes:
                t += '; notes ' + (f'{notes[0]}..{notes[-1]}' if len(notes) > 2 else ', '.join(map(str, notes)))
            if u['seq']:
                t += '; also with the note sequence'
            out.append(t)
        else:
            out.append('used only in an unreferenced pattern')
        return out

    # ---------------------------------------------------------------- the source
    def lines(self):
        S = [(None, '; the entries')]
        S += self.code(0, 0x18)
        S.append((None, '; variables'))
        S += self.words(0x18, CH0, 4)
        for k in range(4):
            S.append((None, f'; channel {k} (CH_SIZE bytes: 5 modulators, then the CH_ fields). The values are set at run time;\n'
                            f'; these are left over in the original file (pointers among them stay numbers: the player sets\n'
                            f'; them before it reads them, e.g. MOD_TABLE $0003B4F4 = tab_rise at $20000)'))
            S.append((CH0 + k * CH_SIZE, 0, f'ch{k}:'))
            S += self.channel(k)
        S += self.words(CH0 + 4 * CH_SIZE, SILENCE)
        S.append((None, '; the silent sample (16 words): the loop part of one-shot instruments'))
        S += self.words(SILENCE, CODE)
        S.append((None, '; ' + '-' * 100 + ' the player'))
        S += self.code(CODE, PAT_END)
        S.append((None, '; the end of a song part: wait 65535 ticks (about 22 minutes)'))
        S += self.pattern(PAT_END)[0]
        S.append((None, '; a note sequence'))
        S += self.sequence(SEQ)[0]
        S.append((None, '; ' + '-' * 79 + ' helpers and instruments (A0 = the channel)'))
        S += self.code(HELPERS, PATTERNS)
        S.append((None, '; ' + '-' * 102 + ' patterns'))
        o = PATTERNS
        while o < LISTS:
            p, o = self.pattern(o)
            S += p
        S.append((None, '; ' + '-' * 68 + ' the pattern lists (song B begins inside song A\'s)'))
        S += self.words(LISTS, SAMPLES)
        S.append((None, '; ' + '-' * 64 + ' the samples (8 bit signed, read by Paula), then the tables'))
        S += self.samples()
        return S

    def source(self):
        self.make_labels()
        idoc = self.instr_docs()
        out = [DOC, '\tifnd\tMUSIC', 'MUSIC\tequ\t$20000', '\tendif', '']
        out += EQUATES + [''] + MACROS + ['', '\torg\tMUSIC', 'music:']
        for item in self.lines():
            if item[0] is None:
                out.append(('' if item[1].startswith('; M') else '\n') + item[1].replace('; M: ', '; '))
                continue
            off, n, t = item
            if n == 0:
                out.append(t)
                continue
            if off in ROUTINES:
                out.append('')
                out += [f'; {c}' for c in ROUTINES[off][1]]
            if off in idoc:
                out.append('')
                out += [f'; {c}' for c in idoc[off]]
            if off in self.unused:
                out.append('')
                out.append('; not called by any pattern (an unused instrument: fade-in, volume level 54)')
            if off == TABLES:
                out.append('\n; modulator tables (256 signed bytes each, read by the CPU)')
            if off in TABLE_DOC:
                out.append(f'; {TABLE_DOC[off]}')
            if off in self.labels and not CH0 <= off < CH0 + 4 * CH_SIZE:
                out.append(f'{self.labels[off]}:')
            if t.startswith(('\tdc.w', '\tincbin', '\tp_')) or CH0 <= off < CH0 + 4 * CH_SIZE:
                out.append(t)
            else:
                out.append(f'{t:<56}; ${off:04X}')
        return '\n'.join(out) + '\n'


def assemble(src_path, music):
    with tempfile.TemporaryDirectory() as t:
        out = f'{t}/player.bin'
        r = subprocess.run([VASM, '-quiet', '-m68000', '-no-opt', '-Fbin', f'-DMUSIC=${music:X}', '-o', out, src_path],
                           cwd=ROOT, capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr or r.stdout)
        return open(out, 'rb').read()


def pattern_pointers(d):
    """offsets of the pointers in all patterns (also the two unreferenced ones the player never reads, so they are not
    in the relocation table)"""
    W = lambda o: struct.unpack('>H', d[o:o + 2])[0]
    out, o = set(), PATTERNS
    for start in (PAT_END, PATTERNS):
        o = start
        while o < (PAT_END + 12 if start == PAT_END else LISTS):
            c = W(o)
            if c in (1, 2, 4):
                out.add(o + 2)
            o += {0: 2, 1: 8, 2: 8, 3: 4, 4: 6, 5: 4}.get(c, 2)
    return out


def check(src_path, d, reloc):
    extra = extra_pointers(d, reloc)
    print(f'{len(extra)} pointers outside the relocation table (never read by the player): '
          + ', '.join(f'${x:X}' for x in sorted(extra)))
    for music in (BASE, 0x24000):
        got = assemble(src_path, music)
        want = bytearray(d)
        for i in reloc | extra:
            want[i:i + 4] = struct.pack('>I', struct.unpack('>I', want[i:i + 4])[0] - BASE + music)
        if got != bytes(want):
            k = next((i for i, (x, y) in enumerate(zip(got, want)) if x != y), min(len(got), len(want)))
            sys.exit(f'at ${music:X}: different from offset ${k:X} (lengths {len(got)} / {len(want)}): '
                     f'{got[k:k + 8].hex()} / {bytes(want[k:k + 8]).hex()}')
        print(f'assembled at ${music:X}: {len(got)} bytes, identical to the '
              + ('original' if music == BASE else 'relocated original'))


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--music', default=f'{ROOT}/amiga/data/Sound/Music')
    a.add_argument('--table', default=f'{ROOT}/build/work/amiga/music_reloc.bin')
    a.add_argument('--out', required=True)
    o = a.parse_args()
    d = open(o.music, 'rb').read()
    t = open(o.table, 'rb').read()
    reloc = {struct.unpack('>I', t[4 + 4 * i:8 + 4 * i])[0] for i in range(struct.unpack('>I', t[:4])[0])}
    os.makedirs(os.path.dirname(o.out), exist_ok=True)
    open(o.out, 'w').write(Gen(d, reloc).source())
    check(o.out, d, reloc)


if __name__ == '__main__':
    main()
