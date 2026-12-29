#!/usr/bin/env python3
"""Writes a copy of the kernel of VibeStrings whose tension is the sum over the last period, for tests/compare_strings.cpp.

    true_window.py ENGINE OUT

The original keeps the squared waves in a ring of one period. When a finger moves and the period changes, the ring is not put in order again:
for one period the sum is not the one of the last samples. The port sums the last period always. And its lines are just long enough for a
note at rest: when a finger lands far above, the first samples that it reads can be past what was moved with the waves. And it
stops looking for the force of the hair at 1e-10, which the string makes larger from one turn to the next: here at 1e-15. With this copy, both
can be compared to the last bit. SPDX-License-Identifier: GPL-3.0-only
"""
import sys
from pathlib import Path

engine, out = Path(sys.argv[1]), Path(sys.argv[2])


def patched(name, pairs):
    text = (engine / name).read_text()
    for old, new in pairs:
        assert text.count(old) == 1, (name, old, text.count(old))
        text = text.replace(old, new)
    (out / name).write_text(text)


def body(name, function):
    """The text of a function of a header."""
    text = (engine / name).read_text()
    at = text.index(function)
    return text[at:text.index("\n}\n", at) + 3]


RING = 8192
EXACT = body("Contact.h", "inline Solved solveBow(").replace("solveBow", "solveBowExactly").replace("1e-10", "1e-15")
patched("StringKernel.cpp", [
    ("  layout = given;\n", f"  layout = given;\n  layout.squareSize = {RING};\n"),
    ("  if (turn == 0) {", "  if (false) {"),
    ("  x.squareSum += wave - x.square[turn];\n  x.square[turn] = wave;\n",
     f"  x.square[at_(step)] = wave;\n  x.squareSum = 0.0;\n  for (int m = 0; m < p.period; ++m) x.squareSum += x.square[at_(step - m)];\n"),
    ("solveBow(", "solveBowExactly("),
    ("void lagrange5(", EXACT + f"\nint at_(long long step) {{ return static_cast<int>(((step % {RING}) + {RING}) % {RING}); }}\n\nvoid lagrange5("),
])
patched("Strings.cpp", [
    ('  layout.lineSize = static_cast<int>(number("line_size"));\n', '  layout.lineSize = static_cast<int>(number("line_size")) + 1024;\n'),
    ("  for (int m = 0; m < after.period; ++m) x.squareSum += x.square[m];\n",
     f"  for (int m = 0; m < after.period; ++m) x.squareSum += x.square[static_cast<std::size_t>((((kernel_.position - 1 - m) % {RING}) + {RING}) % {RING})];\n"),
])
