# Faust VibeStrings

Ten physically modelled string instruments, bowed, plucked and electric, as a Faust library, a plugin and a web page.
No sample is played: every string is computed, with the finger, the pick or the bow that moves it, the body or the
pickups that make it heard, and the hall around it.

This is the Faust port of [VibeStrings](https://github.com/pemaceelectro-cmd/vibestrings) by Pemace Electro (C++ and
Python, GPL-3.0), at the commit of [`reference/UPSTREAM_COMMIT`](reference/UPSTREAM_COMMIT). The strings, the bodies,
the pickups, the circuits and the halls are Faust; in the plugin and on the page, the hands that choose a string, a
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
| `dsp/violin.dsp` … `dsp/two_coil_bass.dsp` | fourteen instruments to play in any Faust host: the ten, and the pizzicato of the four bowed ones |
| `dsp/violin.lib` … `dsp/two_coil_bass.lib` | their numbers, written by [`scripts/gen_instruments.py`](scripts/gen_instruments.py) from the files of VibeStrings |
| `dsp/*_host.dsp`, `dsp/host.lib` | the programs that the plugin and the page host |
| [`dsp/room.dsp`](dsp/room.dsp), `dsp/roomreverb.lib` | four halls and seven microphone arrays, on the library of [Faust VibeReverb](https://github.com/sletz/faust-vibereverb) |
| [`instruments/`](instruments) | the files of the ten instruments, as VibeStrings has them |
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

A string is a pair of delay lines on each side of the contact point, on two axes, with the stiffness and the losses of
the real one. A finger or a pick is a spring that slips off; a bow is several groups of hairs that stick and slip on
warm rosin. The energy of the string raises its pitch. All the strings meet at the bridge with the modes of the body,
in one system solved at each sample: a string that is not played rings with the others.

## The library

```faust
import("stdfaust.lib");
vs = library("vibestrings.lib");

// a violin: key, velocity, gate, place of the bow, vibrato
process = vs.bowed_ui(library("violin.lib"));
```

The strings need [faust-rs](https://github.com/grame-cncm/faust-rs): their contact runs in `ondemand`. The pickups and
the circuit also compile with the C++ `faust`. The programs run at the rate of their numbers: 96 kHz, 48 kHz for the
classical guitar. Every function is documented in [docs/vibestrings.md](docs/vibestrings.md); `make check-lib` compiles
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

`make web-serve` serves it on <http://127.0.0.1:8090/web/>; the compiled programs are in the repository. It plays from
the mouse, a touch screen, the computer keyboard, or a MIDI keyboard once *MIDI* is clicked (Chrome, Edge, Firefox).

## Checked against the original

`make parity` compiles VibeStrings from its own sources, gives both the same gestures and subtracts the two sounds.

| | The difference with the original |
| --- | --- |
| Plucked strings, note by note | -77 dB at worst, -210 dB on an open string |
| Bowed strings, the first 10 ms | -93 dB at worst, but for a bow that glides ([why](docs/port.md#what-differs)) |
| Whole phrases, plucked | within 0.03 dB of level and 0.1 cent, 4.5 cents on one note |
| Whole phrases, bowed | half of the notes within 0.02 dB and 0.1 cent; single notes up to 1.7 dB and 62 cents |
| Circuit of the electric instruments | 0.14 dB up to 6 kHz, 1.5 dB at 15 kHz |
| Programs in Faust alone against the C++ hands | -234 dB plucked, -70 dB bowed |
| Page against plugin | -76 dB at worst, except the violin and the cello, whose level stays within 0.02 dB |

Hair that sticks and slips is chaotic: two computations that differ in their last bit drift apart, and the original
differs from itself as much when it is played a little harder. [docs/port.md](docs/port.md) says how this was measured.
The reference is the original with three corrections, described there too: without them, its double bass plays with
delay lines too short for its lowest notes, and changes by up to 7 dB.

On one core of an Apple M5, without the hall, the plugin's engine takes 0.03 (classical guitar) to 0.16 (double bass)
of the time it plays; the hall adds about 0.08.

`make check-robust` runs [faustcheck](https://github.com/grame-cncm/faustcheck) on the fourteen instruments: controls at
their bounds and jumping between them, clicks, second `init`, one minute held, single against double precision, pitch.
The deviations accepted are in `tests/*-baseline.json`, each with its reason.

## Not ported

- Of the instruments of VibeStrings: the grand piano, the harpsichord, the fretless and the slap bass, the guitar with a
  sustainer, and the ensembles (sections of several players).
- Its own code for the hall, replaced by that of Faust VibeReverb.
- Its editor, its document format and its Python tools: `scripts/gen_instruments.py` reads its instrument files.

The window and the page are new.

## License

GPL-3.0-only, as the original: see [LICENSE](LICENSE), and [NOTICE](NOTICE) for who wrote what and for the patents that
the author of VibeStrings knows of. The instruments and their models are the work of Pemace Electro.
