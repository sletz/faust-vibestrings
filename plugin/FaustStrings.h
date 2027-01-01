// The strings and the body of an instrument, computed by a Faust program made with dsp/vibestrings.lib: what stands in for WaveStrings and
// BoardStrings (Strings.h of VibeStrings) in the engine of the plugin and of the page. The hands of the original (Plucked, Bowed) act on it with the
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

/// What all the programs have in common: their controls by name, their inputs and their outputs.
class FaustProgram : public PluckedStrings {
public:
  ~FaustProgram() override;
  double fs() const override { return fs_; }
  double length(int s, double semitones) const override;
  bool silent() const override;
  int sounding() const override;
  void setCircuit(const Circuit& circuit) override;
  /// The outputs of the program that `run` does not add: the energy of each string, then the voltage of each pickup.
  const double* output(int k) const { return outRows_[static_cast<std::size_t>(k)]; }
  const Diagnostics& diagnostics() const override { return diagnostics_; }
  void show(Shown& out) const override;

protected:
  FaustProgram(std::unique_ptr<::dsp> program, int strings, double fs, const std::vector<double>& openLength);
  void set(int s, const char* name, double value);
  void control(const char* name, double value);
  double* row(int s, int k) { return inRows_[static_cast<std::size_t>(s * each_ + k)]; }
  void empty();                                        // no string moves
  /// Something strikes the string. samples: before it has left.
  void strike(int s, const ContactLaw& law, double force, double samples);
  /// A finger that had pulled it lets it go.
  void letGo(int s, const PluckProfile& profile, double force, double angle, double impedance);
  /// Computes n samples from the inputs, and adds what the program sounds like.
  void compute(int n, double* out);
  void rest();                                         // instead of `compute`, when nothing moves

  const int strings_;
  const double fs_;
  int each_ = 0;                                       // inputs of the program for a string
  double energy_[kMostStrings] = {}, leaving_[kMostStrings] = {};      // samples before the finger has left

private:
  struct Zones;                                        // the controls of the program, by name
  const std::vector<double>& openLength_;
  std::unique_ptr<::dsp> program_;
  std::unique_ptr<Zones> zones_;
  int plucks_[kMostStrings] = {};
  int still_ = 0;                                      // samples since the body has moved
  std::vector<double> in_, out_;
  std::vector<double*> inRows_, outRows_;
  Diagnostics diagnostics_;
};

class FaustStrings final : public FaustProgram {
public:
  /// bank must live as long as this.
  FaustStrings(const StringBank& bank, std::unique_ptr<::dsp> program, bool muted = false);
  /// The strings of an instrument with its own program.
  static std::unique_ptr<FaustStrings> of(const std::string& instrument, const StringBank& bank, bool pizzicato, bool muted = false);
  void clear() override;
  int reach(int s) const override { return bank_.reach[static_cast<std::size_t>(s)]; }
  bool canTouch(int s, double semitones, int partial, double nearest) const override;
  void stop(int s, double semitones, double seconds = kLandingTime) override;
  void jump(int s, double semitones) override;
  void pushEnd(int s, double seconds, double across, double along, double lifted) override;
  void pluck(int s, double force, double angle, const PluckProfile& profile) override;
  void damp(int s, double resistance) override;
  bool touch(int s, double place, double resistance) override;
  double motion(int s) const override;
  bool silent() const override;
  void run(int n, double* out) override;
  void show(Shown& out) const override;

  /// The finger of a slur: the pitch leaves gently and arrives gently.
  void slide(int s, double semitones, double seconds);
  void bow(int s);                                     // it lies flat on the string, and pulls it along the top of the body
  void startHair(int s, double metres);
  bool quiet(int s) const;
  double place(int s, double metres) const { return bank_.place(s, used_[s], metres); }
  double impedance(int s) const { return bank_.set(used_[s], s).impedance; }
  void settleHair() {}
  Table bowSpeed, bowForce, bowPlace;
  bool placed[kMostStrings] = {}, pressed = false;

private:
  void bends(int s, int n);

  const StringBank& bank_;
  int used_[kMostStrings] = {};
  double slid_[kMostStrings] = {}, slides_[kMostStrings] = {}, slideFrom_[kMostStrings] = {};     // samples done and in all (0: no slide); cents at its start
  bool bowed_ = false;
};

/// The strings of a slapped or of a fretless bass, which are computed point by point: what stands in for BoardStrings.
class FaustBoard final : public FaustProgram {
public:
  /// bank must live as long as this.
  FaustBoard(const BoardBank& bank, std::unique_ptr<::dsp> program);
  static std::unique_ptr<FaustBoard> of(const std::string& instrument, const BoardBank& bank);
  void clear() override;
  int reach(int s) const override { return bank_.reach[static_cast<std::size_t>(s)]; }
  bool canTouch(int, double, int, double) const override { return true; }
  void stop(int s, double semitones, double seconds = kLandingTime) override;
  void jump(int s, double semitones) override;
  void pushEnd(int s, double seconds, double across, double along, double lifted) override;
  void pluck(int s, double force, double angle, const PluckProfile& profile) override { pull(s, force, angle, profile, bank_.pluckPlace + shift_); }
  void shift(double metres) override { shift_ = metres; }
  void slap(int s, double force) override;
  void damp(int s, double resistance) override { set(s, "damp", resistance); }
  bool touch(int s, double place, double resistance) override;
  double motion(int s) const override;
  void run(int n, double* out) override;

private:
  bool awake(int s) const { return energy_[s] > 0.0 || leaving_[s] > 0.0; }
  void pull(int s, double force, double angle, const PluckProfile& profile, double place);
  void lead(int s, int n);

  const BoardBank& bank_;
  double shift_ = 0.0, end_[kMostStrings][2] = {};     // m
  bool pulled_[kMostStrings] = {};                     // since the last call of `run`
};

}  // namespace vibestrings
