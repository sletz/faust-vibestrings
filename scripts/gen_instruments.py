#!/usr/bin/env python3
"""Writes dsp/<instrument>.lib, the numbers of the strings, and instruments/<instrument>.vsinst, those of the hands, from the .vsinst files
of VibeStrings.

    gen_instruments.py VIBESTRINGS [name ...]

VIBESTRINGS: a checkout of VibeStrings at the commit of reference/UPSTREAM_COMMIT. Needs numpy. The files of the `_light` basses are those
that light_basses.py has put in build/light.

Every number is the one of the original, printed so that it parses back to the same double. Two things are computed here:
- the 2 x strings ports of the bridge move in r directions only (3 for the violins, 2 for the acoustic guitars, 1 for the electric
  ones): `ports` = shape x along, from a singular value decomposition, and the r x r matrices that go with it;
- the sums of the end of each loss filter, what a held string has in the filter.
"""
import re
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from vsinst import load, save  # noqa: E402

HERE = Path(__file__).resolve().parent.parent
# file of the original -> (name here, prefix of its strings)
PROGRAMS = {
    "violin": ("violin", "strings"), "violin_pizz": ("violin", "pizzicato/strings"),
    "viola": ("viola", "strings"), "viola_pizz": ("viola", "pizzicato/strings"),
    "cello": ("cello", "strings"), "cello_pizz": ("cello", "pizzicato/strings"),
    "contrabass": ("contrabass", "strings"), "contrabass_pizz": ("contrabass", "pizzicato/strings"),
    "classical_guitar": ("classical_guitar", "strings"), "folk_guitar": ("folk_guitar", "strings"),
    "electric_single_coils": ("electric_single_coils", "strings"), "electric_humbuckers": ("electric_humbuckers", "strings"),
    "split_coil_bass": ("split_coil_bass", "strings"), "two_coil_bass": ("two_coil_bass", "strings"),
    "slap_bass": ("slap_bass", "board"), "fretless_bass": ("fretless_bass", "board"),
    "slap_bass_light": ("slap_bass_light", "board"), "fretless_bass_light": ("fretless_bass_light", "board"),      # by light_basses.py
}
# What performance/slap.py and exciters/slap.py say of the hand, and Strings.cpp after them: the thumb is on the lower half of the strings
THUMB = {"speed": 0.6, "place": 0.255, "mass": 0.030, "law": (1.6e6, 1.5, 0.3)}      # m/s per N of an ordinary pluck, m, kg
POP = {"force": 3.0, "place": 0.215, "law": (6.0e5, 2.0, 1.0), "slip": 0.25e-3 / 0.40}      # N per N; the others as those of a pluck


# What the strings of the engine have in dsp/, and the filters of the resampler, which it can compute
STRINGS = re.compile(r"(^|/)(body/.*|set/(ap_|loss|torsion|hair_share|far_delay|stretch|read_).*|bow/.*|resample/.*|read_(string|pickup)|line_size|square_size|axes)$|^board/(\d+/.*|keep|name|hardness|friction|fret_\w+|axes)$")


def hands(d, path):
    save(path, {k: v for k, v in d.items() if not STRINGS.search(k)})
    print(f"{path.name}: {path.stat().st_size // 1024} kB")


def number(x):
    x = float(x)
    return str(int(x)) if x == int(x) and abs(x) < 1e9 else repr(x)


def wave(name, values, note=""):
    values = [number(x) for x in np.asarray(values).ravel()]
    lines, line = [], ""
    for x in values:
        if len(line) + len(x) > 150:
            lines.append(line)
            line = ""
        line += x + ","
    lines.append(line[:-1])
    return (f"// {note}\n" if note else "") + f"{name} = waveform{{" + "\n".join(lines) + "};\n"


def listed(name, values, note=""):
    return f"{name} = ({', '.join(number(x) for x in np.asarray(values).ravel())});" + (f"  // {note}" if note else "") + "\n"


def scalar(name, value, note=""):
    return f"{name} = {number(value)};" + (f"  // {note}" if note else "") + "\n"


def quiet_product(*m):
    with np.errstate(all="ignore"):                  # numpy 2 on macOS warns without a reason in matmul
        out = m[0]
        for x in m[1:]:
            out = out @ x
    assert np.isfinite(out).all()
    return out


def body(d, prefix, z):
    """[mode, value] of one body, and the matrices of its r directions."""
    b = lambda k: d[f"{prefix}/body/{k}"]
    fs = float(d[prefix.replace("muted/", "") + "/fs"])
    ports, cv, cq, cf = b("ports"), b("cv"), b("cq"), b("cf")
    u, s, vt = np.linalg.svd(ports, full_matrices=False)
    r = int((s > 1e-10 * s[0]).sum())
    along, shape = u[:, :r] * s[:r], vt[:r].T          # [mode, r], [port, r]
    zz = np.repeat(z, 2)
    g = quiet_product(along.T, cf[:, None] * along)
    zr = quiet_product(shape.T, zz[:, None] * shape)
    m1 = np.linalg.inv(np.eye(r) + quiet_product(g, zr))
    # the same speeds of the ports as with the matrices of the original
    a, seen = np.random.default_rng(1).normal(size=(2, len(zz)))
    seen = quiet_product(shape, shape.T, seen)
    want = quiet_product(b("solve"), seen) + quiet_product(b("drive"), a)
    have = quiet_product(shape, m1, quiet_product(shape.T, seen) + quiet_product(g, shape.T, 2 * zz * a))
    assert np.abs(want - have).max() < 1e-12 * np.abs(want).max(), np.abs(want - have).max()
    h = 0.5 / fs
    a1, a2 = -(cv + 1 - h * cq), cv + h * cq
    rad, vel = b("radiation") * fs, 0.5 * b("velocity_radiation")
    pressure = float(d["pressure_factor"])
    now, before = (rad + vel) * pressure, (vel - rad) * pressure
    modes = np.column_stack([a1, a2, -a1 * cf, -(1 + a2) * cf, now, before, along])
    direct = np.array([quiet_product((now * cf)[None], along)[0], quiet_product((before * cf)[None], along)[0]])
    return r, modes, shape, m1, quiet_product(m1, g), zr, direct


def player(d, n, bowed):
    """What the players of vibestrings.lib (vs.plucked_player, vs.bowed_player) know of the instrument."""
    p = lambda k: d[f"{'stroke' if bowed else 'pluck'}/{k}"]
    first, step = n("first_stop"), int(n("stops_per_set"))
    assert list(first) == [max(0, 1 + (k - 1) * step) if k else 0 for k in range(len(first))]
    out = [listed("tuning", p("tuning"), "MIDI keys of the open strings"), scalar("low_key", d["lowest"], "of the instrument, MIDI"), scalar("high_key", d["highest"])]
    if not bowed:
        law = p("profile")
        return out + [listed("pluck_force", p("force"), "N, of a velocity of 100"), listed("pluck_law", law[:, :3], "[string, 3]: stiffness, exponent and damping of the finger or of the pick"),
                      listed("pluck_slip", law[:, 3] / law[:, 4], "m, how far the string slips on it, over the share of the force that it takes"),
                      scalar("pluck_angle", p("angle"), "rad"), scalar("pluck_damping", p("damping"), "kg/s, of the hand that stops a string")]
    tuning, moving = p("tuning"), p("landing")
    growth = 2.0 ** (float(p("attack_growth")) * (tuning[-1] - tuning) / 12.0)
    return out + [listed("bow_force", p("force"), "N"), listed("bow_place", p("place"), "m from the bridge"), scalar("bow_speed", p("speed"), "m/s"),
                  listed("bow_rise", float(p("attack")) * growth, "s, to reach this speed"), listed("bow_least_rise", p("least_attack"), "s"),
                  scalar("bow_bite", p("bite"), "share of the force at the start"), listed("bow_grip", p("grip"), "what a loud attack adds"),
                  listed("bow_landing", moving if len(moving) else (0.0, 0.5), "shares of the speed and of the force when the bow meets the string"),
                  scalar("bow_relief", p("high_relief"), "how many times the force halves in an octave up the string"), scalar("bow_high", p("high_force"), "share of the force past the tenth semitone"),
                  scalar("bow_lift", p("lift"), "share of the speed when the bow leaves"), scalar("bow_damping", p("damping"), "kg/s, of the hand that stops a string"),
                  scalar("bow_longest", p("longest"), "s, of a stroke"), scalar("vibrato_cents", p("vibrato_cents")), scalar("vibrato_rate", p("vibrato_rate"), "Hz")]


def circuit(d):
    c = lambda k: d[f"circuit/{k}"]
    out = [listed("coil_resistance", c("coil")[:, 0], "ohm"), listed("coil_inductance", c("coil")[:, 1], "H"),
           listed("coil_capacitance", c("coil")[:, 2], "F"), listed("coil_eddy", c("coil")[:, 3], "ohm"), scalar("volume_pot", c("volume_pot"), "ohm"),
           scalar("tone_pot", c("tone_pot"), "ohm"), scalar("tone_capacitor", c("tone_capacitor"), "F"), scalar("blend_pot", c("blend_pot"), "ohm, 0: none"),
           scalar("cable", c("cable"), "F"), scalar("amplifier", c("amplifier"), "ohm")]
    places = c("position_selected")
    usual = [k for k, x in enumerate(places) if (x == c("selected")).all()]
    return out + [scalar("positions", len(places), "of the switch: " + ", ".join(c("positions").split("\n"))), scalar("usual_position", usual[0]), listed("usual_level", c("levels"), "of each pickup"),
                  wave("position_pickups", places, "[position, pickup]: 1 if it is heard")]


def write(name, out, what):
    path = HERE / "dsp" / f"{name}.lib"
    path.write_text("".join(out))
    print(f"{path.name}: {path.stat().st_size // 1024} kB, {what}")


def board(name, d):
    """An electric bass whose strings are computed point by point, above their fingerboard."""
    n = lambda k: d[f"board/{k}"]
    physics, sets = n("physics"), len(n("first_stop"))
    strings, each = len(physics), range(len(physics))
    grid = lambda s, k, what: n(f"{s}/grid/{k}/{what}")
    out = [f"// {d['name']}: the numbers of VibeStrings for vibestrings.lib.\n"
           "// Written by scripts/gen_instruments.py: do not edit. SPDX-License-Identifier: GPL-3.0-only\n\n"]
    out += [scalar("rate", n("fs"), "Hz, the sample rate of these numbers"), scalar("strings", strings), scalar("board", 1, "the strings are points above a fingerboard"),
            scalar("sets", sets, "of coefficients, along each string"), scalar("step", n("stops_per_set"), "semitones of a set")]
    out += [listed("impedance", physics[:, 2], "kg/s"), listed("reach", n("reach"), "semitones"), listed("lengths", physics[:, 0], "m, open strings")]
    out += [listed("density", physics[:, 4], "kg/m"), listed("axial", physics[:, 5], "N, the tension that a stretch gives")]
    for what, note in (("air", "1/s, losses in the air"), ("inner", "m2/s, losses in the string")):
        assert all(grid(s, k, what) == grid(s, 0, what) for s in each for k in range(sets))
        out.append(listed(what, [grid(s, 0, what) for s in each], note))
    most = max(len(grid(s, k, "cents")) for s in each for k in range(sets))
    lengths, rows = np.zeros((strings, sets, most)), np.zeros((strings, sets, 5))
    for s in each:
        for k in range(sets):
            cents, x = grid(s, k, "cents"), grid(s, k, "lengths")
            assert np.allclose(np.diff(cents), 25.0)
            lengths[s, k] = np.pad(x, (0, most - len(x)), mode="edge")
            rows[s, k] = grid(s, k, "cells"), grid(s, k, "tension"), grid(s, k, "stiffness"), cents[0], len(x) - 1
    room = 1 << int(np.ceil(np.log2(rows[:, :, 0].max() + 8)))
    out += [scalar("room", room, "of the points of a string"), wave("grids", rows, "[string, set, 5]: cells, tension (N), stiffness (N m2), cents of the first length, how many follow"),
            scalar("grid_row", most), wave("grid_lengths", lengths, "[string, set, length]: m, every 25 cents")]
    # what the material follows late: only the relaxations that count for this string
    keep, followed, counts = n("keep"), [], []
    for s in each:
        share = grid(s, 0, "share")
        assert all((grid(s, k, "share") == share).all() for k in range(sets))
        used = [r for r in range(len(keep)) if share[:, r].any()]
        counts.append(len(used))
        followed.append([(keep[r], share[0, r], share[1, r]) for r in used])
    wide = max(counts)
    out += [listed("relaxations", counts, "of the material of each string"), scalar("followed_row", wide),
            listed("followed", [x + [(0, 0, 0)] * (wide - len(x)) for x in followed], "[string, relaxation, 3]: what it keeps at each sample, its share of the tension, open and stopped")]
    shapes = np.array([n(f"{s}/board") for s in each])
    assert (shapes == shapes[0]).all()
    out += [listed("board_shape", shapes[0], "m: length of the open strings, end of the board from the bridge, height at the nut and at the bridge, hollow"),
            scalar("board_hardness", n("hardness"), "N/m2"), scalar("board_friction", n("friction")), scalar("fret_hardness", n("fret_hardness"), "N/m"),
            scalar("fret_height", n("fret_height"), "m")]
    frets = [n(f"{s}/frets") for s in each]
    assert all((x == frets[0]).all() and (np.diff(x) < 0).all() for x in frets)
    out += [scalar("frets", len(frets[0]))] + ([wave("fret_place", frets[0], "m from the bridge")] if len(frets[0]) else [])
    modes = len(n("0/body/cv"))
    out += [scalar("modes", modes, "of the neck, under each string"),
            listed("body", [np.column_stack([n(f"{s}/body/{k}") for k in ("cv", "cq", "cf")] + [n(f"{s}/body/ports")]) for s in each], "[string, mode, 5]: cv, cq, cf, shares of the two axes")]
    owners = [n(f"{s}/read_pickup") for s in each]
    assert all((x == owners[0]).all() for x in owners)
    share, place, law = n("0/read_share"), n("0/read_place"), np.stack([n(f"{s}/read_law") for s in each])
    assert all((n(f"{s}/read_share") == share).all() and (n(f"{s}/read_place") == place).all() for s in each)
    coils = len(owners[0])
    per = [np.flatnonzero(share[:, 0] == j) for j in range(coils)]
    assert len({len(x) for x in per}) == 1
    out += [scalar("pickups", d["circuit/coil"].shape[0]), scalar("coils", coils, "that hear each string"), listed("coil_pickup", owners[0], "of the coils of a string"),
            listed("coil_law", law, "[string, coil, 5]: strength, length, radius squared, distance, side"), scalar("reads", len(per[0]), "places where a coil hears a string"),
            listed("read_place", [place[x] for x in per], "[coil, read]: m from the bridge"), listed("read_share", [share[x, 1] for x in per], "[coil, read]")]
    out.append(scalar("gain", float(d["gain"])))
    out += circuit(d)
    # the hand: a thumb strikes the lower half of the strings of a slapped bass, a finger pulls the others
    p = lambda k: d[f"pluck/{k}"]
    slapped = float(p("slapped")) != 0
    thumb = [slapped and 2 * s < strings for s in each]
    force, laws = p("force").copy(), p("profile")[:, :3].copy()
    slip, places = p("profile")[:, 3] / p("profile")[:, 4], np.full(strings, float(p("place")))
    for s in each if slapped else ():
        force[s] *= THUMB["speed"] if thumb[s] else POP["force"]
        laws[s] = THUMB["law"] if thumb[s] else POP["law"]
        slip[s], places[s] = POP["slip"], (THUMB if thumb[s] else POP)["place"]
    d = dict(d, **{"pluck/force": force, "pluck/angle": np.array(0.0 if slapped else float(p("angle"))),
                   "pluck/profile": np.column_stack([laws, slip, np.ones(strings), np.zeros(strings)])})
    out += player(d, n, False)
    out += [listed("pluck_place", places, "m from the bridge"), listed("thumb", thumb, "1 for a string that the thumb strikes: its force is a speed, m/s"),
            scalar("thumb_mass", THUMB["mass"], "kg"), scalar("stops", n("cents").shape[1]), wave("cents", n("cents"), "[string, stop]: what puts each stop in tune")]
    write(name, out, f"{strings} strings of {int(rows[:, :, 0].min())} to {int(rows[:, :, 0].max())} points")


def program(name, d, prefix):
    n = lambda k: d[f"{prefix}/{k}"]
    physics, fs = n("physics"), float(n("fs"))
    strings, z = len(physics), physics[:, 2]
    sets, step = len(n("first_stop")), int(n("stops_per_set"))
    out = [f"// {d['name']}{', plucked' if prefix.startswith('pizz') else ''}: the numbers of VibeStrings for vibestrings.lib.\n"
           "// Written by scripts/gen_instruments.py: do not edit. SPDX-License-Identifier: GPL-3.0-only\n\n"]
    out += [scalar("rate", fs, "Hz, the sample rate of these numbers"), scalar("strings", strings), scalar("board", 0, "the strings are waves"),
            scalar("sets", sets, "of coefficients, along each string"), scalar("step", step, "semitones of a set")]
    line = int(n("line_size"))
    size = 1 << int(np.ceil(np.log2(line + 8)))
    out += [scalar("size", size, "of the lines"), scalar("window", 1 << int(np.ceil(np.log2(int(n("square_size")) + 1))), "of the tension")]
    out += [listed("impedance", z, "kg/s"), listed("reach", n("reach"), "semitones"), listed("lengths", physics[:, 0], "m, open strings")]

    ap, loss = n("set/ap_coef").copy(), n("set/loss").copy()
    sections, taps = ap.shape[2], loss.shape[2]
    for k in range(sets):
        for s in range(strings):
            ap[k, s, int(n("set/ap_m")[k, s]):] = 0.0, 1.0           # a filter that does nothing
            loss[k, s, int(n("set/loss_n")[k, s]):] = 0.0
    most = lambda x: [int(v) for v in np.asarray(x).max(axis=0)]
    out += [listed("sections", most(n("set/ap_m")), "of the filters of dispersion, the most of each string"), listed("taps", most(n("set/loss_n")), "of the loss filters")]
    tails = np.cumsum(loss[:, :, ::-1], axis=2)[:, :, ::-1]
    count, first = n("bend/count"), n("bend/first")
    cents, delay = n("bend/cents"), n("bend/delay")
    starts = np.array([[cents[first[k, s]] for s in range(strings)] for k in range(sets)])
    for k in range(sets):
        for s in range(strings):
            c = cents[first[k, s] : first[k, s] + count[k, s]]
            assert np.allclose(np.diff(c), 5.0), "the grid of the bends is not even"
    spacing = 2.0 * n("set/length") * n("set/pitch") / fs
    plain = [n("set/dist"), n("set/nut_gap"), n("set/bridge_gap"), n("set/period"), n("set/ap_m"), n("set/far_delay"), n("set/stretch"), n("set/pitch"), spacing,
             first, count, starts]
    rows = [np.stack(plain, axis=2).astype(float), n("set/torsion"), ap[..., 0], ap[..., 1], loss, tails]
    names = ["torsion", "ap1", "ap2", "loss", "tail"]
    at, places = rows[0].shape[2], {}
    for key, x in zip(names, rows[1:]):
        places[key] = at
        at += x.shape[2]
    out.append("".join(scalar(f"at_{k}", v) for k, v in places.items()))
    table = np.concatenate(rows, axis=2).transpose(1, 0, 2)          # [string, set, value]
    out += [scalar("row", at, "values of a set"), wave("coefficients", table, "[string, set, value]: the values in the order of vs.value")]
    out += [wave("bends", delay, "samples to add to the delay, every 5 cents"), scalar("stops", n("cents").shape[1]),
            wave("cents", n("cents"), "[string, stop]: what puts each stop in tune")]

    bodies = [body(d, prefix, z)]
    if f"muted/{prefix}/body/cv" in d:
        bodies.append(body(d, f"muted/{prefix}", z))
    r = bodies[0][0]
    assert all(b[0] == r for b in bodies)
    out += [scalar("bodies", len(bodies), "1, or 2 with the mute"), scalar("modes", len(bodies[0][1])), scalar("directions", r, "in which the bridge moves")]
    if len(bodies) > 1:
        out.append(scalar("mute_level", float(d["muted/level"])))
    room = 8 * int(np.ceil(len(bodies[0][1]) / 8))       # silent modes at the end, for lanes of the same length
    modal = np.stack([np.pad(b[1], ((0, room - len(b[1])), (0, 0))) for b in bodies])
    out += [scalar("modal_room", room), wave("modal", modal.transpose(2, 0, 1), "[value, body, mode]: a1, a2, b1, b2, pressure of now and of the sample before, shares of the directions"),
            wave("bridge", np.stack([np.concatenate([x.ravel() for x in b[2:]]) for b in bodies]),
                 "[body, value]: shape [port, direction], then [direction, direction] three times and the direct pressure [2, direction]")]
    out.append(scalar("gain", float(d["gain"])))

    if prefix == "strings" and d["kind"].startswith("bowed"):
        width, speed = float(n("bow/width")), np.sqrt(physics[:, 3] / physics[:, 4])
        half = 0.5 * width * fs / speed
        most_groups = []
        for s in range(strings):
            shares = n("set/hair_share")[:, s]
            centre = shares.shape[1] // 2
            for k in range(sets):
                o = np.arange(shares.shape[1]) - centre
                h = max(half[s], 0.5)
                w = np.maximum(0, np.minimum(o + 0.5, h) - np.maximum(o - 0.5, -h))
                w[(o < -n("set/nut_gap")[k, s]) | (o > n("set/bridge_gap")[k, s])] = 0
                assert np.abs(w / w.sum() - shares[k]).max() < 1e-12
            most_groups.append(2 * int(np.ceil(max(half[s], 0.5) + 1) - 1) + 1)      # room for a bow half a sample aside
        out += [listed("hair_half", np.maximum(half, 0.5), "samples, half the width of the hair"), listed("groups", most_groups, "of hairs, one per sample"),
                scalar("hair_centre", n("set/hair_share").shape[2] // 2, "the group under the contact point, in the profile of the hair"),
                scalar("hair_size", len(n("bow/hair"))), scalar("friction_size", len(n("bow/friction"))),
                scalar("hair_stiffness", n("bow/hair_stiffness"), "N/m"), scalar("hair_damping", n("bow/hair_damping"), "kg/s"),
                scalar("grain", n("bow/grain"), "m"), listed("heat", n("bow/heat")), scalar("friction_step", n("bow/friction_step"), "K"),
                wave("friction", n("bow/friction"), "against the temperature of the rosin"), wave("hair", n("bow/hair"), "how rough it is along the hair")]

    owners = n("read_string")
    per = len(owners) // strings
    out += [scalar("pickups", d["circuit/coil"].shape[0] if per else 0), scalar("coils", per, "that hear each string")]
    if per:
        first, w, law, dist = n("set/read_first"), n("set/read_weight"), n("set/read_law"), n("set/dist")
        rows = [np.flatnonzero(owners == s) for s in range(strings)]
        assert all(len(r) == per and (n("read_pickup")[r] == n("read_pickup")[rows[0]]).all() for r in rows)
        order = np.concatenate(rows)                       # coils of the first string, then of the second...
        most = [int(max(np.flatnonzero(w[k, c])[-1] for c in r for k in range(sets))) + 1 for r in rows]
        width = max(most)
        sides, stay = [], np.zeros((len(order), sets, width + 1, 2))
        for nth, c in enumerate(order):
            nw = most[nth // per]
            side = {"nut" if first[k, c] + nw <= 0 else "bridge" if first[k, c] >= 0 else "both" for k in range(sets)}
            sides.append(0 if side == {"bridge"} else 1 if side == {"nut"} else 2)
            for k in range(sets):
                assert dist[k, owners[c]] - first[k, c] <= dist[k, owners[c]] + n("set/nut_gap")[k, owners[c]], "a coil past the nut"
                assert (law[k, c] == law[0, c]).all()
                m = np.arange(nw)
                for old in range(1, nw):                      # what a string held by the finger has put in the window, where no sample has come since
                    ways = ((1.0, m >= old, first[k, c] + m - old >= 0),                  # towards the bridge: +near, then -far beyond the contact
                            (-1.0, m <= nw - 1 - old, first[k, c] + m + old >= 0))        # and back: -near, then +far
                    for z, keep, near in ways:
                        stay[nth, k, old, 0] += z * w[k, c, m[keep & near]].sum()
                        stay[nth, k, old, 1] -= z * w[k, c, m[keep & ~near]].sum()
        out += [listed("coil_pickup", n("read_pickup")[rows[0]], "of the coils of a string"), listed("coil_width", most, "samples, for each string"),
                listed("coil_side", sides, "[string, coil]: 0 between the contact point and the bridge, 1 beyond it, 2 it depends on the stop"),
                listed("coil_law", law[0][order], "[string, coil, 5]: strength, length, radius squared, distance, side"),
                scalar("weights", width),
                wave("coil_first", first[:, order].T, "[string, coil, set]: samples from the contact point towards the bridge"),
                wave("coil_weight", w[:, order, :width].transpose(1, 0, 2), "[string, coil, set, sample]"),
                wave("coil_held", stay, "[string, coil, set, sample + 1, 2]: what a string that was held has in the window so many samples later, under the contact point and beyond")]
        out += circuit(d)
    out += player(d, n, prefix == "strings" and d["kind"].startswith("bowed"))
    write(name, out, f"{strings} strings, {len(bodies[0][1])} modes, {r} directions, {at} values a set")


def main():
    folder = Path(sys.argv[1]) / "instruments"
    for name in sys.argv[2:] or PROGRAMS:
        source, prefix = PROGRAMS[name]
        d = load((HERE / "build/light" if source.endswith("_light") else folder) / f"{source}.vsinst")
        board(name, d) if prefix == "board" else program(name, d, prefix)
        if name == source:
            hands(d, HERE / "instruments" / f"{name}.vsinst")


if __name__ == "__main__":
    main()
