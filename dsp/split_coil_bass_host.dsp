vs = library("vibestrings.lib"); I = library("split_coil_bass.lib"); h = library("host.lib");
process = vs.electric(I, h.controls(I), h.knobs(I));
