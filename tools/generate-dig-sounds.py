#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

"""Synthesize digging and action feedback for data/sounds."""

from math import exp, sin, tau
from pathlib import Path
from random import Random
import struct
import wave

RATE = 44100
SOUNDS = Path(__file__).resolve().parents[1] / "data" / "sounds"


def write(name, samples):
    scale = 0.8 * 32767 / max(map(abs, samples))
    with wave.open(str(SOUNDS / f"{name}.wav"), "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", ""))
        wav.writeframes(b"".join(struct.pack("<h", round(s * scale)) for s in samples))


def pick():
    rng = Random(1977)
    samples = [0.0] * round(0.16 * RATE)
    for offset, strength in [(0, 1), (0.032, 0.24)]:
        low = high = 0.0
        start = round(offset * RATE)
        for i in range(start, len(samples)):
            t = (i - start) / RATE
            # A dull knock with a short, gritty scrape as the dirt breaks up.
            noise = rng.uniform(-1, 1)
            low += 0.07 * (noise - low)
            high += 0.42 * (noise - high)
            grit = (high - low) * exp(-31 * t)
            knock = sin(tau * (145 * t + 1.1 * (1 - exp(-120 * t)))) * exp(-85 * t)
            # A little steel in the attack, well below the solid-rock chink.
            knock += 0.32 * sin(tau * 1560 * t) * exp(-95 * t)
            samples[i] += strength * (1 - exp(-1800 * t)) * (knock + grit)
    write("pick", samples)


def jackhammer():
    # One stroke per four game ticks. Slightly different resonances on
    # successive strokes keep the bit from sounding like a pitched buzzer.
    rng = Random(1985)
    samples = []
    length = round(0.08 * RATE)
    for pitch, gain in [(118, 1), (126, 0.88)]:
        low = high = 0.0
        for i in range(length):
            t = i / RATE
            noise = rng.uniform(-1, 1)
            low += 0.035 * (noise - low)
            high += 0.24 * (noise - high)
            piston = (sin(tau * pitch * t) + 0.45 * sin(tau * pitch * 2.7 * t)) * exp(-70 * t)
            bit = sin(tau * pitch * 7.3 * t) * exp(-160 * t)
            air = (high - low) * (0.6 + 1.8 * exp(-48 * t))
            envelope = (1 - exp(-1200 * t)) * min(1, (length - 1 - i) / (0.014 * RATE))
            samples.append(gain * envelope * (0.62 * piston + 0.28 * bit + air))
    write("drill", samples)


def bash():
    # Wall contacts are usually 18 ticks apart, occasionally 24 (480 ms).
    # Let the scrape taper into the next stroke even on the longer swing.
    rng = Random(1979)
    samples = []
    length = round(0.52 * RATE)
    low = body = grit = pressure = 0.0
    next_grain = 0
    for i in range(length):
        u = i / (length - 1)
        speed = sin(tau * u / 2) * (1.4 - u)
        # A low rasp with finer grit that brightens mid-stroke.
        noise = rng.uniform(-1, 1)
        grit += (0.18 + 0.24 * speed) * (noise - grit)
        body += 0.09 * (grit - body)
        low += 0.028 * (body - low)
        # Uneven friction across the wall, without separate impacts.
        if i == next_grain:
            next_grain += round(rng.uniform(0.002, 0.009) * RATE)
            target = rng.uniform(0.45, 1.55)
        pressure += 0.014 * (target - pressure)
        scrape = (body - low) + 0.45 * pressure * (grit - body)
        samples.append(speed ** 0.6 * pressure * scrape)
    write("bash", samples)


def reject():
    # Two short descending notes with rounded attacks and no ringing tail.
    samples = []
    for pitch, duration in [(392, 0.065), (262, 0.09)]:
        for i in range(round(duration * RATE)):
            t = i / RATE
            phase = tau * pitch * t
            envelope = (1 - exp(-450 * t)) * (1 - t / duration) ** 2
            samples.append(envelope * (sin(phase) + 0.16 * sin(2 * phase)))
    write("reject", samples)


if __name__ == "__main__":
    pick()
    jackhammer()
    bash()
    reject()
