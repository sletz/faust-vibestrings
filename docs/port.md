# The port

What of VibeStrings became Faust, how the two were compared, and what differs. The original is VibeStrings 0.4.0, at the commit of
[`reference/UPSTREAM_COMMIT`](../reference/UPSTREAM_COMMIT).

## What became Faust

| VibeStrings, C++ | Here |
| --- | --- |
| `StringKernel.cpp`: delay lines, dispersion, losses, tension, light finger, pickups | `plucked`, `electric`, `bowed` and `pickupFlux` of [`vibestrings.lib`](../dsp/vibestrings.lib) |
| `BoardKernel.cpp`: a string that hits its fingerboard or its frets, point by point | `fretboard`, and `electric` on it |
| `Contact.h`: finger, pick, hair of the bow | the same functions; the contact is solved in `ondemand`, only while there is one |
| the modes of the body and the bridge | `bodyModes`, and the bridge inside `plucked` and `bowed` |
| `Electrics.h`: the circuit of the guitar | `guitarCircuit`, with `wdmodels.lib` |
| its hall | [`dsp/room.dsp`](../dsp/room.dsp), with the library of Faust VibeReverb |
| `Strings.cpp`: the state of the strings | [`plugin/FaustStrings.cpp`](../plugin/FaustStrings.cpp), which gives the same calls to the Faust programs |
| `Hand.cpp`, `Plucked.cpp`, `Bowed.cpp`, `Engine.cpp`, `Midi.h`: which string, which finger, which stroke | adapted copies, in [`plugin/third_party/vibestrings`](../plugin/third_party/vibestrings) |
| `*.vsinst`: the numbers of the instruments | the same files in [`instruments/`](../instruments), and the libraries `dsp/<instrument>.lib` made from them |

The hands decide a few times a second: they stay in C++. A smaller hand is also written in Faust (`keyPlucks`,
`bowedPlayer`, `pluckedPlayer`, `electricPlayer`) for the sixteen programs that play alone. It plays one note at a time,
on the highest string that has it, while the others ring; arco or pizzicato, with a regular vibrato. A new key in the same
stroke is a slur, as with arco legato; the original draws the times and the shares of each slur, this hand has the usual
ones.

## How it was compared

`make parity VIBESTRINGS=DIR` compiles the original from its own sources and runs seven comparisons. Each fails when a
figure passes its bound.

| Target | What it does |
| --- | --- |
| `parity-strings` | the calls of the plucked strings one by one (pluck, bend, new stop, hammered stop, damping, harmonic): the two sounds are subtracted |
| `parity-bow` | the same for the bow, in the first 10 ms |
| `parity-circuit` | the response of the circuit from 50 Hz to 15 kHz, for several positions of the knobs |
| `parity-notes` | a phrase of every instrument, by the same hands, with slurs for the bowed ones: level, octave bands and pitch of each note |
| `parity-players` | the programs in Faust alone against the hands in C++; their slurs, against hands that do not draw theirs |
| `parity-room` | the halls: reverberation time and level |
| `parity-page` | the page (WebAssembly) against the plugin: the phrase of each instrument, in its hall |

Bowed strings are compared sample by sample for a short time only. Hair that sticks and slips is chaotic: a difference in
the last bit grows until the two sounds, both right, no longer coincide. What a difference is worth is measured by the
original against itself, played with a velocity of 101 instead of 100:

| Largest change on one note of the phrases | Port against original | Original against itself |
| --- | ---: | ---: |
| Bowed: level | 2.8 dB | 4.9 dB |
| Bowed: one octave band | 10 dB | 11 dB |
| Bowed: pitch | 193 cents | 60 cents |
| Plucked: level | 0.03 dB | 0.4 dB |
| Plucked: one octave band | 0.12 dB | 0.3 dB |
| Plucked: pitch | 4.5 cents | 270 cents |
| Slapped and fretless basses: level | 0.01 dB | 14 dB |
| Slapped and fretless basses: one octave band | 0.04 dB | 20 dB |
| Slapped and fretless basses: pitch | 2.3 cents | 187 cents |

Half of the notes of every instrument are within 0.01 dB, 0.04 dB and 0.1 cent of the original. The 193 cents are those of
one note, a harmonic of the double bass under the bow, whose pitch is unsteady: it moves by 60 cents when the original is
played a little harder. The next notes in this column are at 15 cents, a slur of the double bass, and 14, a harmonic.

`parity-bow` also gives the bow of the original one part in 10^14 more force, and prints how far this moves it. In the
least steady passage, just after a finger lands two semitones higher on the violin, it moves by -91 dB in 10 ms, and the
port differs by -89 dB. Everywhere else the first 10 ms agree to -102 dB, slurs to -126 dB, but for the bow that glides
(below). The bound is -80 dB, or 6 dB more than what the original does to itself when this is larger: with the hair of
VibeStrings 0.2.0, one passage of the violin moved by -76 dB, and the port by -73 dB.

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

## Strings above a fingerboard

A slapped string and that of a fretless bass hit the wood and the frets, anywhere along their length. `BoardKernel.cpp`
computes them as a row of 79 to 318 points, on two axes, which the port follows point by point (`fretboard`):

- An `ondemand` block turns once for each point and 6 times more, inside one sample. The points of now and of the last two
  samples are in delay lines of that block, read a fixed number of turns back; the stages that come one after the other in
  the original (the string, the finger or the thumb, the board and the frets, the pickups) run side by side, each one point
  behind the one before.
- What is the same for every point is worked out once a sample, in an outer `ondemand` block, and what is rare (a new stop,
  a contact) in inner ones.
- A string that its pickups have not heard for 2048 samples sleeps until its next note.

The two strings are the same to -196 dB (fretless) and -114 dB (slapped) after all the calls of `parity-strings`. The port
takes 1.5 times the time of the original on one core: 31 cycles for a point of the string.

## The two basses of the page

In WebAssembly the same strings take twice as long, and a browser could not play two of them together. The page has the
instruments `slap_bass_light` and `fretless_bass_light`: their strings are computed at 48 kHz, with 47 to 217 points, for a
third of the work. [`scripts/light_basses.py`](../scripts/light_basses.py) makes them with the code by which VibeStrings
chooses its points and its losses, after it has found the files of VibeStrings again at 96 kHz. `parity-strings` compares
them with VibeStrings playing the same strings at 48 kHz: -67 dB at worst, -187 dB for the fretless bass.

Against the whole basses, half of the notes of `parity-notes` are within:

| | Level | Pitch | Octave bands up to 500 Hz | from 1 to 8 kHz |
| --- | ---: | ---: | ---: | ---: |
| Fretless | 0.2 dB | 2 cents | 0.4 dB | 2.4 to 6.4 dB |
| Slapped | 0.4 dB | 5 cents | 1.1 to 2.7 dB | 1.6 to 3.3 dB |

The original slapped bass, played a little harder, differs from itself by 1.9 dB in one of its bands. The harmonics lose
more: those of the fretless bass, 27 dB under its other notes in the original, are 10 to 15 dB weaker still.

## What differs

- **A bow that goes to another place glides there.** The contact point of a sounding string moves from one place to the
  other; in the original it jumps. When the stop rises by 14 semitones under the bow, the first 10 ms differ (-8 dB at
  worst); for smaller intervals they do not.
- **The circuit** is made of wave digital elements, by the trapezoidal rule at the rate of the strings (96 kHz); the
  original has its exact response. The two are within 0.14 dB up to 6 kHz; the port is 0.45 dB lower at most at 10 kHz,
  1.5 dB at 15 kHz. In exchange, the knobs move without computing anything again.
- **The pickups** hear the string one sample late, and their weights are right at once after a change of position.
- **Two events on one string closer than the length of its line**: the string follows the last one only.
- **The bow of the player in Faust** turns at every new stroke. The hands keep its direction when they come back to the same
  string less than 0.2 s after they left it.
- **The halls** are those of Faust VibeReverb, with the dimensions, the materials and the microphones of the original. The
  reverberation times are within 7 %; the levels are equal at 500 Hz and within 2 dB in the other bands.
- **The rate** is that of the numbers of each instrument: 96 kHz, or 48 kHz for the acoustic guitars and the two basses of the page. The hosts
  convert.

## What the tests found in the port

Corrected before the first version, and still tested:

- The pickup selector clicked, 32 to 34 dB above the sound around it, where the original stays under 3 dB. Its resistance
  now moves by decades, in 10 ms, and it is as quiet as the original's (`faustcheck clicks`).
- The bow of the players in Faust turned one sample too early (`parity-players`).
- A constant bow force of exactly 0 divided by 0.
- Once a string above a fingerboard slept, the circuit went on for ever with subnormal numbers (`faustcheck long`).
