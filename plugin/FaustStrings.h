// The strings and the body of an instrument, computed by a Faust program made with dsp/vibestrings.lib: what stands in for WaveStrings
// (Strings.h of VibeStrings) in the engine of the plugin and of the page. The hands of the original (Plucked, Bowed) act on it with the
// same calls, and it gives the program the same numbers at the same samples.
//
// Derived from cpp/engine/Strings.cpp of VibeStrings. SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "third_party/vibestrings/Strings.h"

class dsp;

namespace vibestrings {

/// The Faust program of an instrument, null if there is none. pizzicato: of the strings that are plucked with a finger.
std::unique_ptr<::dsp> makeProgram(const std::string& instrument, bool pizzicato);

class FaustStrings final : public PluckedStrings {
public:
  /// bank must live as long as this.
  FaustStrings(const StringBank& bank, std::unique_ptr<::dsp> program, bool muted = false);
  ~FaustStrings() override;
  /// The strings of an instrument with its own program.
  static std::unique_ptr<FaustStrings> of(const std::string& instrument, const StringBank& bank, bool pizzicato, bool muted = false);
  void clear() override;
  double fs() const override { return bank_.layout.fs; }
  int reach(int s) const override { return bank_.reach[static_cast<std::size_t>(s)]; }
  double length(int s, double semitones) const override;
  bool canTouch(int s, double semitones, int partial, double nearest) const override;
  void stop(int s, double semitones, double seconds = kLandingTime) override;
  void jump(int s, double semitones) override;
  void pushEnd(int s, double seconds, double across, double along, double lifted) override;
  void pluck(int s, double force, double angle, const PluckProfile& profile) override;
  void damp(int s, double resistance) override;
  bool touch(int s, double place, double resistance) override;
  double motion(int s) const override;
  bool silent() const override;
  int sounding() const override;
  void run(int n, double* out) override;
  void setCircuit(const Circuit& circuit) override;
  void show(Shown& out) const override;
  /// The outputs of the program that `run` does not add: the energy of each string, then the voltage of each pickup.
  const double* output(int k) const { return outRows_[static_cast<std::size_t>(k)]; }
  const Diagnostics& diagnostics() const override { return diagnostics_; }

  void bow(int s);                                     // it lies flat on the string, and pulls it along the top of the body
  void startHair(int s, double metres);
  bool quiet(int s) const;
  double place(int s, double metres) const { return bank_.place(s, used_[s], metres); }
  void settleHair() {}
  Table bowSpeed, bowForce, bowPlace;
  bool placed[kMostStrings] = {}, pressed = false;

private:
  struct Zones;                                        // the controls of the program, by name
  void set(int s, const char* name, double value);
  void bends(int s, int n);

  const StringBank& bank_;
  std::unique_ptr<::dsp> program_;
  std::unique_ptr<Zones> zones_;
  int used_[kMostStrings] = {}, plucks_[kMostStrings] = {};
  double energy_[kMostStrings] = {}, leaving_[kMostStrings] = {};      // samples before the finger has left
  bool bowed_ = false;
  int still_ = 0;                                      // samples since the body has moved
  int given_ = 0, heard_ = 0;                          // inputs and outputs of the program
  std::vector<double> in_, out_;
  std::vector<double*> inRows_, outRows_;
  Diagnostics diagnostics_;
};

}  // namespace vibestrings
