// the coils' voltages through the pots, the tone capacitor and the cable of two_coil_bass
declare name "two_coil_bass_circuit";
vs = library("vibestrings.lib");
I = library("two_coil_bass.lib");
process = vs.guitarCircuit(I, library("host.lib").knobs(I));
