// Left hand of a live player: a string and a stop for each key, without knowing the next ones. Port of python/vibestrings/live/hand.py and
// of the grips of performance/fingering.py, where the costs are explained.

#pragma once

#include <vector>

#include "InstrumentFile.h"

namespace vibestrings {

inline constexpr double kFresh = 0.035;      // s: keys pressed closer than this are one chord

/// What a hand reaches, and on what neck.
struct Neck {
  Neck() = default;
  Neck(const InstrumentFile& file, const std::string& prefix, double skip);
  int strings() const { return static_cast<int>(tuning.size()); }
  bool has(int pitch, int s) const {
    const int stop = pitch - tuning[static_cast<std::size_t>(s)];
    return stop >= 0 && stop <= (s == strings() - 1 ? topReach : reach);
  }
  std::vector<int> tuning;                                  // MIDI notes, low to high
  int reach = 9, topReach = 12;                             // semitones above the open string; on the highest one
  double skip = 0.0;                                        // cost of a string left out inside a chord, high for a bow
  std::vector<std::vector<int>> fingers, thumb;             // stops above the position of the hand, the easiest first
  bool barre = false;
  double share = 0.5;
  int thumbFrom = 9;
  std::vector<int> offsets;                                 // all of them, once each
};

/// What each finger holds. A note that no free string can play is refused, never one that sounds already.
class Hand {
public:
  static constexpr int kMost = 8, kNone = -1000;
  explicit Hand(Neck neck);

  /// String for a note, or -1. ringing: strings to leave alone if possible. beside: only a neighbour of this string will do, as under a
  /// bow. wanted: string that is preferred, as in a slur.
  int place(int pitch, const bool* ringing = nullptr, int beside = -1, int wanted = -1);
  /// The finger is there, chosen elsewhere: a slur or a harmonic.
  void take(int s, int pitch);
  /// No free string has this note, but one just played could make room: its string, and the one it goes to. from = -1 if there is none.
  struct Move { int from = -1, to = -1; };
  Move exchange(int pitch, const bool* fresh, bool neighbour = false) const;
  void leave(int s);
  void clear();
  /// Pitch under the finger of a string, or kNone.
  int held(int s) const { return held_[s]; }
  const Neck& neck() const { return neck_; }

private:
  struct Note { int pitch, string; };
  struct Way { double cost; int place; };
  int ways(const Note* chord, int n, Way* best) const;
  int grips(const int* stops, const int* strings, int n, int position, double* costs) const;

  Neck neck_;
  int held_[kMost], order_[kMost], count_ = 0;             // strings that are held, in the order they were taken
  int position_ = kNone, last_ = -1;
};

}  // namespace vibestrings
