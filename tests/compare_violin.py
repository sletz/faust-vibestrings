#!/usr/bin/env python3
"""The bowed instruments of this port next to those of faust-violin, the port of another model (Cremona): the same notes, held for
two seconds without vibrato, room or player's noise beyond the usual one, brought to the same level, then described by faustprobe.

    compare_violin.py FAUSTPROBE PLAY_PORT FAUST_VIOLIN

A description, not a test: neither is the reference of the other.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent.parent
RATE, START, HELD, LONG = 48000, 4800, 96000, 120000
# name here, name there, notes: two open strings and two stopped ones
PAIRS = (("violin", "violin", (55, 69, 74, 88)), ("viola", "viola", (48, 62, 67, 81)), ("cello", "cello", (36, 50, 55, 69)), ("contrabass", "bass", (28, 38, 45, 57)))
WHAT = "pitch:0.5..1.9,clarity:0.5..1.9,noise:0.5..1.9,centroid:0.5..1.9,sharpness:0.5..1.9,roughness:0.5..1.9,vibrato:0.5..1.9,tremolo:0.5..1.9,attack"
NAMES = ("pitch (cents)", "clarity", "noise (dB)", "centroid (Hz)", "sharpness (acum)", "roughness (asper)", "vibrato (cents)", "tremolo (dB)", "attack (s)")


def run(*command):
    done = subprocess.run([str(x) for x in command], capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(done.stderr[-2000:])
    return done.stdout


def describe(probe, x, key, folder):
    """The held note at -20 dB, on the figures of faustprobe."""
    x = x[START : START + LONG - 2 * START]
    x = 0.1 * x / np.sqrt(np.mean(x[RATE // 2 : RATE] ** 2))
    path = Path(folder) / "level.f64"
    x.tofile(path)
    through = Path(folder) / "through.dsp"
    through.write_text("process = _;\n")
    text = run(probe, "--double", "--sr", RATE, "-n", len(x), "--in", f"file:{path}", "--quiet", "--describe", WHAT, "--describe-pitch", 440 * 2 ** ((key - 69) / 12),
               "--describe-spl", 94, through)
    line = next(l for l in text.splitlines() if l.startswith("# describe"))
    return [float(w.split("=")[1]) for w in line.split()[2:]]


def here(play, name, key, folder):
    script, sound = Path(folder) / "messages.txt", Path(folder) / "sound.f64"
    script.write_text(f"0 control vibrato 0\n{START} on {key} 90\n{START + HELD} off {key}\n{LONG} end\n")
    run(play, HERE / "instruments" / f"{name}.vsinst", script, sound, RATE, 256)
    return np.fromfile(sound).reshape(-1, 2)[:, 0]


def there(probe, violin, name, key, folder):
    sound = Path(folder) / "there.npy"
    run(probe, "--double", "--sr", RATE, "-n", LONG, "--in", "zero", "-I", violin / "dsp", "--set", f"key={key}", "--set", "Vibrato_depth=0", "--set", "Reverb=0",
        "--at", START, "gate=1", "--at", START + HELD, "gate=0", "--quiet", "--out", sound, violin / "dsp" / f"{name}.dsp")
    return np.load(sound).mean(axis=1)


def one(args):
    probe, play, violin, a, b, key = args
    with tempfile.TemporaryDirectory() as folder:
        return a, key, describe(probe, here(play, a, key, folder), key, folder), describe(probe, there(probe, violin, b, key, folder), key, folder)


def main():
    probe, play, violin = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    jobs = [(probe, play, violin, a, b, key) for a, b, keys in PAIRS for key in keys]
    print("instrument  key  who      " + "  ".join(f"{n:>17s}" for n in NAMES))
    with ThreadPoolExecutor(4) as pool:
        for name, key, x, y in pool.map(one, jobs):
            for who, v in (("strings", x), ("violin", y)):
                print(f"{name:11s} {key:3d}  {who:8s} " + "  ".join(f"{t:17.3f}" for t in v))


if __name__ == "__main__":
    main()
