#!/usr/bin/env python3
"""Writes build/light/<bass>_light.vsinst: the two basses above a fingerboard with strings computed at 48 kHz, and not at 96 kHz.

    light_basses.py VIBESTRINGS

VIBESTRINGS: a checkout of VibeStrings at the commit of reference/UPSTREAM_COMMIT. Needs numpy and scipy.

A string at 48 kHz has a third fewer points and half as many turns to do: a third of the work, which is what lets the page play four of them
(docs/port.md says what the sound loses). The code that chooses the points, the losses and the filters is that of VibeStrings (GridString,
BoardBank); what does not depend on the rate is that of its file: the wood, the moves that put each stop in tune, the gain, the hand.
Before it writes anything, the script does the same at 96 kHz, and must find the file of VibeStrings again.
"""
import json
import sys
import types
import warnings
from pathlib import Path

try:
    import numba  # noqa: F401
except ImportError:                       # VibeStrings plays with it, and nothing is played here
    numba = types.ModuleType("numba")
    numba.njit = lambda *a, **k: a[0] if a and callable(a[0]) else (lambda f: f)
    numba.prange = range
    sys.modules["numba"] = numba
import numpy as np

HERE = Path(__file__).resolve().parent.parent
RATE = 48000.0


def at(rate, e, modules):
    """The entries of the file e for this rate of the strings."""
    boards, rig, export, instruments = modules
    doc = json.loads(e["preset"])
    *strings, body = doc.pop("embedded")
    plucked = instruments.build(doc, {s["id"]: s for s in strings}, body).plucked
    bank = boards.BoardBank(plucked, rate)
    bank.cents = e["board/cents"]
    kit = rig.Kit("board", rate, {"plucked": plucked, "bank": bank})
    new = dict(e) | {"fs": np.float64(rate)} | export._board(bank) | export._resamplers(rate) | export._circuit(kit)
    wood = [k for k in e if k.startswith("board/") and k.split("/")[-1] in ("board", "frets")]
    return new, new | {k: e[k] for k in wood}


def main():
    checkout = Path(sys.argv[1])
    sys.path.insert(0, str(checkout / "python"))
    sys.dont_write_bytecode = True
    from vibestrings.live import boards, rig
    from vibestrings.plugin import container, export
    from vibestrings.presets import instruments
    modules = boards, rig, export, instruments
    out = HERE / "build/light"
    out.mkdir(parents=True, exist_ok=True)
    warnings.simplefilter("ignore", RuntimeWarning)               # of some versions of scipy, in nnls
    for name in ("slap_bass", "fretless_bass"):
        e = container.read(checkout / "instruments" / f"{name}.vsinst")
        again = at(float(e["fs"]), e, modules)[0]
        assert set(again) == set(e)
        for k, x in e.items():
            same = again[k] == x if isinstance(x, str) else np.shape(again[k]) == np.shape(x) and np.allclose(again[k], x, rtol=1e-6, atol=0)
            assert same, f"{name}: {k} is not the one of VibeStrings"
        light = at(RATE, e, modules)[1] | {"id": f"{name}_light"}
        size = container.write(out / f"{name}_light.vsinst", light)
        cells = [int(light[f"board/{s}/grid/0/cells"]) for s in range(len(light["board/physics"]))]
        print(f"build/light/{name}_light.vsinst: {size // 1024} kB, open strings of {', '.join(map(str, cells))} points")


if __name__ == "__main__":
    main()
