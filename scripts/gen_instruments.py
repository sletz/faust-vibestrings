#!/usr/bin/env python3
"""Writes dsp/<instrument>.lib, the numbers of the strings, and instruments/<instrument>.vsinst, those of the hands, from the .vsinst files
of VibeStrings.

    gen_instruments.py VIBESTRINGS [name ...]

VIBESTRINGS: a checkout of VibeStrings at the commit of reference/UPSTREAM_COMMIT. Needs numpy.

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
}


# What the strings of the engine have in dsp/, and the filters of the resampler, which it can compute
STRINGS = re.compile(r"(^|/)(body/.*|set/(ap_|loss|torsion|hair_share|far_delay|stretch|read_).*|bow/.*|resample/.*|read_(string|pickup)|line_size|square_size|axes)$")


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


def program(name, d, prefix):
    n = lambda k: d[f"{prefix}/{k}"]
    physics, fs = n("physics"), float(n("fs"))
    strings, z = len(physics), physics[:, 2]
    sets, step = len(n("first_stop")), int(n("stops_per_set"))
    out = [f"// {d['name']}{', plucked' if prefix.startswith('pizz') else ''}: the numbers of VibeStrings for vibestrings.lib.\n"
           "// Written by scripts/gen_instruments.py: do not edit. SPDX-License-Identifier: GPL-3.0-only\n\n"]
    out += [scalar("rate", fs, "Hz, the sample rate of these numbers"), scalar("strings", strings), scalar("sets", sets, "of coefficients, along each string"),
            scalar("step", step, "semitones of a set")]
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
        c = lambda k: d[f"circuit/{k}"]
        out += [listed("coil_resistance", c("coil")[:, 0], "ohm"), listed("coil_inductance", c("coil")[:, 1], "H"),
                listed("coil_capacitance", c("coil")[:, 2], "F"), listed("coil_eddy", c("coil")[:, 3], "ohm"), scalar("volume_pot", c("volume_pot"), "ohm"),
                scalar("tone_pot", c("tone_pot"), "ohm"), scalar("tone_capacitor", c("tone_capacitor"), "F"), scalar("blend_pot", c("blend_pot"), "ohm, 0: none"),
                scalar("cable", c("cable"), "F"), scalar("amplifier", c("amplifier"), "ohm")]
        places = c("position_selected")
        usual = [k for k, x in enumerate(places) if (x == c("selected")).all()]
        out += [scalar("positions", len(places), "of the switch: " + ", ".join(c("positions").split("\n"))), scalar("usual_position", usual[0]),
                wave("position_pickups", places, "[position, pickup]: 1 if it is heard")]
    out += player(d, n, prefix == "strings" and d["kind"].startswith("bowed"))
    path = HERE / "dsp" / f"{name}.lib"
    path.write_text("".join(out))
    print(f"{path.name}: {path.stat().st_size // 1024} kB, {strings} strings, {len(bodies[0][1])} modes, {r} directions, {at} values a set")


def main():
    folder = Path(sys.argv[1]) / "instruments"
    for name in sys.argv[2:] or PROGRAMS:
        source, prefix = PROGRAMS[name]
        d = load(folder / f"{source}.vsinst")
        program(name, d, prefix)
        if name == source:
            hands(d, HERE / "instruments" / f"{name}.vsinst")


if __name__ == "__main__":
    main()
