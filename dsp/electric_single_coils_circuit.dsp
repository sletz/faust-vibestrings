// the coils' voltages through the pots, the tone capacitor and the cable of electric_single_coils
declare name "electric_single_coils_circuit";
vs = library("vibestrings.lib");
I = library("electric_single_coils.lib");
process = vs.guitarCircuit(I, library("host.lib").knobs(I));
