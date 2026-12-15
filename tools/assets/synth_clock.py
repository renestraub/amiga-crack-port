#!/usr/bin/env python3
"""Writes art/clock_tick.wav: the tick-tock of the warning before a timed bonus ends (v2, René 2026-12-15): an old
grandfather clock. One 8 bit unsigned mono WAV at 19705 Hz (Paula period 180) of two blocks of BLOCK bytes: the tick
(sharp, high wood) at byte 0, the tock (hollower, lower) at byte BLOCK; each sound is followed by silence, so the
channel can be cut by frame count (cg_game.c WARN_*), then the boom (a clock strike, 0.9 s) at byte 2 * BLOCK
when the time is up. Made once with this script (fixed seed); edit the WAV by hand or
change the numbers here and run it again, then `make build`.
Usage: tools/assets/synth_clock.py"""
import pathlib
import wave
import numpy as np

SR, BLOCK, BOOM = 19705, 2800, 18000   # the boom block: 0.91 s
BOOM_DECAY = 1.5   # the boom's decay times x this (1.0 = a 0.6 s strike; 1.5 after René 2026-12-15: longer)
BOOM_PITCH = 4.0   # the boom's frequencies x this (1.0 = a low thump at 75 Hz; 2.0, then 4.0 after René 2026-12-15: higher)
OUT = pathlib.Path(__file__).resolve().parents[2] / "art/clock_tick.wav"


def voice(parts, noise_ms, noise_amp, dur_ms, rng):
    n = int(SR * dur_ms / 1000)
    t = np.arange(n) / SR
    x = np.zeros(n)
    for f, dec_ms, a in parts:   # damped sines: frequency, decay time constant, amplitude
        x += a * np.sin(2 * np.pi * f * t) * np.exp(-t / (dec_ms / 1000))
    nz = rng.standard_normal(n) * np.exp(-t / (noise_ms / 1000 / 2))   # the knock: a decaying noise burst
    x += noise_amp * np.convolve(nz, np.ones(3) / 3, "same")
    x *= np.minimum(1, t / 0.0004)   # 0.4 ms attack
    return x / abs(x).max()


def main():
    rng = np.random.default_rng(5)
    tick = voice([(2300, 9, 1.0), (1250, 22, 0.7), (480, 35, 0.5)], 3, 0.8, 90, rng)
    tock = voice([(1600, 10, 0.9), (850, 28, 0.8), (330, 45, 0.7)], 3, 0.6, 110, rng)
    # the boom: a low thump (pitch sinking a little) and a bell-like tail of inharmonic partials, decaying over 0.5 s
    t = np.arange(BOOM) / SR
    k, dk = BOOM_PITCH, BOOM_DECAY
    boom = (1.0 * np.sin(2 * np.pi * k * (75 * t - 25 * (1 - np.exp(-t / 0.08)))) * np.exp(-t / (0.22 * dk))
            + 0.7 * np.sin(2 * np.pi * k * 150 * t) * np.exp(-t / (0.28 * dk))
            + 0.4 * np.sin(2 * np.pi * k * 298 * t) * np.exp(-t / (0.18 * dk))
            + 0.25 * np.sin(2 * np.pi * k * 473 * t) * np.exp(-t / (0.12 * dk))
            + 0.5 * np.convolve(rng.standard_normal(len(t)), np.ones(5) / 5, "same") * np.exp(-t / 0.012))
    boom *= np.minimum(1, t / 0.0008) * np.minimum(1, (t[-1] - t) / 0.05)   # attack, and a fade-out to silence
    boom /= abs(boom).max()
    data = bytearray([128]) * (2 * BLOCK + BOOM)
    off = 0
    for x, size in ((tick, BLOCK), (tock, BLOCK), (boom, BOOM)):
        q = np.clip(np.round(x * 120), -127, 127).astype(int) + 128
        data[off:off + len(q)] = bytes(q.tolist())
        off += size
    with wave.open(str(OUT), "wb") as w:
        w.setnchannels(1); w.setsampwidth(1); w.setframerate(SR)
        w.writeframes(bytes(data))
    print(f"{OUT.relative_to(OUT.parents[1])}: {len(data)} bytes")


if __name__ == "__main__":
    main()
