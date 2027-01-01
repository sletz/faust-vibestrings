// The violin family under the keys. Port of LiveBowed, python/vibestrings/live/strings.py.
//
// Two strings at most sound together under the bow, neighbours. "Arco legato" plays one line: notes that touch or overlap share a bow, a
// chord keeps its top note, and a key played again or a long phrase starts again. "Arco sustain" gives each note its own stroke, and keys
// held together are a double stop. In the other articulations, keys that overlap are slurred, and keys pressed within kFresh seconds are a
// double stop. Detached keys change the direction of the bow. The level follows the velocity until
// the dynamics control moves; from then on the control sets the level, and the velocity the attack. An open string has its vibrato from a
// finger on the string beside it.

// Modified for Faust VibeStrings: the strings are a Faust program (plugin/FaustStrings.h).

#pragma once

#include <memory>
#include <vector>

#include "FaustStrings.h"
#include "Plucked.h"

namespace vibestrings {

/// The bow and the player: python/vibestrings/performance/bowed.py explains each value.
struct BowStyle {
  explicit BowStyle(const InstrumentFile& file);
  std::vector<double> force, place;          // N and m from the bridge, per string
  std::vector<double> attack, leastAttack;   // s to reach the speed, per string: usual, and at least, however loud
  std::vector<double> grip;                  // extra share of the force at the end of the loudest attacks, per string
  double speed, longest, highRelief, highForce, lift, damping, bite, harmonicForce, tremoloRate;
  double landing[2] = {0.0, 0.5};            // shares of the speed and force when the bow meets a string
  bool moving = false;                       // it is already moving then
  double vibratoCents, vibratoRate, vibratoLife;
  Habit habit;
  Neck neck;
};

/// What one musician of an ensemble does differently at each note. The default is a player without errors.
struct Deviations {
  double amount = 0.0, sharp = 0.0, level = 1.0;       // 0 to 1; cents and factor on average
  std::uint64_t seed = 0;
};

class Bowed final : public Voice {
public:
  /// strings: for the bow; of the bank, who must live as long as this.
  Bowed(const BowStyle& style, const StringBank& bank, std::unique_ptr<FaustStrings> strings, std::unique_ptr<Plucked> pizzicato,
        Schedule& schedule, const Deviations& own = {});
  void noteOn(int note, int velocity) override;
  void noteOff(int note) override;
  void bend(double semitones) override;
  void control(Control what, double value) override;
  void articulate(Articulation what) override { articulation_ = what; }
  void vary(double share) override { Voice::vary(share), pizzicato_->vary(share); }
  void panic() override;
  void remind(const Reminder& what) override;
  void clear() override;
  void run(int n, double* const* out) override;
  int sounding() const override { return strings_.sounding() + pizzicato_->sounding(); }
  Diagnostics diagnostics() const override;
  void show(Shown& out) const;

private:
  static constexpr int kStrings = 4;
  enum { Damp, Bounced, Shake, Beside, Lift, Cleared };
  struct Point { double time, speed, force; };         // shares of the speed, and newtons
  struct Track {
    Point points[8];
    int count = 0;
    void add(Point p) { if (count < 8) points[count++] = p; }
    Point at(double time) const;
  };
  double weight(int s, double stop, Articulation kind) const;
  double spot(int s, Articulation kind) const;
  double pace(Articulation kind) const;
  double rise(int s, double haste) const;
  void set(int s, std::initializer_list<Point> points);
  void leave(int s, bool slurred = false);
  void attack(int s, int stop, int velocity, Articulation kind, bool slurred);
  void turn();
  void reverse(int s);
  void finger(int s, int stop, int from = -1);
  void slur(int s, int stop, Articulation kind);
  void beside(int s);
  void alone(int s);
  int harmonic(int note, int& stop);
  void letGo(int note);
  bool join(int note, int velocity, Articulation kind, KeyList::Key* with, bool exchange);
  int open(int s) const { return hand_.neck().tuning[static_cast<std::size_t>(s)]; }
  bool under(int s) const { return under_[s]; }
  double closer(double stop) const;
  void deviate();
  double wander() const { return std::max(own_.amount, 0.5 * variation_); }          // how much the pitch and the level drift

  const BowStyle& style_;
  std::unique_ptr<FaustStrings> held_strings_;
  FaustStrings& strings_;
  std::unique_ptr<Plucked> pizzicato_;
  Hand hand_;
  Articulation articulation_ = Articulation::ArcoLegato;
  KeyList held_, kept_;                                // keys down; keys up, held by the pedal
  bool under_[kStrings] = {}, touched_[kStrings] = {};
  Articulation kind_[kStrings] = {};
  Track tracks_[kStrings];
  double left_[kStrings] = {}, taken_[kStrings] = {};   // when the bow last left the string, and took it
  int lifted_ = -1, lifts_ = 0;                         // legato: the key just released, whose bow waits for the next note; to know an old reminder
  double returned_ = -1.0;                              // when a slur last went back to a key still down
  int harmonics_[kStrings] = {}, serial_ = 0;
  double direction_ = 1.0, since_ = 0.0, latest_ = -1.0, level_ = 0.8, goal_ = 0.8;
  double wheel_ = 0.0, depth_ = 1.0, faster_ = 1.0, place_ = 1.0, atPlace_[kStrings] = {};
  bool moved_ = false, pedal_ = false;
  std::vector<Sway> sways_;
  Deviations own_;
  Random chance_, slurs_;
  struct { double force = 1.0, speed = 1.0, place = 1.0, rise = 1.0; } stroke_;           // round robin: this stroke, over the usual one
  double loud_ = 1.0, drift_[2] = {}, drifted_ = -1e9, cents_[kStrings] = {};           // of this note; pitch and level; when; of the finger
  int beside_[kStrings] = {-1, -1, -1, -1};             // the open string under the bow for which a finger vibrates on this one; -1: none
  int fingered_[kStrings] = {};                         // times that a finger came or left, to know an old reminder
};

}  // namespace vibestrings
