# The port

What of VibeStrings became Faust, how the two were compared, and what differs. The commit of the original is that of
[`reference/UPSTREAM_COMMIT`](../reference/UPSTREAM_COMMIT).

## What became Faust

| VibeStrings, C++ | Here |
| --- | --- |
| `StringKernel.cpp`: delay lines, dispersion, losses, tension, light finger, pickups | `plucked`, `electric`, `bowed` and `pickupFlux` of [`vibestrings.lib`](../dsp/vibestrings.lib) |
| `Contact.h`: finger, pick, hair of the bow | the same functions; the contact is solved in `ondemand`, only while there is one |
| the modes of the body and the bridge | `bodyModes`, and the bridge inside `plucked` and `bowed` |
| `Electrics.h`: the circuit of the guitar | `guitarCircuit`, with `wdmodels.lib` |
| its hall | [`dsp/room.dsp`](../dsp/room.dsp), with the library of Faust VibeReverb |
| `Strings.cpp`: the state of the strings | [`plugin/FaustStrings.cpp`](../plugin/FaustStrings.cpp), which gives the same calls to the Faust programs |
| `Hand.cpp`, `Plucked.cpp`, `Bowed.cpp`, `Engine.cpp`, `Midi.h`: which string, which finger, which stroke | adapted copies, in [`plugin/third_party/vibestrings`](../plugin/third_party/vibestrings) |
| `*.vsinst`: the numbers of the instruments | the same files in [`instruments/`](../instruments), and the libraries `dsp/<instrument>.lib` made from them |

The hands decide a few times a second: they stay in C++. A smaller hand is also written in Faust (`keyPlucks`,
`bowedPlayer`, `pluckedPlayer`, `electricPlayer`) for the fourteen programs that play alone. It plays one note at a time,
on the string that the original would choose, while the others ring; arco sustain or pizzicato, with a regular vibrato.

## How it was compared

`make parity VIBESTRINGS=DIR` compiles the original from its own sources and runs seven comparisons. Each fails when a
figure passes its bound.

| Target | What it does |
| --- | --- |
| `parity-strings` | the calls of the plucked strings one by one (pluck, bend, new stop, hammered stop, damping, harmonic): the two sounds are subtracted |
| `parity-bow` | the same for the bow, in the first 10 ms |
| `parity-circuit` | the response of the circuit from 50 Hz to 15 kHz, for several positions of the knobs |
| `parity-notes` | a phrase of every instrument, by the same hands: level, octave bands and pitch of each note |
| `parity-players` | the programs in Faust alone against the hands in C++ |
| `parity-room` | the halls: reverberation time and level |
| `parity-page` | the page (WebAssembly) against the plugin: the phrase of each instrument, in its hall |

Bowed strings are compared sample by sample for a short time only. Hair that sticks and slips is chaotic: a difference in
the last bit grows until the two sounds, both right, no longer coincide. What a difference is worth is measured by the
original against itself, played with a velocity of 101 instead of 100:

| Largest change on one note of the phrases | Port against original | Original against itself |
| --- | ---: | ---: |
| Bowed: level | 1.7 dB | 3.8 dB |
| Bowed: one octave band | 13 dB | 18 dB |
| Bowed: pitch | 62 cents | 85 cents |
| Plucked: level | 0.03 dB | 0.4 dB |
| Plucked: one octave band | 0.12 dB | 0.3 dB |
| Plucked: pitch | 4.5 cents | 270 cents |

Half of the notes of every instrument are within 0.03 dB, 0.12 dB and 0.2 cent of the original.

## The reference is corrected

[`tests/true_window.py`](../tests/true_window.py) changes three things in the copy of the original that is compared.

1. **The delay lines are longer.** When a finger lands or the bow changes its place, `WaveStrings::change` moves the waves
   to their new place: at most `line_size - dist - 1` samples of the line that goes to the nut. That line can be read
   further than this, and the oldest samples read are then those of the former stop. On the double bass, this is enough to
   send the friction elsewhere from the second note on (1.3 dB of level on an open A after an open E, up to 4 dB in a
   phrase). The violin, the guitars and the split coil bass do not change.
2. **The tension is measured on the last period.** The original keeps the squares of the wave in a ring as long as the
   period. When the period changes, the ring is not put in order: for one period, the sum is not that of the last samples.
   The port always sums the true last period. Without this, the plucked instruments would only agree to -37 dB (split coil
   bass) or -52 dB (classical guitar) after a change of stop.
3. **The force of the hair is solved to 1e-15 instead of 1e-10**, so that this is not what limits the comparison.

The first is a defect of the original, which longer lines correct. The second is hardly heard.

## What differs

- **A bow that goes to another place glides there.** The contact point of a sounding string moves from one place to the
  other; in the original it jumps. When the stop rises by 14 semitones under the bow, the first 10 ms differ (-5 dB at
  worst); for smaller intervals they do not (-93 dB).
- **The circuit** is made of wave digital elements, by the trapezoidal rule at the rate of the strings (96 kHz); the
  original has its exact response. The two are within 0.14 dB up to 6 kHz; the port is 0.45 dB lower at most at 10 kHz,
  1.5 dB at 15 kHz. In exchange, the knobs move without computing anything again.
- **The pickups** hear the string one sample late, and their weights are right at once after a change of position.
- **Two events on one string closer than the length of its line**: the string follows the last one only.
- **The halls** are those of Faust VibeReverb, with the dimensions, the materials and the microphones of the original. The
  reverberation times are within 7 %; the levels are equal at 500 Hz and within 2 dB in the other bands.
- **The rate** is that of the numbers of each instrument, 96 kHz, or 48 kHz for the classical guitar: the hosts convert.

## What the tests found in the port

Corrected before the first version, and still tested:

- The pickup selector clicked, 32 to 34 dB above the sound around it, where the original stays under 3 dB. Its resistance
  now moves by decades, in 10 ms, and it is as quiet as the original's (`faustcheck clicks`).
- The bow of the players in Faust turned one sample too early (`parity-players`).
- A constant bow force of exactly 0 divided by 0.
