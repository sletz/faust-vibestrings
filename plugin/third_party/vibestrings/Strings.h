// The strings of an instrument while they are played: what the hands of `Plucked` and `Bowed` act on. Every call takes effect at the next
// sample computed. Ports of python/vibestrings/live/bank.py and boards.py.

// Modified for Faust VibeStrings: only what the hands know of the strings; the strings are a Faust program (plugin/FaustStrings.h).

#pragma once

#include <memory>
#include <vector>

#include "Electrics.h"
#include "InstrumentFile.h"
#include "Numeric.h"
#include "Voice.h"

namespace vibestrings {

inline constexpr int kLongest = 512;         // samples of one call of `run`, at most
inline constexpr int kMostStrings = 8;       // of an instrument with a neck
inline constexpr double kLandingTime = 0.008;      // s, a finger that lands or leaves

/// A value of a table [string, stop], between two stops too.
double between(const ArrayView<double>& table, int string, double stop);

/// What the hands have to know of a stop: impedance (kg/s), and in samples the distance from the contact point to the bridge, the gaps that a
/// light finger leaves at the nut and at the bridge, and the period.
struct StringSet {
  double impedance = 0.0, pitch = 0.0;
  int dist = 0, nutGap = 0, bridgeGap = 0, period = 0;
};

/// The stops of every string, as they are in the file under a prefix.
struct StringBank {
  StringBank(const InstrumentFile& file, const std::string& prefix);
  int setOf(int string, double stop) const;
  /// Cents that put a stop in tune by ear.
  double offset(int string, double stop) const;
  /// Samples to add to the delay of a string, for cents above the open one.
  double delay(int string, int set, double cents) const;
  /// Samples from the contact point to a place in m from the bridge.
  double place(int string, int set, double metres) const;

  int strings = 0, sets = 0, step = 4;
  std::vector<int> first, reach;
  std::vector<double> openLength;
  struct { double fs = 0.0; } layout;
  const StringSet& set(int k, int s) const { return coefficients_[static_cast<std::size_t>(k * strings + s)]; }
  double spacing(int s, int k) const { return spacing_[static_cast<std::size_t>(k * strings + s)]; }      // m per sample

private:
  std::vector<StringSet> coefficients_;
  std::vector<double> spacing_;
  ArrayView<double> cents_, bendCents_, bendDelay_;
  ArrayView<std::int64_t> bendFirst_, bendCount_;
};

/// The same of the strings above a fingerboard, which are computed point by point: a stop has no lines, and any place can be touched.
struct BoardBank {
  explicit BoardBank(const InstrumentFile& file);
  int setOf(double stop) const { return std::min(sets - 1, stop < 0.5 ? 0 : 1 + static_cast<int>((stop - 0.5) / step)); }
  /// Cents that put a stop in tune by ear.
  double offset(int string, double stop) const { return between(cents, string, stop); }

  int strings = 0, sets = 0, step = 4;
  std::vector<int> reach;
  std::vector<double> openLength, impedance, density;
  double fs = 0.0, pluckPlace = 0.0;
  bool thumb = false;                        // slap: the thumb on the lower half of the strings, a finger on the others

private:
  ArrayView<double> cents;                   // [string, stop]
};

/// What there is to see of the strings: semitones of each finger, how much each string moves (0 to 1, 50 dB), and the speed of the bow on it.
struct Shown {
  int strings = 0;
  double stop[kMostStrings] = {}, motion[kMostStrings] = {}, bow[kMostStrings] = {};
};

/// The calls that a plucked instrument needs, whatever computes its strings.
class PluckedStrings {
public:
  virtual ~PluckedStrings() = default;
  virtual void clear() = 0;
  virtual double fs() const = 0;
  virtual int reach(int s) const = 0;
  virtual double length(int s, double semitones) const = 0;         // m, of the string stopped there
  virtual bool canTouch(int s, double semitones, int partial, double nearest) const = 0;
  /// The finger goes to a stop. The string keeps its vibration.
  virtual void stop(int s, double semitones, double seconds = kLandingTime) = 0;
  /// The same on a string about to be plucked: at once.
  virtual void jump(int s, double semitones) = 0;
  /// The stopped end is moved by so many metres. lifted: height it falls from.
  virtual void pushEnd(int s, double seconds, double across, double along, double lifted) = 0;
  virtual void pluck(int s, double force, double angle, const PluckProfile& profile) = 0;
  /// The next plucks are so many metres farther from the bridge: only for strings that are computed point by point.
  virtual void shift(double) {}
  /// A slapped bass: the thumb strikes the lower half of its strings, a finger pulls the others off the board and lets go. force: N, of an ordinary pluck.
  virtual void slap(int, double) {}
  virtual void damp(int s, double resistance) = 0;
  /// How much a string moves: N, the pull of a finger that would give waves of this size.
  virtual double motion(int) const { return 0.0; }
  /// Light finger, m from the bridge; false if this string has no room for it there.
  virtual bool touch(int s, double place, double resistance) = 0;
  virtual bool silent() const = 0;
  virtual int sounding() const = 0;
  /// Adds n samples: pressure, or the voltage on the cable of an electric instrument.
  virtual void run(int n, double* out) = 0;
  /// The controls of an electric instrument.
  virtual void setCircuit(const Circuit&) {}
  virtual const Diagnostics& diagnostics() const = 0;
  virtual void show(Shown& out) const = 0;

  double stopAt[kMostStrings] = {};          // semitones, where each finger is
  double sway[kMostStrings] = {};            // cents of vibrato and pitch wheel, at the end of the next block

protected:
  struct Push {
    int string, left;
    double across, along;
  };
  double target_[kMostStrings] = {}, pitch_[kMostStrings] = {}, pace_[kMostStrings] = {}, swayed_[kMostStrings] = {};
  std::vector<Push> pushes_;
};

/// Place (m from the bridge) of a node of `partial` on a string of this length, as far as possible but beyond `nearest`; 0: none.
double node(double length, int partial, double nearest);

}  // namespace vibestrings
