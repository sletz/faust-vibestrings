# Faust VibeStrings

Twelve physically modelled string instruments, bowed, plucked and electric, as a Faust library, a plugin and a web page.
No sample is played: every string is computed, with the finger, the pick or the bow that moves it, the body or the
pickups that make it heard, and the hall around it.

This is the Faust port of [VibeStrings](https://github.com/pemaceelectro-cmd/vibestrings) by Pemace Electro (C++ and
Python, GPL-3.0), version 0.4.0, at the commit of [`reference/UPSTREAM_COMMIT`](reference/UPSTREAM_COMMIT). The strings,
the bodies, the pickups, the circuits and the halls are Faust; in the plugin and on the page, the hands that choose a string, a
finger and a bow stroke are those of the original, in C++.

**[Play it in the browser](https://sletz.github.io/faust-vibestrings/)** ·
**[Download the plugin](https://github.com/sletz/faust-vibestrings/releases/latest)** ·
**[Documentation of the library, with its diagrams](docs/vibestrings.md)** ·
**[How the port was made and what differs](docs/port.md)** ·
**[Compared with faust-violin](docs/faust-violin.md)**

![The plugin: the violin plays its demo, its four strings, the finger and the bow drawn as they move](docs/images/plugin.jpg)

*The plugin (iPlug2), playing the theme of Paganini's Caprice 24 on the violin.*

![The web page: the same instruments and the same settings](docs/images/web.jpg)

*The web page: the same programs compiled to WebAssembly.*

## What is in it

| | |
| --- | --- |
| [`dsp/vibestrings.lib`](dsp/vibestrings.lib) | the library, prefix `vs`: plucked, electric and bowed strings, bodies, pickups, circuit, players |
| `dsp/violin.dsp` … `dsp/fretless_bass.dsp` | sixteen instruments to play in any Faust host: the twelve, and the pizzicato of the four bowed ones |
| `dsp/violin.lib` … `dsp/fretless_bass.lib` | their numbers, written by [`scripts/gen_instruments.py`](scripts/gen_instruments.py) from the files of VibeStrings |
| `dsp/*_host.dsp`, `dsp/host.lib` | the programs that the plugin and the page host |
| [`dsp/room.dsp`](dsp/room.dsp), `dsp/roomreverb.lib` | four halls and seven microphone arrays, on the library of [Faust VibeReverb](https://github.com/sletz/faust-vibereverb), copied at the commit of [`libs.lock`](libs.lock) |
| [`instruments/`](instruments) | the files of the twelve instruments, as VibeStrings has them |
| [`plugin/`](plugin) | the host and the iPlug2 plugin: standalone, VST3, CLAP, Audio Unit |
| [`web/`](web) | the page and its AudioWorklet |

| Instrument | Played with | Heard through |
| --- | --- | --- |
| Violin, viola, cello, double bass | bow, fingers, light finger; mute | body and bridge |
| Classical guitar, folk guitar | fingers, pick | body and bridge |
| Electric guitar, single coils | pick, fingers | three pickups, volume, tone |
| Electric guitar, humbuckers | pick, fingers | two pickups, volume, tone |
| Electric bass, split coil | fingers, pick | one split pickup, volume, tone |
| Electric bass, two coils | fingers, pick | two pickups blended, tone |
| Electric bass, slap | thumb, and a finger that pops the high strings | two pickups blended, tone |
| Electric bass, fretless | fingers | two pickups blended, tone |

A string is a pair of delay lines on each side of the contact point, on two axes, with the stiffness and the losses of
the real one. A finger or a pick is a spring that slips off; a bow is several groups of hairs that stick and slip on
warm rosin. The energy of the string raises its pitch. All the strings meet at the bridge with the modes of the body,
in one system solved at each sample: a string that is not played rings with the others.

The strings of the slapped and of the fretless bass really hit the wood and the frets, which delay lines cannot do. Each
one is a row of 79 to 318 points, computed one after the other, with the board under them. They cost much more
([how much](#what-it-costs)), and the page plays them in a [lighter version](docs/port.md#the-two-basses-of-the-page).

## The library

```faust
import("stdfaust.lib");
vs = library("vibestrings.lib");

// a violin: key, velocity, gate, place of the bow, vibrato
process = vs.bowed_ui(library("violin.lib"));
```

The strings need [faust-rs](https://github.com/grame-cncm/faust-rs): their contact runs in `ondemand`. The pickups and
the circuit also compile with the C++ `faust`. The programs run at the rate of their numbers: 96 kHz, 48 kHz for the
two acoustic guitars. Every function is documented in [docs/vibestrings.md](docs/vibestrings.md); `make check-lib` compiles
and runs what the documentation shows.

## The plugin

Install it from the [releases](https://github.com/sletz/faust-vibestrings/releases), for macOS (Apple silicon and
Intel) and Windows. The binaries are **not notarized** by Apple: on macOS, run this on the unpacked folder first.

```sh
xattr -dr com.apple.quarantine "Faust VibeStrings"
```

Then copy the plugins you use into the folders of `~/Library/Audio/Plug-Ins` (`Components`, `VST3`, `CLAP`), or
open the application.

- **MIDI**: the keys below the instrument (C2 to G2 for the violin) choose the articulation. Controller 1 is the
  dynamics, 74 the place of the bow, 76 and 77 the rate and the depth of the vibrato, 7 the volume, 64 the pedal.
- **Window**: the strings show the finger, the motion and the bow; a click on a string plays it there. The keys, the
  articulations and the knobs answer the mouse; *Demo* plays a phrase of the instrument.
- It runs at the rate of the instrument and converts to the rate of the session.

To build it, with `faust-rs`, the headers of `faust`, CMake and a C++20 compiler:

```sh
make iplug2     # iPlug2 and the VST3 and CLAP SDKs, at pinned versions, in build/iPlug2
make plugin     # build/plugin/out/FaustVibeStrings.{app,vst3,clap,component}; installs nothing
```

[The workflow](.github/workflows/plugins.yml) builds the same on GitHub, runs Steinberg's validator and `auval` on
the macOS plugins, and publishes a release for each tag `vX.Y.Z`.

## The web page

`make web-serve` serves it on <http://127.0.0.1:8091/web/>; the compiled programs are in the repository. It plays from
the mouse, a touch screen, the computer keyboard, or a MIDI keyboard once *MIDI* is clicked (Chrome, Edge, Firefox).

## Checked against the original

`make parity` compiles VibeStrings from its own sources, gives both the same gestures and subtracts the two sounds.

| | The difference with the original |
| --- | --- |
| Plucked strings, note by note | -77 dB at worst, -210 dB on an open string |
| Bowed strings, the first 10 ms | -89 dB at worst, where the original is as far from itself, but for a bow that glides ([why](docs/port.md#what-differs)) |
| Whole phrases, plucked | within 0.03 dB of level and 0.2 cent, but for two harmonics (2.3 and 4.5 cents) |
| Whole phrases, bowed | half of the notes within 0.01 dB and 0.1 cent; single notes up to 2.8 dB and 15 cents, and 193 cents on one harmonic of the double bass |
| Circuit of the electric instruments | 0.14 dB up to 6 kHz, 1.5 dB at 15 kHz |
| Programs in Faust alone against the C++ hands | -151 dB for the slapped bass, -227 dB for the other plucked strings, -55 dB bowed |
| Page against plugin | -76 dB at worst, except the cello, whose level stays within 0.01 dB; the two basses of the page have [strings of their own](docs/port.md#the-two-basses-of-the-page) |

Hair that sticks and slips is chaotic: two computations that differ in their last bit drift apart, and the original
differs from itself as much when it is played a little harder. [docs/port.md](docs/port.md) says how this was measured.
The reference is the original with three corrections, described there too: without them, its double bass plays with
delay lines too short for its lowest notes, and changes by up to 7 dB.

`make check-robust` runs [faustcheck](https://github.com/grame-cncm/faustcheck) on the sixteen instruments: controls at
their bounds and jumping between them, clicks, second `init`, one minute held, single against double precision, pitch.
The deviations accepted are in `tests/*-baseline.json`, each with its reason.

## What it costs

The share of one core of an Apple M5, open strings held, without the hall, which adds about 0.08:

| | Plugin | Web page |
| --- | ---: | ---: |
| Classical guitar to double bass | 0.03 to 0.20 | |
| Slapped or fretless bass, one string rings | 0.27 | 0.35 |
| two strings | 0.5 | 0.5 |
| four strings | 1.0 | 0.85 |

**Four strings of the slapped or of the fretless bass that ring together take a whole core of the plugin**: let the others
be damped, as a bass player does, or expect clicks on a slower computer. VibeStrings, in C++, takes 0.18, 0.35 and 0.64 on
one core, and can share its strings between two. A string that is silent costs nothing. The page computes the strings of
these two basses at 48 kHz instead of 96: at 96 kHz it would need 2.1 cores for four strings.

## Not ported

- Of the instruments of VibeStrings: the grand piano, the harpsichord, the guitar with a sustainer, and the ensembles
  (sections of several players).
- Its numbered players, each with a body, a bow and a tuning a little different from those of the file. The port plays the
  player that VibeStrings calls "As in the file".
- Its own code for the hall, replaced by that of Faust VibeReverb.
- Its editor, its document format and its Python tools: `scripts/gen_instruments.py` reads its instrument files.

The window and the page are new.

## License

GPL-3.0-only, as the original: see [LICENSE](LICENSE), and [NOTICE](NOTICE) for who wrote what and for the patents that
the author of VibeStrings knows of. The instruments and their models are the work of Pemace Electro.
