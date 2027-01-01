#!/usr/bin/env python3
"""The instruments written in Faust alone (dsp/<instrument>.dsp, with the players of vibestrings.lib) against the same strings played by the
hands of VibeStrings: one key held, at three places of the neck and three velocities, then released.

    compare_players.py FAUSTPROBE PLAY_PORT PLAY_USUAL [instrument ...]

The plucks must be the same; the strokes too, until hair that sticks and slips sets two computations apart (docs/port.md), then they must
sound the same: level, octave bands and pitch of the note held. One more note of each bowed instrument lasts until the bow turns, and three
slurs are compared with PLAY_USUAL, the hands whose slurs all have their usual times: otherwise each slur draws its own.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE / "scripts"))
sys.path.insert(0, str(HERE / "tests"))
import compare_notes  # noqa: E402
from vsinst import load  # noqa: E402

START, HELD, LONG = 48000, 0.9, 1.2                    # the knobs have settled at the start


def run(*command):
    done = subprocess.run([str(x) for x in command], capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(done.stderr[-2000:])


def one(args):
    probe, play, name, key, velocity = args
    pizz = name.endswith("_pizz")
    file = HERE / "instruments" / f"{name.removesuffix('_pizz')}.vsinst"
    d = load(file)
    bowed = d["kind"].startswith("bowed") and not pizz
    rate = int(d["pizzicato/strings/fs" if pizz else "board/fs" if d["kind"] == "board" else "strings/fs"])
    off, n = START + int(HELD * rate), START + int(LONG * rate)
    with tempfile.TemporaryDirectory() as folder:
        script, a, b = Path(folder) / "messages.txt", Path(folder) / "a.f64", Path(folder) / "b.npy"
        first = ("0 articulation arco sustain\n0 control vibrato 0\n" if bowed else "0 articulation pizzicato\n" if pizz else "")
        script.write_text(f"{first}{START} on {key} {velocity}\n{off} off {key}\n{n} end\n")
        run(play, file, script, a, rate, 256)
        run(probe, "--double", "--sr", rate, "-n", n, "--in", "zero", "-I", HERE / "dsp", "--set", f"key={key}", "--set", f"velocity={velocity}", "--at", START, "gate=1",
            "--at", off, "gate=0", *(("--set", "vibrato=0") if bowed else ()), "--quiet", "--out", b, HERE / "dsp" / f"{name}.dsp")
        x, y = np.fromfile(a).reshape(-1, 2)[:, 0], np.load(b).reshape(-1)
    m = min(len(x), len(y))
    x, y = x[:m], y[:m]
    apart = lambda i, j: 20 * np.log10(np.abs(x[i:j] - y[i:j]).max() / np.abs(x[i:j]).max() + 1e-20)
    compare_notes.RATE = rate
    f0 = 440 * 2 ** ((key - 69) / 12)
    (l0, b0, p0), (l1, b1, p1) = (compare_notes.heard(z[off - rate // 2 : off], f0) for z in (x, y))
    seen = b0 > -30
    return name, key, velocity, bowed, apart(START, START + rate // 100), apart(START, off), apart(off, m), l1 - l0, np.abs(b1 - b0)[seen].max(), p1 - p0


def turn(args):
    """A note held until the bow turns: the difference in the 50 ms that follow. In blocks of one sample: the hands turn the bow at the start of a block."""
    probe, play, name, key = args
    file = HERE / "instruments" / f"{name}.vsinst"
    d = load(file)
    rate, longest = int(d["strings/fs"]), float(d["stroke/longest"])
    at = START + int(longest * rate)
    n = at + rate // 20
    with tempfile.TemporaryDirectory() as folder:
        script, a, b = Path(folder) / "messages.txt", Path(folder) / "a.f64", Path(folder) / "b.npy"
        script.write_text(f"0 articulation arco sustain\n0 control vibrato 0\n{START} on {key} 100\n{n} end\n")
        run(play, file, script, a, rate, 1)
        run(probe, "--double", "--sr", rate, "-n", n, "--in", "zero", "-I", HERE / "dsp", "--set", f"key={key}", "--set", "velocity=100", "--at", START, "gate=1",
            "--set", "vibrato=0", "--quiet", "--out", b, HERE / "dsp" / f"{name}.dsp")
        x, y = np.fromfile(a).reshape(-1, 2)[:, 0], np.load(b).reshape(-1)
    m = min(len(x), len(y))
    return name, key, 20 * np.log10(np.abs(x[at:m] - y[at:m]).max() / np.abs(x[:m]).max() + 1e-20)


def slur(args):
    """Two notes in one bow: the difference in the 50 ms in which the finger and the bow move, then what is heard of the second note. In blocks of one
    sample, as for `turn`, and with the hands that do not draw the times of their slurs."""
    probe, usual, name, first, second = args
    file = HERE / "instruments" / f"{name}.vsinst"
    rate = int(load(file)["strings/fs"])
    at = START + int(0.7 * rate)
    n = at + int(0.8 * rate)
    with tempfile.TemporaryDirectory() as folder:
        script, a, b = Path(folder) / "messages.txt", Path(folder) / "a.f64", Path(folder) / "b.npy"
        script.write_text(f"0 articulation arco legato\n0 control vibrato 0\n{START} on {first} 90\n{at} on {second} 90\n{at + rate // 20} off {first}\n{n} end\n")
        run(usual, file, script, a, rate, 1)
        run(probe, "--double", "--sr", rate, "-n", n, "--in", "zero", "-I", HERE / "dsp", "--set", f"key={first}", "--set", "velocity=90", "--at", START, "gate=1",
            "--at", at, f"key={second}", "--set", "vibrato=0", "--quiet", "--out", b, HERE / "dsp" / f"{name}.dsp")
        x, y = np.fromfile(a).reshape(-1, 2)[:, 0], np.load(b).reshape(-1)
    m = at + rate // 20
    apart = 20 * np.log10(np.abs(x[at:m] - y[at:m]).max() / np.abs(x[:m]).max() + 1e-20)
    compare_notes.RATE = rate
    (l0, b0, p0), (l1, b1, p1) = (compare_notes.heard(z[n - rate // 2 : n], 440 * 2 ** ((second - 69) / 12)) for z in (x, y))
    return name, first, second, apart, l1 - l0, np.abs(b1 - b0)[b0 > -30].max(), p1 - p0


def main():
    probe, play, usual, *names = sys.argv[1:]
    names = names or sorted(p.stem for p in (HERE / "dsp").glob("*.dsp") if (HERE / "dsp" / f"{p.stem}.lib").exists())
    jobs = []
    for name in names:
        low = int(load(HERE / "instruments" / f"{name.removesuffix('_pizz')}.vsinst")["lowest"])
        jobs += [(probe, play, name, low + up, velocity) for up, velocity in ((0, 100), (3, 60), (17, 120))]
    bad = 0
    with ThreadPoolExecutor(6) as pool:
        for name, key, velocity, bowed, start, held, after, level, bands, pitch in pool.map(one, jobs):
            good = (start < -60 and abs(level) < 1 and bands < 3 and abs(pitch) < 3) if bowed else max(held, after) < -60
            bad += not good
            print(f"{name:22s} key {key:3d} at {velocity:3d}: difference {start:6.1f} dB in the first 10 ms, {held:6.1f} held, {after:6.1f} after; "
                  f"level {level:+5.2f} dB, bands {bands:5.2f} dB, pitch {pitch:+5.2f} cents{'' if good else '  <- too far'}")
        long = [(probe, play, n, int(load(HERE / "instruments" / f"{n}.vsinst")["lowest"]) + 9) for n in ("violin", "viola", "cello", "contrabass") if n in names]
        for name, key, apart in pool.map(turn, long):
            bad += apart > -60
            print(f"{name:22s} key {key:3d}, when the bow turns: difference {apart:6.1f} dB{'' if apart <= -60 else '  <- too far'}")
        # Up and down on the lowest string, then to the next one: four semitones up it, since lower the hands of the double bass stay on theirs
        slurs = []
        for n in (job[2] for job in long):
            low, other = (int(k) for k in load(HERE / "instruments" / f"{n}.vsinst")["stroke/tuning"][:2])
            slurs += [(probe, usual, n, low, low + 2), (probe, usual, n, low + 4, low + 2), (probe, usual, n, low + 2, other + 4)]
        for name, first, second, apart, level, bands, pitch in pool.map(slur, slurs):
            good = apart < -60 and abs(level) < 1 and bands < 3 and abs(pitch) < 3
            bad += not good
            print(f"{name:22s} key {first:3d} slurred to {second:3d}: difference {apart:6.1f} dB while the finger moves; level {level:+5.2f} dB, bands {bands:5.2f} dB, pitch {pitch:+5.2f} cents{'' if good else '  <- too far'}")
    if bad:
        sys.exit(f"{bad} notes are too far from the strings played by the hands")


if __name__ == "__main__":
    main()
