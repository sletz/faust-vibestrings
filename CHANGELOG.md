# Changes

## 0.5.0

The first version of the Faust port of [VibeStrings](https://github.com/pemaceelectro-cmd/vibestrings).

- Ten instruments: violin, viola, cello and double bass, bowed and plucked, with their mute; classical and folk guitars;
  two electric guitars and two electric basses, with their pickups and their circuit.
- The strings, the bodies, the pickups, the circuit and the halls are Faust programs on `dsp/vibestrings.lib` and
  `dsp/roomreverb.lib`; the hands are those of VibeStrings, in C++.
- Fourteen programs play alone, in Faust only: the ten instruments, and the pizzicato of the four bowed ones.
- The iPlug2 plugin and the web page play the same host, `plugin/StringsHost.h`.
- `make parity` compares every part with VibeStrings (docs/port.md); docs/faust-violin.md compares the bowed instruments
  with those of faust-violin.
