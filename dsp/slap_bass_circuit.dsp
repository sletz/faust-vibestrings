// the coils' voltages through the pots, the tone capacitor and the cable of slap_bass
declare name "slap_bass_circuit";
vs = library("vibestrings.lib");
I = library("slap_bass.lib");
process = vs.guitarCircuit(I, library("host.lib").knobs(I));
