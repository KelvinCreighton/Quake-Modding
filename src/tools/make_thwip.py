#!/usr/bin/env python3
"""Makes the swing grapple's "thwip" sound: python3 make_thwip.py OUT.wav"""
import math, random, struct, sys, wave

RATE = 22050
random.seed(1)
out, low, band = [], 0.0, 0.0
n = int(RATE * 0.22)
for i in range(n):
    t = i / RATE
    # hiss through a band filter that sweeps up, with a sharp start
    f = 2 * math.sin(math.pi * min(900 + 22000 * t, 5000) / RATE)
    noise = random.uniform(-1, 1)
    low += f * band
    band += f * (noise - low - 0.35 * band)
    loud = min(t / 0.004, 1) * math.exp(-t * 17)
    out.append((band + 0.5 * math.sin(2 * math.pi * (500 + 5000 * t) * t)) * loud)
top = max(abs(x) for x in out)
with wave.open(sys.argv[1], "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(b"".join(struct.pack("<h", int(24000 * x / top)) for x in out))
