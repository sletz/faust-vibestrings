# Compared with faust-violin

[faust-violin](https://github.com/sletz/faust-violin) 0.6.1 is another family of bowed strings in Faust: the port of
Cremona, by Georgi. Its library, its player and its plugin were the example for this project. The two models answer the
same question in different ways.

## The models

| | Faust VibeStrings | faust-violin |
| --- | --- | --- |
| Instruments | violin, viola, cello, double bass; two acoustic guitars, two electric guitars, two electric basses | violin, viola, cello, double bass |
| Excitation | bow, finger, pick, light finger | bow, and a pizzicato |
| Bow | several groups of hairs across its width; rosin that warms up and softens | one point, with Friedlander's construction and its hysteresis |
| String | two axes; a tension that follows the level | one axis |
| Body | 206 to 588 modes, which push the strings in one to three directions | 208 to 235 modes |
| Strings that are not played | ring through the bridge | ring through the bridge |
| Rate | that of its numbers, 96 kHz: the hosts convert | any, with four steps per sample at 44.1 and 48 kHz |
| Player | hands in C++, with their articulations, positions and strokes; a simple one in Faust | in Faust, with slow random movements of the finger and of the bow |
| Room | four halls, seven microphone arrays | a small reverberation |
| License | GPL-3.0-only | AGPL-3.0 |

## The same notes

Each note is held for 2 s without vibrato, brought to the same level, and described by `faustprobe` from 0.5 to 1.9 s
([`tests/compare_violin.py`](../tests/compare_violin.py), `make compare-violin FAUST_VIOLIN=DIR`). The first figure is
Faust VibeStrings, the second faust-violin; the notes are MIDI keys.

| Note | Pitch (cents) | Beside the harmonics (dB) | Centroid (Hz) | Pitch moves by (cents) | Level moves by (dB) | Attack (s) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Violin, 55 | +0.2 / -0.3 | -39 / -21 | 804 / 1398 | 0.06 / 1.6 | 0.01 / 0.5 | 0.17 / 0.08 |
| Violin, 69 | +0.3 / -0.7 | -44 / -36 | 1090 / 784 | 0.03 / 1.2 | 0.04 / 0.8 | 0.11 / 0.10 |
| Violin, 74 | +0.2 / -3.5 | -45 / -30 | 1835 / 2188 | 0.05 / 2.9 | 0.01 / 0.3 | 0.04 / 0.05 |
| Violin, 88 | +0.4 / -4.2 | -43 / -31 | 3100 / 2003 | 0.02 / 2.3 | 0.00 / 0.3 | 0.05 / 0.08 |
| Viola, 48 | +0.7 / -0.6 | -37 / -22 | 592 / 764 | 0.07 / 1.4 | 0.01 / 0.5 | 0.19 / 0.10 |
| Viola, 62 | -0.6 / -1.1 | -36 / -31 | 825 / 939 | 0.06 / 1.1 | 0.01 / 1.0 | 0.08 / 0.11 |
| Viola, 67 | -0.2 / -3.7 | -43 / -38 | 781 / 621 | 0.04 / 2.7 | 0.01 / 0.4 | 0.27 / 0.09 |
| Viola, 81 | -0.1 / -4.0 | -34 / -37 | 1866 / 1029 | 0.05 / 3.0 | 0.01 / 0.5 | 0.06 / 0.09 |
| Cello, 36 | +5.7 / -0.7 | -38 / -18 | 226 / 517 | 0.73 / 1.2 | 0.31 / 0.5 | 1.49 / 0.12 |
| Cello, 50 | +0.4 / -0.9 | -47 / -24 | 203 / 616 | 0.12 / 1.2 | 0.09 / 1.0 | 0.27 / 0.14 |
| Cello, 55 | +0.4 / -3.8 | -42 / -33 | 321 / 428 | 0.09 / 1.8 | 0.03 / 0.3 | 0.10 / 0.14 |
| Cello, 69 | -2.7 / -4.3 | -34 / -27 | 1007 / 1377 | 0.08 / 2.9 | 0.05 / 0.2 | 0.13 / 0.09 |
| Double bass, 28 | -3.5 / -0.2 | -41 / -22 | 95 / 187 | 0.18 / 1.4 | 0.02 / 0.4 | 0.34 / 0.33 |
| Double bass, 38 | +2.1 / -1.0 | -47 / -19 | 98 / 322 | 0.20 / 1.6 | 0.03 / 1.0 | 0.21 / 0.12 |
| Double bass, 45 | +4.9 / -3.6 | -37 / -32 | 264 / 181 | 0.06 / 2.5 | 0.03 / 0.4 | 2.15 / 0.15 |
| Double bass, 57 | -0.2 / -4.4 | -44 / -31 | 349 / 338 | 0.04 / 3.2 | 0.03 / 0.4 | 0.58 / 0.09 |

- **Steadiness.** This port holds a note almost without movement, with little beside its harmonics. The player of
  faust-violin moves the finger and the bow slowly at random, as a person does, and its notes carry more noise. The
  first is a choice of its player, not a limit of its model.
- **Pitch.** Within 1 cent here on the violin and the viola, up to 6 cents on the cello and the double bass, high or low.
  faust-violin stays within 4.5 cents, always a little low.
- **Colour.** The low strings of the cello and of the double bass are darker here, the highest notes of the violin
  brighter.
- **Attack.** Two low notes take 1.5 and 2.2 s to reach their full level here; faust-violin always does it in a third of
  a second.

The figures of the cello and of the double bass, pitch and attack included, are those of VibeStrings itself: the port
adds nothing to them. These are descriptions, not marks: no recording was used to say which is closer to a real
instrument.

## What they cost

Share of one core of an Apple M5, without the hall, in C++, one instrument with its four strings:

| | Faust VibeStrings, at 96 kHz | faust-violin |
| --- | ---: | ---: |
| Violin | 0.07 | 0.04 |
| Double bass | 0.16 | 0.04 |

The groups of hairs, the second axis and the larger bodies are what this port pays for.
