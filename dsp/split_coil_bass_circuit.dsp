// the coils' voltages through the pots, the tone capacitor and the cable of split_coil_bass
declare name "split_coil_bass_circuit";
vs = library("vibestrings.lib");
I = library("split_coil_bass.lib");
process = vs.guitarCircuit(I, library("host.lib").knobs(I));
