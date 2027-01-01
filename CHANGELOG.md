# Changes

## 0.7.0

Follows VibeStrings 0.4.0.

- **Slurs of the bowed instruments** sound less like a synthesizer. The vibrato goes on across a slur instead of starting again on each note, the finger
  glides to a near stop, the bow gives a little while it moves, and rolls over from one string to the next. No two slurs are alike.
- The instruments that play alone in Faust (`bowedPlayer`, `bowed_ui`, `dsp/violin.dsp` and the others) have the same slurs, all with their usual
  times. Their notes that start while another string still rings, and those slurred to another string, now also follow the hands of the plugin.
- **Cello**: a new balance of its body, deeper and less metallic.
- **Noise of the bow**: a rougher hair on the violin, the viola, the cello and the double bass, set by VibeStrings on recorded notes.
- Not followed: the numbered players of VibeStrings 0.3.0, each with an instrument of their own. This port plays the instrument of the file.
- `make parity` also compares slurs: of the strings alone, of whole phrases, and of the players in Faust.

## 0.6.0

- Two more basses, whose strings really hit the fingerboard: slapped and fretless. Their strings are computed point by point
  by a new function of the library, `fretboard`; they follow VibeStrings to -114 dB at worst. One string that rings takes
  0.27 of a core of an Apple M5, four strings a whole core.
- The page plays these two basses with strings at 48 kHz, a third of the work, a little different in the treble
  (docs/port.md).
- An instrument sets the levels of its own pickups when it is chosen, and no frets are drawn on a string that has none.
- Follows VibeStrings 0.2.0: brighter pizzicati of the violin family, a brighter folk guitar, and bodies of the bowed
  instruments that radiate up to 14 kHz, with 329 modes (violin, viola), 555 (cello) and 749 (double bass) instead of
  206 to 588. The bowed instruments take 20 to 40 % more time. The other instruments do not change.
- `parity-bow` accepts, in a passage where the original is less steady than the bound of -80 dB, what the original does
  to itself, and 6 dB more (docs/port.md).
- **Audio Unit**: it announces its version to the host. It said 1.0.0 whatever the version. If an older copy stays in another plug-in
  folder, delete it: it announces a higher number.
- The Windows build no longer fails when the VST3 and the CLAP are linked at the same time.
- The page has a link to the source, the library and the plugin.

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
