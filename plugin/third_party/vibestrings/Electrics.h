// Pickups, and the passive circuit behind them. Port of python/vibestrings/electric/pickups.py and circuit.py.

// Modified for Faust VibeStrings: the values and the controls of the circuit; the Faust program computes it.

#pragma once

#include <array>
#include <vector>

#include "Numeric.h"

namespace vibestrings {

inline constexpr int kMostPickups = 4;

/// Values of the parts, and the controls from 0 to 1.
struct Circuit {
  int pickups = 0;
  struct {
    double resistance, inductance, capacitance, eddy;
  } coil[kMostPickups] = {};
  double volumePot = 250e3, tonePot = 250e3, toneCapacitor = 22e-9, blendPot = 0.0, cable = 470e-12, amplifier = 1e6;
  double volume = 1.0, tone = 1.0, level[kMostPickups] = {1.0, 1.0, 1.0, 1.0};      // level: with a blend pot only
  bool selected[kMostPickups] = {};
  bool sameControls(const Circuit& other) const;
};

}  // namespace vibestrings
