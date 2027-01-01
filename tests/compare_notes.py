#!/usr/bin/env python3
"""Whole phrases, played by VibeStrings and by the port through the same hands.

    compare_notes.py PLAY_ORIGINAL PLAY_PORT VIBESTRINGS [instrument ...]

The plucked strings follow the original sample by sample, up to the length of the window in which the tension of the string is measured
(docs/port.md); hair that sticks and slips does not let two computations agree for long, so a phrase is compared by what is heard: for each
note its level, its level in octave bands, and its pitch. The original is also compared with itself, played a little harder (velocity 101
instead of 100), to say what a difference is worth.

NAME_light, a bass of the page, is compared with the whole one of the original: this says what its strings at 48 kHz lose, and has no bound.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE / "scripts"))
from vsinst import load  # noqa: E402

RATE = 48000
BANDS = (62.5, 125, 250, 500, 1000, 2000, 4000, 8000)


def phrase(d, harder=0):
    """Messages, and the notes to compare: (name, first sample, last sample, frequency)."""
    low, high = int(d["lowest"]), int(d["highest"])
    bowed = d["kind"].startswith("bowed")
    out, notes, at = [], [], 2400

    def note(key, seconds, velocity=100, gap=0.15, name=""):
        nonlocal at
        n = int(seconds * RATE)
        out.append((at, f"on {key} {velocity + harder if velocity < 127 else velocity}"))
        out.append((at + n, f"off {key}"))
        notes.append((name or str(key), at, at + n + int(0.1 * RATE), 440 * 2 ** ((key - 69) / 12)))
        at += n + int(gap * RATE)

    tuning = [int(x) for x in d["pluck/tuning"]] if "pluck/tuning" in d else []
    for key in tuning or [low]:
        note(key, 0.5, name=f"open {key}")
    for k, key in enumerate((low + 3, low + 8, low + 15, low + 22)):
        note(key, 0.5, velocity=(40, 70, 100, 125)[k], name=f"key {key} at {(40, 70, 100, 125)[k]}")
    for name in d["articulations"].split("\n"):
        out.append((at, f"articulation {name}"))
        at += 480
        note(low + 7, 0.4, name=name)
        note(low + 9, 0.4, name=name + ", next")
    out.append((at, f"articulation {d['articulations'].split(chr(10))[0]}"))
    out.append((at, "bend 1.5"))
    note(low + 12, 0.5, name="bent")
    out.append((at, "bend 0"))
    if "vibrato" in d["controls"].split("\n"):
        out.append((at, "control vibrato 0.9"))
        note(low + 14, 0.7, name="vibrato")
    if bowed:                                          # each key comes down before the last one rises; at the end, back to one that stayed down
        out.append((at, "articulation arco legato"))
        at += 480
        line, each, over = (low + 7, low + 9, low + 5, low + 11, low + 16), int(0.35 * RATE), int(0.05 * RATE)
        for k, key in enumerate(line):
            out.append((at, f"on {key} {90 + harder}"))
            out.append((at + each + over, f"off {key}"))
            notes.append((f"slur, key {key}", at, at + each, 440 * 2 ** ((key - 69) / 12)))
            at += each
        at += over + int(0.3 * RATE)
        out += [(at, f"on {low + 9} {90 + harder}"), (at + each, f"on {low + 10} {90 + harder}"), (at + 2 * each, f"off {low + 10}"), (at + 3 * each, f"off {low + 9}")]
        notes.append(("slur back to a key held", at + 2 * each, at + 3 * each, 440 * 2 ** ((low - 60) / 12)))
        at += 3 * each + int(0.3 * RATE)
        out.append((at, f"articulation {d['articulations'].split(chr(10))[0]}"))
        out.append((at, "control bow place 0.1"))
        note(low + 14, 0.5, name="near the bridge")
        out.append((at, "control bow place 0.9"))
        note(low + 14, 0.5, name="far from it")
    if d["kind"].startswith("plucked") and "circuit/coil" in d:
        out.append((at, "tone 0.1"))
        note(low + 14, 0.5, name="tone down")
    out.append((at + 4800, "end"))
    return sorted(out, key=lambda x: x[0]), notes


def play(tool, path, messages, extra=()):
    with tempfile.TemporaryDirectory() as folder:
        script, sound = Path(folder) / "messages.txt", Path(folder) / "sound.f64"
        script.write_text("".join(f"{t} {what}\n" for t, what in messages))
        subprocess.run([tool, path, script, sound, str(RATE), "256", *extra], check=True, capture_output=True)
        return np.fromfile(sound).reshape(-1, 2)[:, 0]


def spectrum(x):
    power = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    return power, np.fft.rfftfreq(len(x), 1 / RATE)


def heard(x, f0):
    """Level, levels of the octave bands (dB) and pitch (cents from f0, by the peak of the normalized autocorrelation)."""
    db = lambda p: 10 * np.log10(p + 1e-30)
    power, f = spectrum(x)
    total = power.sum()
    bands = [db(power[(f >= c / 2**0.5) & (f < c * 2**0.5)].sum() / total) for c in BANDS]
    middle = x[len(x) // 4 : len(x) // 4 + 8192]
    p = np.abs(np.fft.rfft(middle, 32768)) ** 2
    r = np.fft.irfft(p)
    lag = RATE / f0
    lo, hi = int(lag * 0.93), int(lag * 1.07) + 2
    k = lo + int(np.argmax(r[lo:hi]))
    a, b, c = r[k - 1 : k + 2]
    lag2 = k + 0.5 * (a - c) / (a - 2 * b + c)
    return db(np.mean(x**2)), np.array(bands), 1200 * np.log2(lag / lag2)


def compare(name, original, port, folder):
    path = Path(folder) / "instruments" / f"{name.removesuffix('_light')}.vsinst"
    d = load(path)
    messages, notes = phrase(d)
    a = play(original, path, messages, ("1", "1"))
    b = play(port, HERE / "instruments" / f"{name}.vsinst", messages)
    c = play(original, path, phrase(d, 1)[0], ("1", "1"))
    n = min(len(a), len(b), len(c))
    lines, all_, bands = [], [], []
    for what, t0, t1, f0 in notes:
        t1 = min(t1, n)
        x, y, z = a[t0:t1], b[t0:t1], c[t0:t1]
        same = 20 * np.log10(np.abs(x - y).max() / np.abs(x).max() + 1e-20)
        (l0, b0, p0), (l1, b1, p1), (l2, b2, p2) = heard(x, f0), heard(y, f0), heard(z, f0)
        seen = b0 > -30
        off = np.array([[l1 - l0, np.abs(b1 - b0)[seen].max(), p1 - p0], [l2 - l0, np.abs(b2 - b0)[seen].max(), p2 - p0]])
        all_.append(np.abs(off))
        bands.append(np.abs(b1 + l1 - b0 - l0))
        lines.append(f"  {what:32s} difference {same:6.1f} dB   level {off[0, 0]:+6.2f} dB  bands {off[0, 1]:5.2f} dB  pitch {off[0, 2]:+6.1f} cents"
                     f"   (original a little harder: {off[1, 0]:+5.2f} {off[1, 1]:5.2f} {off[1, 2]:+5.1f})")
    if name.endswith("_light"):
        lines.append("  half of the notes within, by octave: " + ", ".join(f"{f:.0f} Hz {x:.1f} dB" for f, x in zip(BANDS, np.median(bands, axis=0))))
    return name, lines, np.array(all_)


def main():
    original, port, folder, *names = sys.argv[1:]
    names = names or [p.stem for p in sorted((HERE / "instruments").glob("*.vsinst")) if not p.stem.endswith("_light")]
    with ThreadPoolExecutor(4) as pool:
        bad = []
        for name, lines, off in pool.map(lambda x: compare(x, original, port, folder), names):
            print(name, *lines, sep="\n")
            worst, usual = off.max(axis=0), np.median(off, axis=0)
            print(f"  half of the notes within: level {usual[0, 0]:.3f} dB, bands {usual[0, 1]:.3f} dB, pitch {usual[0, 2]:.2f} cents; "
                  f"of the original against itself {usual[1, 0]:.3f}, {usual[1, 1]:.3f}, {usual[1, 2]:.2f}")
            if (usual[0] > (0.3, 1.0, 1.0)).any() and not name.endswith("_light"):
                bad.append(name)
            print(f"  worst: level {worst[0, 0]:.2f} dB, bands {worst[0, 1]:.2f} dB, pitch {worst[0, 2]:.1f} cents; "
                  f"of the original against itself {worst[1, 0]:.2f}, {worst[1, 1]:.2f}, {worst[1, 2]:.1f}\n")
    if bad:
        sys.exit(f"too far from the original: {', '.join(bad)}")


if __name__ == "__main__":
    main()
