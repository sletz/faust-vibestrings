#!/usr/bin/env python3
"""Writes the C++ that gives the engine its instruments.

    embed_instruments.py OUT NAME [NAME ...]

The numbers of the hands (instruments/NAME.vsinst) as bytes, in the order of the arguments, and the function that makes the Faust
program of each instrument; the bowed ones have a second one, for the strings plucked with a finger (generated/NAME_pizz_dsp.h).
Then the phrase that shows each of them (music/phrases.txt); that of NAME_light is the one of NAME.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent


def phrases():
    """title and notes (start and length in seconds, key, velocity) of each instrument."""
    out, name = {}, None
    for line in (HERE / "music/phrases.txt").read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        if "|" in line:
            name, title, tempo = (x.strip() for x in line.split("|"))
            beat = 60 / float(tempo)
            out[name] = (title, [])
            continue
        at, velocity, held = 0.0, 90, 0.95
        for word in line.split():
            if word[0] in "!~":
                velocity, held = (int(word[1:]), held) if word[0] == "!" else (velocity, float(word[1:]))
                continue
            keys, beats = word.split(":")
            for key in () if keys == "-" else keys.split("+"):
                letter, sharp, octave = re.fullmatch(r"([A-G])([#b]?)(\d)", key).groups()
                number = 12 * (int(octave) + 1) + dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)[letter] + {"": 0, "#": 1, "b": -1}[sharp]
                out[name][1].append((at * beat, held * float(beats) * beat, number, velocity))
            at += float(beats)
    return out


def main():
    out, names = Path(sys.argv[1]), sys.argv[2:]
    programs = [n + p for n in names for p in ("", "_pizz") if (HERE / "dsp" / f"{n}{p}_host.dsp").exists()]
    text = ['// Written by scripts/embed_instruments.py: do not edit.\n#include "FaustStrings.h"\n#include "Instruments.h"\n#include "StringsHost.h"\n#include "programs.h"\n\n']
    text += [f"namespace faustvibestrings {{ std::unique_ptr<::dsp> new_{p}(); }}\n" for p in programs]
    text += ["\nnamespace vibestrings {\n\nstd::unique_ptr<::dsp> makeProgram(const std::string& instrument, bool pizzicato) {\n",
             '  const std::string name = instrument + (pizzicato ? "_pizz" : "");\n']
    text += [f'  if (name == "{p}") return faustvibestrings::new_{p}();\n' for p in programs]
    text += ["  return nullptr;\n}\n\n}  // namespace vibestrings\n\nnamespace faustvibestrings {\n\n"]
    for n in names:
        data = (HERE / "instruments" / f"{n}.vsinst").read_bytes()
        words = [f"0x{int.from_bytes(data[i:i + 8], 'little'):x}u" for i in range(0, len(data), 8)]
        rows = [",".join(words[i:i + 10]) + ",\n" for i in range(0, len(words), 10)]
        text += [f"static const unsigned long long k_{n}[] = {{\n", *rows, "};\n"]
    text += ["\nconst std::vector<Embedded>& embedded() {\n  static const std::vector<Embedded> all = {\n"]
    text += [f'    {{"{n}", k_{n}, {(HERE / "instruments" / f"{n}.vsinst").stat().st_size}}},\n' for n in names]
    text += ["  };\n  return all;\n}\n\n"]
    music = {n: x for name, x in phrases().items() for n in (name, f"{name}_light")}
    for n in names:
        notes = [f"{{{a:.4f}, {b:.4f}, {k}, {v}}}" for a, b, k, v in sorted(music[n][1])]
        text.append(f"static const Note n_{n}[] = {{{', '.join(notes)}}};\n")
    text += ["\nconst Phrase& phrase(int instrument) {\n  static const Phrase all[] = {\n"]
    text += [f'    {{"{music[n][0]}", n_{n}, {len(music[n][1])}}},\n' for n in names]
    text += ["  };\n  return all[instrument];\n}\n\n}  // namespace faustvibestrings\n"]
    out.write_text("".join(text))


if __name__ == "__main__":
    main()
