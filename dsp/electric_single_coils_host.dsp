vs = library("vibestrings.lib"); I = library("electric_single_coils.lib"); h = library("host.lib");
process = vs.electric(I, h.controls(I), h.knobs(I));
