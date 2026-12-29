// A guitar, a bass, or the pizzicato of the violin family under the keys. Port of LivePlucked, python/vibestrings/live/strings.py.

// Modified for Faust VibeStrings: the strings and the circuit are a Faust program (plugin/FaustStrings.h); no sustainer.

#pragma once

#include <memory>
#include <vector>

#include "Electrics.h"
#include "Hand.h"
#include "Strings.h"
#include "Sway.h"
#include "Voice.h"

namespace vibestrings {

/// How the instrument is plucked.
struct PluckStyle {
  explicit PluckStyle(const InstrumentFile& file);
  std::vector<double> force;                 // N, per string, for an ordinary note at velocity 100
  std::vector<PluckProfile> profile;
  double place = 0.0, angle = 0.0, damping = 0.0;
  bool fretted = false;
  Neck neck;
};

class Plucked final : public Voice {
public:
  Plucked(const PluckStyle& style, std::unique_ptr<PluckedStrings> strings, bool slapped, Schedule& schedule, std::uint64_t seed = 0);
  void noteOn(int note, int velocity) override;
  void noteOff(int note) override;
  void bend(double semitones) override { wheel_ = 100.0 * semitones; }
  void control(Control what, double value) override;
  void articulate(Articulation what) override { articulation_ = what; }
  void panic() override;
  void remind(const Reminder& what) override;
  void clear() override;
  void run(int n, double* const* out) override;
  int sounding() const override { return strings_->sounding(); }
  Diagnostics diagnostics() const override { return strings_->diagnostics(); }
  bool silent() const { return strings_->silent(); }
  void show(Shown& out) const { strings_->show(out); }
  void setCircuit(const Circuit& circuit) { strings_->setCircuit(circuit); }
  int stringOf(int note) { const auto* k = where_.find(note); return k ? k->string : -1; }      // for the display and the tests

private:
  enum { Lift, Mute, Slide, SlideBack };
  struct Found { int string, pitch, partial; };
  void strike(int s, int stop, int velocity, Articulation kind, int partial = 0);
  int makeRoom(int note);
  Found harmonic(int note) const;
  int slur(int note) const;
  void legato(int s, int note);
  void free(int s);
  void unTouch(int s);

  const PluckStyle& style_;
  std::unique_ptr<PluckedStrings> strings_;
  Hand hand_;
  KeyList where_;
  bool slapped_, pedal_ = false, waiting_[kMostStrings] = {}, touched_[kMostStrings] = {};
  Articulation articulation_ = Articulation::Normal;
  double wheel_ = 0.0, depth_ = 0.0, faster_ = 1.0, struck_[kMostStrings] = {};
  int turn_[kMostStrings] = {}, velocity_[kMostStrings] = {}, count_;
  std::vector<Sway> sways_;
  Random chance_;                            // for the round robin
};

}  // namespace vibestrings
