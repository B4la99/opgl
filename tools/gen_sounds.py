#!/usr/bin/env python3
"""Platzhalter-Sounds (WAV, 22,05 kHz mono 16 Bit) fuer assets/base/sounds. Nur Standardbibliothek.
Aufruf: python3 -I tools/gen_sounds.py   (music.ogg entsteht zusaetzlich, wenn ffmpeg installiert ist)"""
import math, os, random, shutil, struct, subprocess, wave

RATE = 22050
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "base", "sounds")
os.makedirs(OUT, exist_ok=True)
random.seed(7)

def write(name, samples):
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 30000)) for s in samples))

def env(n, i, a=0.01, d=1.0):
    t = i / n
    return min(t / a, 1.0) * math.exp(-t * d * 6)

def noise_burst(sec, decay, tone=0.0, f0=0):
    n = int(RATE * sec); out = []; lp = 0.0
    for i in range(n):
        lp += (random.uniform(-1, 1) - lp) * 0.35
        s = lp + (math.sin(2 * math.pi * (f0 * (1 - i / n) + 40) * i / RATE) * tone if tone else 0)
        out.append(s * env(n, i, 0.005, decay))
    return out

def sweep(sec, f1, f2, decay=0.6):
    n = int(RATE * sec); out = []; ph = 0.0
    for i in range(n):
        f = f1 + (f2 - f1) * i / n
        ph += 2 * math.pi * f / RATE
        out.append(math.sin(ph) * env(n, i, 0.02, decay))
    return out

write("shot", noise_burst(0.25, 0.9, 0.6, 400))
write("hit", noise_burst(0.12, 1.2, 0.8, 200))
write("jump", sweep(0.2, 300, 700))
write("step", noise_burst(0.07, 1.5))
write("coin", [a + b for a, b in zip(sweep(0.25, 880, 880, 0.5), sweep(0.25, 1320, 1320, 0.7))])

# Musik: kleine Akkordfolge, 8 Sekunden, schleifenfaehig
notes = [(220.0, 277.2, 329.6), (174.6, 220.0, 261.6), (196.0, 246.9, 293.7), (164.8, 207.7, 246.9)]
n = int(RATE * 2); music = []
for chord in notes:
    for i in range(n):
        t = i / RATE
        a = min(i / 2000, 1.0) * min((n - i) / 2000, 1.0)
        music.append(sum(math.sin(2 * math.pi * f * t) + 0.3 * math.sin(4 * math.pi * f * t) for f in chord) / 4.5 * a * 0.6)
write("music_loop", music)
if shutil.which("ffmpeg"):
    src = os.path.join(OUT, "music_loop.wav")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", src, "-c:a", "libvorbis", "-q:a", "3", os.path.join(OUT, "music.ogg")], check=True)
    os.remove(src)
print("Sounds geschrieben nach", os.path.normpath(OUT))
