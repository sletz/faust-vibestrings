// Vibrato that goes on for as long as a key is held: no cycle has quite the rate or the depth of the one before. Port of
// python/vibestrings/live/sway.py; the random numbers are not those of Python, their spread is.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Numeric.h"

namespace vibestrings {

/// Small generator, the same everywhere: splitmix64.
class Random {
public:
  explicit Random(std::uint64_t seed = 0) : state_(seed) {}
  double uniform() { return static_cast<double>(next() >> 11) * 0x1.0p-53; }
  double between(double low, double high) { return low + (high - low) * uniform(); }
  /// The same, never far from 0: nobody misses a note by much.
  double mild() { return std::clamp(normal(), -2.0, 2.0); }
  double normal() { return std::sqrt(-2.0 * std::log(1.0 - uniform())) * std::cos(2.0 * kPi * uniform()); }

private:
  std::uint64_t next() {
    std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }
  std::uint64_t state_;
};

/// How irregular a hand is: spread of the rate and of the depth, wandering of the pitch in cents, memory of the depth, second harmonic.
struct Habit {
  double rateSpread = 0.0, depthSpread = 0.0, drift = 0.0, depthMemory = 0.0, second = 0.0;
};
inline constexpr Habit kViolinHabit{0.064, 0.285, 3.9, 0.65, 0.10}, kFrettedHabit{0.058, 0.260, 0.0, 0.2, 0.0};

/// One hand on one string.
class Sway {
public:
  Sway() = default;
  /// rate: Hz. depth: cents each way. upward: behind a fret, the pitch only rises.
  Sway(const Habit& habit, double rate, double depth, double life, bool upward, std::uint64_t seed)
      : habit_(habit), rate_(rate), depth_(depth), life_(life), upward_(upward), random_(seed) {
    start();
  }

  /// A new note: the hand waits, then the movement grows.
  void start() {
    time_ = began_ = kept_ = phase_ = drift_[0] = drift_[1] = 0.0;
    memory_ = random_.normal();
    delay_ = 0.12 * random_.between(1.0 - 0.4 * life_, 1.0 + 0.5 * life_);
    rise_ = 0.3 * random_.between(1.0 - 0.3 * life_, 1.0 + 0.5 * life_);
    size_ = std::exp(life_ * kNoteSpread * random_.normal());
    turn_ = random_.between(0.0, 2.0 * kPi);
    before_ = now_ = cycle();
  }

  /// The next note of a slur: the hand goes on, a little less for a moment. from: the hand on the string of the note before, maybe this one.
  void follow(const Sway& from) {
    const double kept = from.share() * random_.between(kKeptLeast, kKeptMost);
    time_ = from.time_, phase_ = from.phase_, turn_ = from.turn_, pace_ = from.pace_, memory_ = from.memory_;
    drift_[0] = from.drift_[0], drift_[1] = from.drift_[1], before_ = from.before_, now_ = from.now_;
    size_ = std::exp(life_ * kNoteSpread * random_.normal());
    kept_ = kept;
    began_ = time_;
    delay_ = 0.05 * random_.between(1.0 - 0.4 * life_, 1.0 + 0.5 * life_);
    rise_ = 0.25 * random_.between(1.0 - 0.3 * life_, 1.0 + 0.5 * life_);
  }

  /// Cents after `seconds` more. amount, faster: factors on the depth and the rate, from the controls.
  double step(double seconds, double amount, double faster) {
    const double before = time_;
    time_ += seconds;
    if (static_cast<long long>(time_ / kDriftStep) != static_cast<long long>(before / kDriftStep)) {
      drift_[0] = drift_[1];
      drift_[1] = life_ * habit_.drift * std::clamp(random_.normal(), -2.0, 2.0);
    }
    phase_ += seconds * rate_ * faster * pace_;
    while (phase_ >= 1.0) {
      phase_ -= 1.0;
      before_ = now_;
      now_ = cycle();
    }
    const double size = size_ * (before_ + (now_ - before_) * phase_), x = 2.0 * kPi * phase_;
    const double shape = std::sin(x) + life_ * habit_.second * std::sin(2.0 * x + turn_);
    const double share = this->share(), depth = depth_ * amount;
    if (upward_) return share * depth * size * std::max(0.0, 1.0 + shape);
    const double part = std::fmod(time_ / kDriftStep, 1.0);
    const double drift = drift_[0] + (drift_[1] - drift_[0]) * 0.5 * (1.0 - std::cos(kPi * part));
    return share * (drift * std::min(1.0, amount) - depth * (kBelow + size * shape));
  }

private:
  /// How much of the movement there is, 0 to 1.
  double share() const { return kept_ + (1.0 - kept_) * std::clamp((time_ - began_ - delay_) / rise_, 0.0, 1.0); }
  static constexpr double kKeptLeast = 0.5, kKeptMost = 1.0;          // of the movement, across a slur
  static constexpr double kNoteSpread = 0.15, kDriftStep = 0.35, kBelow = 0.35;
  double cycle() {
    memory_ = habit_.depthMemory * memory_ + std::sqrt(1.0 - habit_.depthMemory * habit_.depthMemory) * random_.normal();
    pace_ = std::exp(life_ * habit_.rateSpread * std::clamp(random_.normal(), -2.5, 2.5));
    return std::exp(life_ * habit_.depthSpread * std::clamp(memory_, -2.0, 2.0));
  }

  Habit habit_;
  double rate_ = 5.0, depth_ = 0.0, life_ = 1.0;
  bool upward_ = false;
  Random random_;
  double time_ = 0.0, began_ = 0.0, kept_ = 0.0, phase_ = 0.0, memory_ = 0.0, delay_ = 0.0, rise_ = 1.0, size_ = 1.0, turn_ = 0.0, pace_ = 1.0;
  double drift_[2] = {}, before_ = 1.0, now_ = 1.0;
};

}  // namespace vibestrings
