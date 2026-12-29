#!/usr/bin/env python3
"""The halls (dsp/room.dsp, on the room of Faust VibeReverb) against those of VibeStrings: reverberation time, energy, balance.

    compare_room.py ROOM_ORIGINAL ROOM_PORT [--write]

--write: puts in dsp/room.dsp the gains that give each hall and each array of microphones the energy that it has in VibeStrings around 500 Hz.
"""
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent.parent
RATE = 48000
HALLS = ("small room", "chamber hall", "concert hall", "church")
ARRAYS = ("A/B", "X/Y", "ORTF", "NOS", "Blumlein", "Decca tree", "mid-side")


def response(tool, hall, array, folder):
    path = Path(folder) / f"{Path(tool).name}{hall}{array}.f64"
    subprocess.run([tool, str(hall + 1), str(array), path], check=True)
    return np.fromfile(path).reshape(-1, 2)


def measure(y):
    """T60 (s), and energy (dB) of both outputs together in the octaves of 125 Hz to 4 kHz."""
    e = np.cumsum((y**2).sum(axis=1)[::-1])[::-1]
    d = 10 * np.log10(e / e[0] + 1e-30)
    t60 = 2 * (np.argmax(d < -35) - np.argmax(d < -5)) / RATE
    p, f = (np.abs(np.fft.rfft(y, axis=0)) ** 2).sum(axis=1), np.fft.rfftfreq(len(y), 1 / RATE)
    return t60, np.array([10 * np.log10(p[(f > c / 2**0.5) & (f < c * 2**0.5)].mean()) for c in (125, 250, 500, 1000, 2000, 4000)])


def main():
    tools = sys.argv[1:3]
    write = "--write" in sys.argv
    gains, far = np.ones((4, 7)), 0.0
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(4) as pool:
        measured = list(pool.map(lambda k: measure(response(tools[k % 2], k // 14, k % 14 // 2, folder)), range(56)))
        for hall in range(4):
            for array in range(7):
                (t0, e0), (t1, e1) = measured[14 * hall + 2 * array : 14 * hall + 2 * array + 2]
                gains[hall, array] = 10 ** ((e0[2] - e1[2]) / 20)
                far = max(far, abs(np.log(t1 / t0)) * 5, abs(e1[2] - e0[2]))
                print(f"{HALLS[hall]:13s} {ARRAYS[array]:10s} T60 {t0:.2f} s, port {t1:.2f}   energy, port - original, 125 Hz to 4 kHz: " + " ".join(f"{x:+5.1f}" for x in e1 - e0) + " dB")
    if write:
        path = HERE / "dsp/room.dsp"
        text = path.read_text()
        now = np.array([float(x) for x in re.search(r"gains = \(([^)]*)\);", text)[1].split(",")]).reshape(4, 7)
        rows = ",\n".join("    " + ", ".join(f"{x:.4f}" for x in row) for row in now * gains)
        path.write_text(re.sub(r"gains = \([^)]*\);", f"gains = (\n{rows});", text))
    elif far > 1:
        sys.exit("a hall is not that of VibeStrings: more than 20 % of its reverberation time, or 1 dB around 500 Hz")


main()
