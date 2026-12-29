// the coils' voltages through the pots, the tone capacitor and the cable of electric_humbuckers
declare name "electric_humbuckers_circuit";
vs = library("vibestrings.lib");
I = library("electric_humbuckers.lib");
process = vs.guitarCircuit(I, library("host.lib").knobs(I));
