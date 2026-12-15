#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

"""Synthesize the three fast-forward cues in data/sounds using Python 3."""

from math import cos, exp, sin, tau
from pathlib import Path
from random import Random
import struct
import wave

RATE = 44100
SOUNDS = Path(__file__).resolve().parents[1] / "data" / "sounds"


def write(name, samples, peak):
    scale = peak * 32767 / max(map(abs, samples))
    with wave.open(str(SOUNDS / f"vcr-{name}.wav"), "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", ""))
        wav.writeframes(b"".join(struct.pack("<h", round(s * scale)) for s in samples))


def wind():
    # An integral number of revolutions, motor cycles and flutter cycles.
    # Run the filters twice so the noise also wraps cleanly.
    rng = Random(1976)
    noise = [rng.uniform(-1, 1) for _ in range(RATE * 2)]
    low = high = 0
    for _ in range(2):
        samples = []
        for i, n in enumerate(noise):
            phase = tau * i / len(noise)
            reel = 25 * phase + 0.3 * sin(3 * phase)
            motor = 386 * phase + 1.8 * sin(3 * phase) + 0.12 * sin(reel)
            whir = sin(motor) + 0.64 * sin(3 * motor) + 0.38 * sin(6 * motor)
            low += 0.07 * (n - low)
            high += 0.43 * (n - high)
            # Tape hiss and a soft, syncopated rattle from the two spools.
            rattle = (0.5 + 0.5 * cos(reel)) ** 6 + (0.5 + 0.5 * cos(31 * phase)) ** 8
            samples.append(0.35 * whir + (1.4 + 2.2 * rattle) * (high - low))
    write("wind", samples, 0.55)


def latch(t, frequency, noise):
    if t < 0:
        return 0
    ring = sin(tau * frequency * t) + 0.5 * sin(tau * 2.3 * frequency * t)
    return (1 - exp(-t * 4000)) * (ring * exp(-t * 125) + 2 * noise * exp(-t * 320))


def switch(name, start, end):
    # A two-part mechanical clack over a short rising or falling motor whine.
    rng = Random(1984)
    samples = []
    duration = 0.125
    for i in range(round(duration * RATE)):
        t = i / RATE
        u = t / duration
        phase = tau * t * (start + (end - start) * u / 2)
        motor = sin(phase) + 0.4 * sin(phase * 2)
        click = latch(t, end, rng.uniform(-1, 1))
        click += 0.7 * latch(t - 0.029, start, rng.uniform(-1, 1))
        samples.append(click + 0.4 * motor * sin(u * tau / 2) ** 2)
    write(name, samples, 0.95)


if __name__ == "__main__":
    wind()
    switch("engage", 260, 680)
    switch("release", 620, 220)
