// One instrument under the hands, and what it asks to be reminded of.

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "Contact.h"
#include "Numeric.h"

namespace vibestrings {

enum class Articulation { Normal, PalmMute, Harmonic, Legato, ArcoLegato, Pizzicato, Spiccato, Tremolo, SulPonticello, SulTasto, ArcoSustain };
/// What the sustainer feeds: nothing, the note, or its harmonics.
enum class Device { Off, Note, Harmonics };
enum class Control { Dynamics, Vibrato, VibratoRate, BowPlace, Sustain, Sostenuto, Soft };

class Voice;

/// Something that a voice does later: a finger that leaves, a jack that falls. `what` belongs to the voice.
struct Reminder {
  Voice* voice = nullptr;
  int what = 0, a = 0, b = 0;
  double x = 0.0;
};

/// A message for the engine, or a reminder: what happens at a given sample of the strings.
struct Event {
  enum Kind { NoteOn, NoteOff, Bend, Control, Articulation, Device, Panic, Later } kind = Later;
  int a = 0, b = 0;                          // note and velocity; control; articulation; device
  double x = 0.0;                            // semitones; value from 0 to 1
  Reminder later;
  long long time = 0;
  std::uint64_t order = 0;
};

/// Events in the order of their times; those of the same time in the order they came. Its memory is taken once.
class Schedule {
public:
  explicit Schedule(std::size_t room = 4096) { heap_.reserve(room); }
  void add(Event e) {
    if (heap_.size() == heap_.capacity()) {
      ++lost;
      return;
    }
    e.time += now;
    e.order = order_++;
    heap_.push_back(e);
    std::push_heap(heap_.begin(), heap_.end(), after);
  }
  void later(double seconds, const Reminder& what) {
    Event e;
    e.later = what;
    e.time = static_cast<long long>(std::nearbyint(seconds * fs));
    add(e);
  }
  bool due() const { return !heap_.empty() && heap_.front().time <= now; }
  Event take() {
    std::pop_heap(heap_.begin(), heap_.end(), after);
    const Event e = heap_.back();
    heap_.pop_back();
    return e;
  }
  /// Samples before the next event, or `most`.
  long long until(long long most) const { return heap_.empty() ? most : std::min(most, heap_.front().time - now); }
  double seconds() const { return static_cast<double>(now) / fs; }
  void clear() { heap_.clear(); }

  double fs = 48000.0;
  long long now = 0;                         // samples of the strings since the start
  long long lost = 0;

private:
  static bool after(const Event& a, const Event& b) { return a.time != b.time ? a.time > b.time : a.order > b.order; }
  std::vector<Event> heap_;
  std::uint64_t order_ = 0;
};

class Voice {
public:
  explicit Voice(Schedule& schedule) : schedule_(schedule) {}
  virtual ~Voice() = default;
  virtual void noteOn(int note, int velocity) = 0;
  virtual void noteOff(int note) = 0;
  virtual void bend(double) {}               // semitones; the keyboards do not bend
  virtual void control(Control what, double value) = 0;
  virtual void articulate(Articulation) {}
  /// The electromagnetic sustainer, for the notes to come.
  virtual void device(Device) {}
  /// Round robin: how much each attack differs from the one before, 0 to 1. At 0 the same key always gives the same gesture.
  virtual void vary(double share) { variation_ = share; }
  virtual void panic() = 0;
  virtual void remind(const Reminder& what) = 0;
  /// Everything as when the instrument was made.
  virtual void clear() = 0;
  /// Adds n samples to each channel: Pa, or volts.
  virtual void run(int n, double* const* out) = 0;
  virtual int sounding() const = 0;
  virtual Diagnostics diagnostics() const = 0;
  /// load: share of the time that the last blocks took. A keyboard then allows itself fewer strings.
  virtual void busy(double) {}

  int refused = 0;                           // notes that no hand could play
  int dropped = 0;                           // strings damped to save time

protected:
  double now() const { return schedule_.seconds(); }
  void later(double seconds, int what, int a = 0, int b = 0, double x = 0.0) { schedule_.later(seconds, {this, what, a, b, x}); }
  Schedule& schedule_;
  double variation_ = 0.0;
};

/// Keys that are down and where they went, oldest first. Its memory is taken once.
struct KeyList {
  struct Key { int note, velocity, string; };
  KeyList() { keys.reserve(128); }
  Key* find(int note) {
    for (Key& k : keys)
      if (k.note == note) return &k;
    return nullptr;
  }
  void set(int note, int string, int velocity = 0) {
    if (Key* k = find(note)) k->string = string, k->velocity = velocity;
    else if (keys.size() < keys.capacity()) keys.push_back({note, velocity, string});
  }
  void remove(int note) {
    keys.erase(std::remove_if(keys.begin(), keys.end(), [&](const Key& k) { return k.note == note; }), keys.end());
  }
  std::vector<Key> keys;
};

}  // namespace vibestrings
