declare name "Electric bass, two coils";
declare description "Played with a key, a velocity and a gate. Its numbers are for a sample rate of 96000 Hz";
declare author "Grame, after VibeStrings by Pemace Electro";
declare license "GPL-3.0-only";
vs = library("vibestrings.lib");
process = vs.electric_ui(library("two_coil_bass.lib"));
