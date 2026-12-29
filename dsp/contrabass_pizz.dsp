declare name "Double bass, pizzicato";
declare description "Played with a key, a velocity and a gate. Its numbers are for a sample rate of 96000 Hz";
declare author "Grame, after VibeStrings by Pemace Electro";
declare license "GPL-3.0-only";
vs = library("vibestrings.lib");
process = vs.plucked_ui(library("contrabass_pizz.lib"));
