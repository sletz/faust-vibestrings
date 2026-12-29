declare name "Room";
declare author "Grame, after VibeStrings by Pemace Electro";
declare license "GPL-3.0-only";

// One instrument in a hall, and the microphones that hear it. The halls and the places are those of VibeStrings; the room itself is
// roomreverb.lib, of Faust VibeReverb, whose original is by the same author. From a mono sound (Pa at 1 m) to the two microphones.
import("stdfaust.lib");
rr = library("roomreverb.lib");

hall = nentry("Hall[style:menu{'Small room':1;'Chamber hall':2;'Concert hall':3;'Church':4}]", 2, 1, 4, 1) - 1 : int;
array = nentry("Array[style:menu{'A/B':0;'X/Y':1;'ORTF':2;'NOS':3;'Blumlein':4;'Decca tree':5;'Mid-side':6}]", 2, 0, 6, 1) : int;
level = hslider("Room level[unit:dB]", 0, -40, 12, 0.1) : \(x).(ba.db2linear(x)*(x > -39.95)) : si.smoo;
back = hslider("Microphones back[unit:m]", 3, -3, 20, 0.1);                  // behind the conductor
height = hslider("Microphones height[unit:m]", 3, 0.5, 12, 0.1);
angle = hslider("Seat angle[unit:deg]", 0, -90, 90, 1)*ma.PI/180;            // seen from the conductor, positive to the right
distance = hslider("Seat distance[unit:m]", 3, 1, 10, 0.1);

of(list) = ba.selectn(4, hall, list);
shape(list) = ba.selectn(7, array, list);
// width, length and height, where the conductor stands (m); materials of the walls, the ceiling and the floor, in the order of rr.materialAbsorption
W = of((5, 12.3, 19.1, 14)); L = of((6, 22.9, 48.9, 35)); H = of((2.6, 10.2, 17.75, 15));
X = of((2.5, 6.15, 9.55, 7)); Y = of((3.2, 4.5, 9, 8));
materials(0) = 4, 4, 16, 5; materials(1) = 3, 3, 3, 7; materials(2) = 20, 21, 14, 18;
inside(x, most) = aa.clip(0.3, most - 0.3, x);

place = rr.reverb[
    roomWidth = W; roomLength = L; roomHeight = H;
    absorption(surface, band) = of(par(i, 4, rr.materialAbsorption(ba.take(i + 1, materials(surface)), rr.reverb.bandFreq(band))));
    sourceX = inside(X + distance*sin(angle), W); sourceY = inside(Y - distance*cos(angle), L); sourceZ = 1;
    sourceWidth = 0; monoSource = 1;
    listenerX = inside(X, W); listenerY = max(inside(Y + back, L), 1.8*(array == 5)); listenerZ = inside(height, H);
    micArray = array; micSpacing = shape((60, 0, 17, 30, 0, 200, 0)); micAngle = shape((0, 90, 110, 90, 90, 0, 0)); micPattern = shape((1, 0.5, 0.5, 0.5, 0, 1, 0.5));
    scattering = 20; order = 3; maxRate = 96000;
];
// So that a hall changes the place and not the loudness: tests/compare_room.py measures them, with the seat and the microphones 3 m away
gains = (
    0.0858, 0.1192, 0.1128, 0.1193, 0.0985, 0.1247, 0.1019,
    0.2071, 0.2681, 0.2599, 0.2698, 0.2292, 0.3138, 0.2325,
    0.3489, 0.3903, 0.3868, 0.3994, 0.3681, 0.5137, 0.3608,
    0.2123, 0.2713, 0.2543, 0.2670, 0.2346, 0.3318, 0.2369);
gain = gains : ba.selectn(28, hall*7 + array) : si.smoo;

process = _ <: place.dryAndWet : *(gain), *(gain), *(gain*level), *(gain*level) :> _, _;
