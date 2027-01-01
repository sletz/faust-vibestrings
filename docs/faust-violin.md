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
| Body | 329 to 749 modes, which push the strings in one to three directions | 208 to 235 modes |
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
| Violin, 55 | +0.2 / -0.3 | -27 / -21 | 901 / 1398 | 0.15 / 1.6 | 0.04 / 0.5 | 0.18 / 0.08 |
| Violin, 69 | +0.3 / -0.7 | -32 / -36 | 1265 / 784 | 0.13 / 1.2 | 0.04 / 0.8 | 0.11 / 0.10 |
| Violin, 74 | +0.4 / -3.5 | -34 / -30 | 2247 / 2188 | 0.17 / 2.9 | 0.05 / 0.3 | 0.04 / 0.05 |
| Violin, 88 | +0.3 / -4.2 | -34 / -31 | 3440 / 2003 | 0.06 / 2.3 | 0.01 / 0.3 | 0.05 / 0.08 |
| Viola, 48 | +0.8 / -0.6 | -27 / -22 | 616 / 764 | 0.22 / 1.4 | 0.04 / 0.5 | 0.19 / 0.10 |
| Viola, 62 | -0.3 / -1.1 | -28 / -31 | 844 / 939 | 0.17 / 1.1 | 0.02 / 1.0 | 0.07 / 0.11 |
| Viola, 67 | -0.1 / -3.7 | -32 / -38 | 802 / 621 | 0.17 / 2.7 | 0.03 / 0.4 | 0.27 / 0.09 |
| Viola, 81 | -0.2 / -4.0 | -23 / -37 | 1975 / 1029 | 0.17 / 3.0 | 0.03 / 0.5 | 0.06 / 0.09 |
| Cello, 36 | +5.8 / -0.7 | -36 / -18 | 220 / 517 | 0.76 / 1.2 | 0.28 / 0.5 | 1.46 / 0.12 |
| Cello, 50 | +0.4 / -0.9 | -34 / -24 | 343 / 616 | 0.21 / 1.2 | 0.12 / 1.0 | 0.54 / 0.14 |
| Cello, 55 | -0.5 / -3.8 | -31 / -33 | 380 / 428 | 0.24 / 1.8 | 0.10 / 0.3 | 0.10 / 0.14 |
| Cello, 69 | -0.4 / -4.3 | -21 / -27 | 1327 / 1377 | 0.21 / 2.9 | 0.03 / 0.2 | 0.15 / 0.09 |
| Double bass, 28 | -3.5 / -0.2 | -36 / -22 | 95 / 187 | 0.34 / 1.4 | 0.02 / 0.4 | 0.34 / 0.33 |
| Double bass, 38 | +2.1 / -1.0 | -42 / -19 | 96 / 322 | 0.27 / 1.6 | 0.03 / 1.0 | 0.21 / 0.12 |
| Double bass, 45 | +4.7 / -3.6 | -29 / -32 | 336 / 181 | 0.16 / 2.5 | 0.50 / 0.4 | 2.14 / 0.15 |
| Double bass, 57 | +0.3 / -4.4 | -38 / -31 | 374 / 338 | 0.13 / 3.2 | 0.18 / 0.4 | 1.28 / 0.09 |

- **Steadiness.** This port holds a note almost without movement. The player of faust-violin moves the finger and the bow
  slowly at random, as a person does. The first is a choice of its player, not a limit of its model.
- **Noise of the bow.** More of it here than in the versions before 0.7.0, since VibeStrings has a rougher hair: still less
  than faust-violin on the lowest strings, sometimes less and sometimes more on the others.
- **Pitch.** Within 1 cent here on the violin and the viola, up to 6 cents on the cello and the double bass, high or low.
  faust-violin stays within 4.5 cents, always a little low.
- **Colour.** The low strings of the cello and of the double bass are darker here, the highest notes of the violin
  brighter.
- **Attack.** Three notes of the cello and of the double bass take 1.3 to 2.1 s to reach their full level here; faust-violin
  always does it in a third of a second.

The figures of the cello and of the double bass, pitch and attack included, are those of VibeStrings itself: the port
adds nothing to them. These are descriptions, not marks: no recording was used to say which is closer to a real
instrument.

## What they cost

Share of one core of an Apple M5, without the hall, in C++, one instrument with its four strings:

| | Faust VibeStrings, at 96 kHz | faust-violin |
| --- | ---: | ---: |
| Violin | 0.10 | 0.04 |
| Double bass | 0.20 | 0.04 |

The groups of hairs, the second axis and the larger bodies are what this port pays for.
