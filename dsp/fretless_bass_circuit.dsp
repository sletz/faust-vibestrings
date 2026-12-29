// the coils' voltages through the pots, the tone capacitor and the cable of fretless_bass
declare name "fretless_bass_circuit";
vs = library("vibestrings.lib");
I = library("fretless_bass.lib");
process = vs.guitarCircuit(I, library("host.lib").knobs(I));
