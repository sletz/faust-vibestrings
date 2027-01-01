#include "Plucked.h"

// Modified for Faust VibeStrings: see Plucked.h.

#include <cmath>
#include <cstdlib>

namespace vibestrings {

namespace {

constexpr double kMute = 0.35;               // N s/m, side of the hand near the bridge: performance/plucked.py
constexpr double kFretHeight = 1.0e-3, kPull = 1.2e-3;      // m, of performance/left_hand.py
// Round robin, standard deviations of a full one: force and time to slip off (shares), direction (radians), place (m). Assumed.
constexpr double kForceSpread = 0.10, kSlipSpread = 0.20, kAngleSpread = 0.10, kPlaceSpread = 0.005;
constexpr double kFingerCents = 12.0, kFingerRate = 4.8;    // vibrato of a plucked note with the wheel full up

Neck limited(Neck neck, const PluckedStrings& strings) {
  for (int s = 0; s < neck.strings(); ++s) neck.reach = std::min(neck.reach, strings.reach(s));
  neck.topReach = std::min(neck.topReach, strings.reach(neck.strings() - 1));
  return neck;
}

}  // namespace

PluckStyle::PluckStyle(const InstrumentFile& file) : neck(file, "pluck", 0.0) {
  for (const double x : file.numbers("pluck/force")) force.push_back(x);
  const auto rows = file.numbers("pluck/profile");
  for (std::size_t s = 0; s < rows.shape(0); ++s) profile.push_back(PluckProfile::from(rows.row(s)));
  place = file.number("pluck/place");
  angle = file.number("pluck/angle");
  damping = file.number("pluck/damping");
  fretted = file.number("pluck/fretted") != 0.0;
}

Plucked::Plucked(const PluckStyle& style, std::unique_ptr<PluckedStrings> strings, bool slapped, Schedule& schedule, std::uint64_t seed)
    : Voice(schedule), style_(style), strings_(std::move(strings)), hand_(limited(style.neck, *strings_)), slapped_(slapped), count_(style.neck.strings()), chance_(seed + 0x9A17u) {
  for (int s = 0; s < count_; ++s)
    sways_.emplace_back(style.fretted ? kFrettedHabit : kViolinHabit, kFingerRate, kFingerCents, 1.0, style.fretted, seed + static_cast<std::uint64_t>(s));
  clear();
}

void Plucked::clear() {
  strings_->clear();
  hand_.clear();
  where_.keys.clear();
  pedal_ = false;
  wheel_ = depth_ = 0.0;
  faster_ = 1.0;
  refused = 0;
  for (int s = 0; s < kMostStrings; ++s) {
    waiting_[s] = touched_[s] = false;
    struck_[s] = -1.0;
    ++turn_[s];                                        // what was to be done later no longer is
  }
}

// --- notes

void Plucked::noteOn(int note, int velocity) {
  const Articulation kind = articulation_;
  if (const auto* same = where_.find(note)) {          // the same key again: the same string
    const int s = same->string;
    where_.remove(note);
    free(s);
  }
  int s = -1, pitch = note, partial = 0;
  if (kind == Articulation::Harmonic) {
    const Found found = harmonic(note);
    s = found.string, pitch = found.pitch, partial = found.partial;
    if (s >= 0) hand_.take(s, pitch);
  } else {
    if (kind == Articulation::Legato)
      if (const int from = slur(note); from >= 0) {
        legato(from, note);
        return;
      }
    s = hand_.place(note, waiting_);
    if (s < 0) s = makeRoom(note);
  }
  if (s < 0) {
    ++refused;
    return;
  }
  where_.set(note, s);
  strike(s, pitch - hand_.neck().tuning[static_cast<std::size_t>(s)], velocity, kind, partial);
}

/// A note of the same chord goes to another string, if that lets this one be played.
int Plucked::makeRoom(int note) {
  bool fresh[kMostStrings] = {};
  for (int s = 0; s < count_; ++s) fresh[s] = now() - struck_[s] < kFresh;
  const Hand::Move move = hand_.exchange(note, fresh);
  if (move.from < 0) return -1;
  for (auto& key : where_.keys) {
    if (key.string != move.from) continue;
    free(move.from);
    hand_.take(move.to, key.note);
    key.string = move.to;
    strike(move.to, key.note - hand_.neck().tuning[static_cast<std::size_t>(move.to)], velocity_[move.from], articulation_);
    hand_.take(move.from, note);
    return move.from;
  }
  return -1;
}

void Plucked::strike(int s, int stop, int velocity, Articulation kind, int partial) {
  waiting_[s] = false;
  const int turn = ++turn_[s];
  struck_[s] = now();
  velocity_[s] = velocity;
  if (touched_[s]) unTouch(s);
  sways_[static_cast<std::size_t>(s)].start();
  strings_->jump(s, stop);
  double force = style_.force[static_cast<std::size_t>(s)] * std::max(0.1, velocity / 100.0), angle = style_.angle;
  PluckProfile profile = style_.profile[static_cast<std::size_t>(s)];
  if (variation_ > 0.0) {                              // no hand does the same thing twice
    force *= std::exp(variation_ * kForceSpread * chance_.mild());
    profile.slipLength *= std::exp(variation_ * kSlipSpread * chance_.mild());
    angle += variation_ * kAngleSpread * chance_.mild();
    strings_->shift(variation_ * kPlaceSpread * chance_.mild());
  } else strings_->shift(0.0);
  if (slapped_) strings_->slap(s, force);
  else strings_->pluck(s, force, angle, profile);
  if (partial) {
    touched_[s] = strings_->touch(s, node(strings_->length(s, stop), partial, 0.5 * style_.place), 1.0);
    later(0.09, Lift, s, turn);
  }
  if (kind == Articulation::PalmMute) later(0.015, Mute, s, turn);
}

void Plucked::unTouch(int s) {
  strings_->touch(s, 0.0, 0.0);
  touched_[s] = false;
}

/// String, stopped pitch and partial of a harmonic that sounds at this note: natural ones first.
Plucked::Found Plucked::harmonic(int note) const {
  Found best{-1, note, 0};
  for (int artificial = 0; artificial < 2; ++artificial)
    for (int partial = 2; partial <= 4; ++partial) {
      int lowest = 0;
      for (int s = 0; s < count_; ++s) {
        const int open = hand_.neck().tuning[static_cast<std::size_t>(s)];
        const double x = note - 12.0 * std::log2(partial) - open;
        const int stop = static_cast<int>(std::nearbyint(x));
        const bool natural = std::abs(x) < 0.3;
        if (hand_.held(s) != Hand::kNone || natural == (artificial == 1)) continue;
        if (!natural && (stop < 1 || stop > std::min(strings_->reach(s), style_.neck.reach))) continue;
        if ((best.string < 0 || stop < lowest) && strings_->canTouch(s, natural ? 0 : stop, partial, 0.5 * style_.place)) {
          best = {s, natural ? open : open + stop, partial};
          lowest = natural ? 0 : stop;
        }
      }
      if (best.string >= 0) return best;
    }
  return best;
}

/// String of the held note that this one goes on from: the nearest that can reach it.
int Plucked::slur(int note) const {
  int best = -1, least = 8;
  for (const auto& key : where_.keys) {
    const int stop = note - hand_.neck().tuning[static_cast<std::size_t>(key.string)], apart = std::abs(key.note - note);
    if (apart == 0 || stop < 0 || stop > strings_->reach(key.string)) continue;
    if (apart < least || (apart == least && key.string < best)) best = key.string, least = apart;
  }
  return best;
}

/// Hammer-on or pull-off: the finger alone makes the string sound again.
void Plucked::legato(int s, int note) {
  const double before = strings_->stopAt[s];
  const int stop = note - hand_.neck().tuning[static_cast<std::size_t>(s)];
  where_.set(note, s);
  hand_.take(s, note);
  ++turn_[s];
  if (stop > before) {
    strings_->pushEnd(s, 0.002, -kFretHeight, 0.0, kFretHeight);
    later(0.002, Slide, s, stop);
  } else if (stop < before) {
    strings_->pushEnd(s, 0.006, -0.3 * kPull, kPull, 0.0);
    later(0.006, SlideBack, s, stop);
  }
}

void Plucked::remind(const Reminder& what) {
  const int s = what.a;
  const bool same = turn_[s] == what.b;
  switch (what.what) {
    case Lift:
      if (same) unTouch(s);
      break;
    case Mute:
      if (same) strings_->damp(s, kMute);
      break;
    case SlideBack:
      strings_->pushEnd(s, 0.001, 0.3 * kPull, -kPull, 0.0);
      strings_->stop(s, what.b, 0.002);
      break;
    default:
      strings_->stop(s, what.b, 0.002);
  }
}

void Plucked::noteOff(int note) {
  const auto* key = where_.find(note);
  if (!key) return;
  const int s = key->string;
  where_.remove(note);
  for (auto k = where_.keys.rbegin(); k != where_.keys.rend(); ++k)
    if (k->string == s) {                              // a slur back to the note still held
      if (hand_.held(s) == note) legato(s, k->note);
      return;
    }
  if (pedal_) {
    waiting_[s] = true;
    hand_.leave(s);
  } else free(s);
}

void Plucked::free(int s) {
  hand_.leave(s);
  waiting_[s] = false;
  strings_->damp(s, style_.damping);
}

void Plucked::control(Control what, double value) {
  if (what == Control::Vibrato) depth_ = value;
  else if (what == Control::VibratoRate) faster_ = 0.5 + value;
  else if (what == Control::Sustain) {
    pedal_ = value >= 0.5;
    for (int s = 0; s < count_ && !pedal_; ++s)
      if (waiting_[s]) free(s);
  }
}

void Plucked::panic() {
  where_.keys.clear();
  hand_.clear();
  for (int s = 0; s < count_; ++s) {
    ++turn_[s];
    free(s);
  }
}

void Plucked::run(int n, double* const* out) {
  for (int s = 0; s < count_; ++s) {
    const bool moving = depth_ > 0.0 && strings_->stopAt[s] > 0.0;
    strings_->sway[s] = wheel_ + (moving ? sways_[static_cast<std::size_t>(s)].step(n / strings_->fs(), depth_, faster_) : 0.0);
  }
  strings_->run(n, out[0]);
}

}  // namespace vibestrings
