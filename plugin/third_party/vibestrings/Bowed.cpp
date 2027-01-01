#include "Bowed.h"

// Modified for Faust VibeStrings: see Bowed.h.

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vibestrings {

namespace {

constexpr double kNearest = 0.4, kFarthest = 1.7;      // places of the bow, over the usual one
constexpr double kSettle = 0.04;                       // s, time constant of the dynamics
constexpr double kBounce = 0.09;                       // s, of a spiccato note
constexpr double kBeside = 0.08;                       // s, before a finger comes beside an open string
constexpr double kRinging = 0.08;                      // s, time constant of the speed at which the bow comes back to a string that it left
constexpr double kBack = 0.7;                          // share of the speed when it comes back at once
constexpr double kRetaken = 0.2;                       // s, silence under which the bow goes on in the same direction
constexpr double kBridge = 0.06;                       // s, legato: silence between two keys that the bow does not hear
constexpr double kPhrase = 0.6;                        // legato: share of the longest stroke after which the bow turns with the next note
constexpr int kLeap = 3;                               // semitones: the least interval of a double stop whose keys do not come together
constexpr double kTravel = 0.03;                       // s, time constant of the place of the bow
constexpr double kDrift = 4.0;                         // s, memory of the pitch and of the level of a musician
constexpr double kPitchDrift = 3.0, kPitchNote = 4.0, kLevelDrift = 0.08;             // cents, cents, share: standard deviations

// Round robin, standard deviations of a full one, shares: force, speed, place and first moment of a stroke. Assumed.
constexpr double kForceSpread = 0.08, kSpeedSpread = 0.05, kPlaceSpread = 0.08, kRiseSpread = 0.20;

// Slurs, as in python/vibestrings/performance/slur.py, which says where the values come from. Each has its own.
constexpr double kGlide = 0.022, kFall = 0.010;        // s, a finger that goes to a near stop; one that falls or leaves farther away
constexpr int kNear = 2;                               // semitones: the farthest near stop
constexpr double kGlideSpread = 0.4;                   // standard deviation of the logarithm of these times
constexpr double kEaseSpeed = 0.30, kEaseForce = 0.35;           // shares that the bow gives up while the finger moves
constexpr double kEaseSpread = 0.5;                    // the same deviation, for them
constexpr double kEased = 0.015, kBackAgain = 0.05;    // s, when it is lightest, and as before
constexpr double kFlesh = 0.2, kLeaving = 0.012;       // of the impedance of the string, and s: a finger between two notes takes from the high partials
constexpr double kOverlap = 0.02;                      // s that the bow stays on the string that it leaves

// The grip of a loud attack, as in python/vibestrings/performance/bowed.py: it starts above the first velocity and is whole at the second.
constexpr double kGripFrom = 96.0, kGripFull = 127.0;
constexpr double kGripHaste = 0.5;                     // the bow then reaches its speed in this share of the usual time
constexpr double kGripRelease = 0.03;                  // s, to let go of the extra force

bool isArco(Articulation x) { return x == Articulation::ArcoLegato || x == Articulation::ArcoSustain; }

double usualPlace(Articulation kind) { return kind == Articulation::SulPonticello ? 0.45 : kind == Articulation::SulTasto ? 1.6 : 1.0; }

Neck limited(Neck neck, const StringBank& bank) {
  for (const int reach : bank.reach) neck.reach = std::min(neck.reach, reach);
  neck.topReach = std::min(neck.topReach, bank.reach.back());
  return neck;
}

}  // namespace

BowStyle::BowStyle(const InstrumentFile& file) : neck(file, "stroke", 4.0) {
  const auto number = [&](const char* name) { return file.number(std::string("stroke/") + name); };
  for (const double x : file.numbers("stroke/force")) force.push_back(x);
  for (const double x : file.numbers("stroke/place")) place.push_back(x);
  speed = number("speed");
  longest = number("longest");
  highRelief = number("high_relief");
  highForce = number("high_force");
  lift = number("lift");
  damping = number("damping");
  bite = number("bite");
  harmonicForce = number("harmonic_force");
  tremoloRate = number("tremolo_rate");
  vibratoCents = number("vibrato_cents");
  vibratoRate = number("vibrato_rate");
  vibratoLife = number("vibrato_life");
  if (const auto x = file.numbers("stroke/landing"); x.size() == 2) {
    moving = true;
    landing[0] = x[0];
    landing[1] = x[1];
  }
  const auto x = file.numbers("stroke/vibrato_habit");
  if (x.size() != 5 || force.size() != 4 || place.size() != 4 || neck.strings() != 4)
    throw std::runtime_error("the file has a bow that this engine does not play");
  for (const int open : neck.tuning)                 // slower on the low strings, which else scratch before their waves settle
    attack.push_back(number("attack") * std::pow(2.0, file.number("stroke/attack_growth") * (neck.tuning.back() - open) / 12.0));
  leastAttack.assign(attack.size(), 0.0);
  if (const auto least = file.numbers("stroke/least_attack"); least.size() == attack.size())
    std::copy(least.begin(), least.end(), leastAttack.begin());
  grip.assign(attack.size(), 0.0);
  if (const auto more = file.numbers("stroke/grip"); more.size() == attack.size()) std::copy(more.begin(), more.end(), grip.begin());
  habit = {x[0], x[1], x[2], x[3], x[4]};
}

Bowed::Bowed(const BowStyle& style, const StringBank& bank, std::unique_ptr<FaustStrings> strings, std::unique_ptr<Plucked> pizzicato,
             Schedule& schedule, const Deviations& own)
    : Voice(schedule), style_(style), held_strings_(std::move(strings)), strings_(*held_strings_), pizzicato_(std::move(pizzicato)),
      hand_(limited(style.neck, bank)), own_(own), chance_(own.seed), slurs_(own.seed + 0x51Full) {
  for (int s = 0; s < kStrings; ++s)
    sways_.emplace_back(style.habit, style.vibratoRate, style.vibratoCents, style.vibratoLife, false, own.seed + static_cast<std::uint64_t>(s));
  clear();
}

void Bowed::clear() {
  strings_.clear();
  pizzicato_->clear();
  hand_.clear();
  held_.keys.clear();
  kept_.keys.clear();
  direction_ = 1.0;
  since_ = now();
  latest_ = now() - 1.0;
  level_ = goal_ = 0.8;
  wheel_ = 0.0;
  depth_ = faster_ = place_ = 1.0;
  moved_ = pedal_ = false;
  refused = 0;
  ++serial_;
  ++lifts_;
  lifted_ = -1;
  returned_ = now() - 1.0;
  for (int s = 0; s < kStrings; ++s) {
    under_[s] = touched_[s] = false;
    left_[s] = taken_[s] = -1e9;
    beside_[s] = -1;
    ++fingered_[s];
    tracks_[s].count = harmonics_[s] = 0;
    atPlace_[s] = style_.place[static_cast<std::size_t>(s)];
    strings_.bow(s);
    if (own_.amount > 0.0) strings_.startHair(s, chance_.uniform());
    cents_[s] = 0.0;
  }
  loud_ = own_.level;
  stroke_ = {};
}

Diagnostics Bowed::diagnostics() const {
  Diagnostics x = strings_.diagnostics();
  const Diagnostics y = pizzicato_->diagnostics();
  x.failed += y.failed;
  x.limited += y.limited;
  x.most = std::max(x.most, y.most);
  return x;
}

void Bowed::show(Shown& out) const {
  Shown finger;
  strings_.show(out);
  pizzicato_->show(finger);
  for (int s = 0; s < out.strings; ++s)
    if (finger.motion[s] > out.motion[s]) out.motion[s] = finger.motion[s], out.stop[s] = finger.stop[s];
}

// --- gestures

/// The bow follows the shorter string above the octave: factor on its distance to the bridge.
double Bowed::closer(double stop) const { return std::pow(2.0, -std::max(0.0, stop - 12.0) / 12.0); }

/// Force in N at level 1. A harmonic brings the bow nearer the bridge, but does not press more.
double Bowed::weight(int s, double stop, Articulation kind) const {
  const double place = usualPlace(kind) * place_;
  const double high = 1.0 - (1.0 - style_.highForce) * std::min(1.0, std::max(0.0, stop - 10.0) / 3.0);
  const double force = style_.force[static_cast<std::size_t>(s)] * std::pow(2.0, -stop * style_.highRelief / 12.0) * high;
  return stroke_.force * force * std::pow(place, place < 1.0 ? -0.5 : -1.2) * (kind == Articulation::Harmonic ? style_.harmonicForce : 1.0);
}

double Bowed::spot(int s, Articulation kind) const {
  double x = usualPlace(kind) * place_ * stroke_.place;
  if (kind == Articulation::Harmonic && harmonics_[s]) x *= std::min(1.0, 1.8 / harmonics_[s]);
  return std::min(kFarthest, std::max(kNearest, x));
}

/// Seconds to reach the speed of the bow. haste: factor on the usual time, under 1 for a sharper attack.
double Bowed::rise(int s, double haste) const {
  const auto k = static_cast<std::size_t>(s);
  return std::max(haste * stroke_.rise * style_.attack[k], style_.leastAttack[k]);
}

double Bowed::pace(Articulation kind) const { return stroke_.speed * std::pow(std::min(1.0, usualPlace(kind) * place_), 0.75); }

Bowed::Point Bowed::Track::at(double time) const {
  if (count == 0) return {time, 0.0, 0.0};
  if (time <= points[0].time) return {time, points[0].speed, points[0].force};
  for (int k = 1; k < count; ++k)
    if (time < points[k].time) {
      const Point &a = points[k - 1], &b = points[k];
      const double x = (time - a.time) / (b.time - a.time);
      return {time, a.speed + (b.speed - a.speed) * x, a.force + (b.force - a.force) * x};
    }
  return {time, points[count - 1].speed, points[count - 1].force};
}

/// The bow goes from where it is through these points, then keeps the last one.
void Bowed::set(int s, std::initializer_list<Point> points) {
  const double t = now();
  Track next;
  next.add(tracks_[s].at(t));
  for (const Point& p : points)
    if (p.time > t) next.add(p);
  tracks_[s] = next;
}

/// The bow leaves the string, which rings on.
void Bowed::leave(int s, bool slurred) {
  const double t = now(), speed = tracks_[s].at(t).speed;
  under_[s] = false;
  left_[s] = t;
  alone(s);
  const double stays = slurred ? kOverlap * std::exp(kGlideSpread * slurs_.mild()) : 0.0;      // the bow rolls over to the next string
  if (slurred) set(s, {{t + stays, speed, 0.8 * tracks_[s].at(t).force}, {t + stays + 0.03, style_.lift * speed, 0.0}});
  else set(s, {{t + 0.03, style_.lift * speed, 0.0}});
  if (style_.damping > 0.0) later(stays + 0.03, Damp, s);
}

/// The bow takes a string, or turns on it.
void Bowed::attack(int s, int stop, int velocity, Articulation kind, bool slurred) {
  const double t = now(), w = weight(s, stop, kind), v = direction_ * pace(kind);
  const bool grips = !slurred && (isArco(kind) || kind == Articulation::SulPonticello || kind == Articulation::SulTasto);
  const double most = grips ? style_.grip[static_cast<std::size_t>(s)] : 0.0;
  const double amount = most > 0.0 ? std::min(1.0, std::max(0.0, (velocity - kGripFrom) / (kGripFull - kGripFrom))) : 0.0;
  const double grip = amount * most;                   // a loud note: the bow catches the string, then lets go
  const double fast = (1.0 - (1.0 - kGripHaste) * amount) * rise(s, 1.5 - 0.7 * velocity / 127.0), bite = slurred ? 1.0 : style_.bite * (0.85 + 0.25 * velocity / 127.0);
  const bool fresh = !under_[s];
  strings_.damp(s, 0.0);                               // the hand that stopped the string leaves it
  under_[s] = true;
  taken_[s] = t;
  kind_[s] = kind;
  ++serial_;
  if (kind == Articulation::Spiccato) {
    // A bounce: leaves before the end. It lands slowly and with all its weight: fast and light, it would slip twice per period
    // and the note would jump to the octave. Same values as BOUNCE in performance/bowed.py.
    set(s, {{t + 0.01 * kBounce, 0.3 * v, w}, {t + 0.25 * kBounce, 0.7 * v, 1.5 * w}, {t + 0.5 * kBounce, 0.9 * v, 1.8 * w},
            {t + 0.8 * kBounce, 0.9 * v, 1.2 * w}, {t + kBounce, 0.8 * v, 0.0}});
    later(kBounce, Bounced, s, serial_);
    return;
  }
  const Point caught{t + fast, 0.9 * v, (bite + grip) * w}, settled{t + fast + 0.12, v, 1.05 * w};
  const Point freed = grip > 0.0 ? Point{t + fast + kGripRelease, 0.925 * v, bite * w} : caught;      // the same point twice: no grip
  if (fresh) {
    double moving = style_.moving ? style_.landing[0] : slurred ? 0.3 : 0.0;
    moving += (kBack - moving) * std::exp(-(t - left_[s]) / kRinging);      // at rest on a ringing string, it would fight with it and scratch
    tracks_[s].count = 0;
    tracks_[s].add({t, moving * v, style_.landing[1] * w});
    set(s, {caught, freed, settled});
  } else if (!slurred) set(s, {{t + 0.3 * fast, 0.0, 0.6 * w}, caught, freed, settled});
  else set(s, {caught, freed, settled});
  if (kind == Articulation::Tremolo) later(std::max(fast, 0.7 / style_.tremoloRate), Shake, s, serial_);
}

void Bowed::remind(const Reminder& what) {
  const int s = what.a;
  if (what.what == Cleared) {
    if (fingered_[s] == what.b) strings_.damp(s, 0.0);
  } else if (what.what == Damp) {
    if (!under_[s]) strings_.damp(s, style_.damping);
  } else if (what.what == Beside) {
    if (fingered_[s] == what.b) beside(s);
  } else if (what.what == Lift) {
    if (lifts_ == what.b) {
      lifted_ = -1;
      letGo(what.a);
    }
  } else if (what.what == Bounced) {
    if (serial_ == what.b) under_[s] = false;
  } else if (serial_ == what.b && under_[s] && kind_[s] == Articulation::Tremolo) {
    direction_ = -direction_;
    const double t = now(), each = 1.0 / style_.tremoloRate, v = 0.9 * direction_ * pace(Articulation::Tremolo);
    const double w = weight(s, strings_.stopAt[s], Articulation::Tremolo);
    set(s, {{t + 0.15 * each, 0.0, 0.7 * w}, {t + 0.4 * each, v, w}});
    later(each, Shake, s, what.b);
  }
}

/// The bow comes to its end and goes back, under the same notes.
void Bowed::turn() {
  direction_ = -direction_;
  since_ = now();
  for (int s = 0; s < kStrings; ++s)
    if (under_[s] && kind_[s] != Articulation::Spiccato && kind_[s] != Articulation::Tremolo) reverse(s);
}

/// The bow stops on a string and goes on in the present direction, as softly as it can.
void Bowed::reverse(int s) {
  const double t = now(), fast = rise(s, 1.5), v = direction_ * pace(kind_[s]), w = weight(s, strings_.stopAt[s], kind_[s]);
  set(s, {{t + 0.35 * fast, 0.0, 0.7 * w}, {t + fast, 0.9 * v, w}, {t + fast + 0.1, v, 1.05 * w}});
}

// --- notes

/// The pitch and the level of a musician wander from one note to the next.
void Bowed::deviate() {
  stroke_ = {};
  if (variation_ > 0.0) {
    const auto about = [&](double spread) { return std::exp(variation_ * spread * chance_.mild()); };
    stroke_.force = about(kForceSpread), stroke_.speed = about(kSpeedSpread), stroke_.place = about(kPlaceSpread), stroke_.rise = about(kRiseSpread);
  }
  loud_ = own_.level;
  if (wander() <= 0.0) return;
  const double keep = std::exp(-std::max(0.0, now() - drifted_) / kDrift), rest = std::sqrt(1.0 - keep * keep);
  drifted_ = now();
  for (double& x : drift_) x = keep * x + rest * std::min(2.2, std::max(-2.2, chance_.normal()));
  loud_ = own_.level * (1.0 + wander() * kLevelDrift * drift_[1]);
}

/// The left hand goes to a stop, before the sound on a silent string.
/// from: the string of the note before in a slur, whose hand goes on; -1: none.
void Bowed::finger(int s, int stop, int from) {
  strings_.damp(s, 0.0);
  if (touched_[s] && !(under_[s] && kind_[s] == Articulation::Harmonic)) {
    strings_.touch(s, 0.0, 0.0);
    touched_[s] = false;
  }
  if (strings_.quiet(s)) strings_.jump(s, stop);
  else if (from == s) strings_.slide(s, stop, (std::abs(stop - strings_.stopAt[s]) <= kNear ? kGlide : kFall) * std::exp(kGlideSpread * slurs_.mild()));
  else strings_.stop(s, stop);
  Sway& hand = sways_[static_cast<std::size_t>(s)];
  if (from >= 0) hand.follow(sways_[static_cast<std::size_t>(from)]);
  else hand.start();
  cents_[s] = stop == 0 || wander() <= 0.0 ? 0.0 : own_.sharp + wander() * (kPitchDrift * drift_[0] + kPitchNote * std::min(2.2, std::max(-2.2, chance_.normal())));
  alone(s);
  beside_[s] = -1;
  ++fingered_[s];
  if (stop == 0) later(kBeside, Beside, s, fingered_[s]);
}

/// The next note of a slur on the same string: the bow gives a little while the finger moves.
void Bowed::slur(int s, int stop, Articulation kind) {
  const double t = now(), v = direction_ * pace(kind), w = weight(s, stop, kind), much = std::exp(kEaseSpread * slurs_.mild());
  set(s, {{t + kEased, (1.0 - std::min(0.6, kEaseSpeed * much)) * v, (1.0 - std::min(0.6, kEaseForce * much)) * w}, {t + kBackAgain, v, 1.05 * w}});
  strings_.damp(s, kFlesh * much * strings_.impedance(s));               // the finger that leaves, or comes, is soft
  later(kLeaving, Cleared, s, fingered_[s]);
}

/// No finger vibrates any more for string s.
void Bowed::alone(int s) {
  for (int& x : beside_)
    if (x == s) x = -1;
}

/// Vibrato of an open string under the bow: a finger comes on the string beside it, if that one is free. The octave on the next string
/// rings with the second partial of the open one; the highest string has no such neighbour, and the finger goes to its own pitch below.
void Bowed::beside(int s) {
  if (strings_.stopAt[s] != 0.0 || !under_[s] || kind_[s] == Articulation::Harmonic || kind_[s] == Articulation::Spiccato || depth_ <= 0.0) return;
  const bool top = s + 1 == kStrings;
  const int k = top ? s - 1 : s + 1, stop = top ? open(s) - open(k) : 12 - (open(k) - open(s));
  if (beside_[k] >= 0 || under_[k] || stop > strings_.reach(k)) return;
  strings_.damp(k, 0.0);
  finger(k, stop);
  beside_[k] = s;
}

void Bowed::noteOn(int note, int velocity) {
  const Articulation kind = articulation_;
  const double t = now();
  if (kind == Articulation::Pizzicato) {
    for (int s = 0; s < kStrings; ++s)
      if (under_[s]) leave(s);
    held_.keys.clear();
    hand_.clear();
    ++lifts_;
    lifted_ = -1;
    pizzicato_->noteOn(note, velocity);
    refused += pizzicato_->refused;
    pizzicato_->refused = 0;
    return;
  }
  const bool legato = kind == Articulation::ArcoLegato, sustain = kind == Articulation::ArcoSustain;
  ++lifts_;                                            // the bow that waited has its note
  const int lifted = lifted_;
  lifted_ = -1;
  if (lifted >= 0 && (!legato || lifted == note) && held_.find(lifted)) letGo(lifted);      // the same note again: only a new attack tells it
  held_.remove(note);
  kept_.remove(note);
  bool chord = t - latest_ < kFresh && kind != Articulation::Spiccato && lifted < 0;
  KeyList::Key* last = nullptr;                        // the newest of the other notes under the bow
  int others = 0;
  if (sustain) {
    int fresh = 0;
    for (auto& key : held_.keys) {
      if (!under_[key.string] || hand_.held(key.string) != key.note || kept_.find(key.note)) continue;
      const bool now = t - taken_[key.string] < kFresh;
      if (now || !fresh) last = &key;
      fresh += now;
    }
    if (fresh >= 2) {                                  // the bow has no third string
      ++refused;
      return;
    }
    // A key held is a double stop with this one, whenever it was pressed. A step above or below, it is more likely the end of a line whose
    // keys overlap a little: the hand would jump to another string for nothing.
    if (last && !fresh && std::abs(last->note - note) < kLeap) last = nullptr;
    if (last) {
      for (int k = 0; k < kStrings; ++k)
        if (under_[k] && k != last->string) {
          hand_.leave(k);
          leave(k);
        }
      if (join(note, velocity, kind, last, fresh > 0)) return;
      if (fresh) {
        ++refused;
        return;
      }
    }
    last = nullptr;                                    // alone, with its own stroke
    for (int k = 0; k < kStrings; ++k)
      if (under_[k]) leave(k);
  } else {
    for (auto& key : held_.keys)
      if (under_[key.string]) last = &key, ++others;
    if (chord && others && legato) {                   // one line: the top of a chord
      if (note < last->note) return;
      held_.remove(last->note);
      others = 0;
    } else if (chord && others) {
      if (others == 2 || !join(note, velocity, kind, last, true)) ++refused;
      return;
    } else chord = false;
  }
  const bool slurred = others && kind != Articulation::Spiccato && kind != Articulation::Tremolo;
  const int before = others ? last->string : -1;
  hand_.clear();
  int s = -1, stop = 0;
  if (kind == Articulation::Harmonic) s = harmonic(note, stop);
  else {
    s = hand_.place(note, nullptr, -1, before);
    if (s >= 0) harmonics_[s] = 0, stop = note - open(s);
  }
  if (s < 0) {
    ++refused;
    return;
  }
  latest_ = t;
  deviate();
  for (int k = 0; k < kStrings; ++k)
    if (under_[k] && k != s) leave(k, slurred);
  const bool turns = slurred && legato && t - since_ > kPhrase * style_.longest;      // better with a note than inside the next one
  if (turns) {
    direction_ = -direction_;
    since_ = t;
  } else if (!slurred && !(legato && chord)) {         // the rest of a chord does not turn the bow again
    if (under_[s] || t - left_[s] > kRetaken) direction_ = -direction_;      // else the string still moves with the last stroke
    since_ = t;
  }
  if (!moved_) {
    goal_ = std::max(0.25, velocity / 90.0);
    if (!under_[s]) level_ = goal_ * loud_;            // no other string is under the bow by now
  }
  finger(s, stop, slurred ? before : -1);
  if (kind == Articulation::Harmonic) {
    const double place = node(strings_.length(s, stop), harmonics_[s], style_.place[static_cast<std::size_t>(s)] * spot(s, kind) + 0.01);
    touched_[s] = place > 0.0 && strings_.touch(s, place, 0.5);
  }
  held_.set(note, s, velocity);
  if (turns && under_[s] && kind_[s] == kind) reverse(s);
  else if (slurred && under_[s] && kind_[s] == kind) slur(s, stop, kind);
  else attack(s, stop, velocity, kind, slurred);
  for (const auto& key : kept_.keys) held_.remove(key.note);                          // their keys are up: no slur goes back to them
  if (lifted >= 0 && lifted != note) held_.remove(lifted);
  kept_.keys.clear();
}

/// A second note under the bow, on a string beside the first. exchange: the first one may move to make room. False if there is no place.
bool Bowed::join(int note, int velocity, Articulation kind, KeyList::Key* with, bool exchange) {
  int s = hand_.place(note, nullptr, with->string);
  if (s < 0) {
    if (!exchange) return false;
    bool fresh[Hand::kMost] = {};
    fresh[with->string] = true;
    const Hand::Move move = hand_.exchange(note, fresh, true);
    if (move.from < 0) return false;                   // nor a second one farther away
    s = move.from;
    const int to = move.to, stop = with->note - open(to);
    hand_.leave(s);
    hand_.take(to, with->note);
    leave(s);
    with->string = to;
    harmonics_[to] = 0;
    finger(to, stop);
    attack(to, stop, with->velocity, kind, false);
    hand_.take(s, note);
  }
  harmonics_[s] = 0;
  finger(s, note - open(s));
  held_.set(note, s, velocity);
  attack(s, note - open(s), velocity, kind, false);
  return true;
}

/// String and stop of a harmonic that sounds at this note, or -1: natural ones first.
int Bowed::harmonic(int note, int& stop) {
  for (int artificial = 0; artificial < 2; ++artificial)
    for (int partial = 2; partial <= 5; ++partial) {
      int best = -1, lowest = 0;
      for (int s = 0; s < kStrings; ++s) {
        const double x = note - 12.0 * std::log2(partial) - open(s);
        const int whole = static_cast<int>(std::nearbyint(x));
        const bool natural = std::abs(x) < 0.3;
        if (natural == (artificial == 1) || (!natural && (partial != 4 || whole < 1 || whole > strings_.reach(s)))) continue;
        const double bow = style_.place[static_cast<std::size_t>(s)] * std::min(1.0, 1.8 / partial) * place_ + 0.01;
        const int at = natural ? 0 : whole;
        if ((best < 0 || at < lowest) && strings_.canTouch(s, at, partial, bow)) best = s, lowest = at;
      }
      if (best < 0) continue;
      stop = lowest;
      harmonics_[best] = partial;
      hand_.take(best, open(best) + stop);
      return best;
    }
  return -1;
}

void Bowed::noteOff(int note) {
  pizzicato_->noteOff(note);
  if (!held_.find(note)) return;
  if (pedal_) {                                        // the bow goes on until the next note
    kept_.set(note, 0);
    return;
  }
  const int s = held_.find(note)->string;
  if (under_[s] && kind_[s] == Articulation::ArcoLegato && hand_.held(s) == note && held_.keys.size() == 1 && now() - returned_ > kBridge) {
    lifted_ = note;                                    // the end of a phrase, or only of a key: the bow waits a little for the next one
    later(kBridge, Lift, note, ++lifts_);
    return;
  }
  letGo(note);
}

void Bowed::letGo(int note) {
  const int s = held_.find(note)->string;
  held_.remove(note);
  if (!under_[s] || kind_[s] == Articulation::Spiccato) return;
  if (hand_.held(s) == Hand::kNone || (harmonics_[s] == 0 && hand_.held(s) != note)) return;      // another key already moved this finger
  const Articulation kind = kind_[s];
  KeyList::Key* left = nullptr;
  for (auto& key : held_.keys)
    if (!under_[key.string] || key.string == s) left = &key;
  if (left && kind != Articulation::Harmonic && kind != Articulation::ArcoSustain) {      // back to a key that is still down, in the same bow
    returned_ = now();
    hand_.leave(s);
    int near = -1;
    for (int k = 0; k < kStrings; ++k)
      if (under_[k] && k != s) near = k;
    if (const int to = hand_.place(left->note, nullptr, near, s); to >= 0) {
      const int stop = left->note - open(to);
      left->string = to;
      harmonics_[to] = 0;
      if (to != s) {
        leave(s, true);
        finger(to, stop, s);
        attack(to, stop, left->velocity, kind, true);
      } else {
        finger(s, stop, s);
        slur(s, stop, kind);
      }
      return;
    }
  }
  hand_.leave(s);
  leave(s);
}

void Bowed::control(Control what, double value) {
  switch (what) {
    case Control::Dynamics:
      moved_ = value >= 0.0;
      if (moved_) goal_ = 0.25 + 1.15 * value;
      break;
    case Control::Vibrato:
      depth_ = 2.0 * value;
      for (int s = 0; s < kStrings; ++s) beside(s);
      break;
    case Control::VibratoRate:
      faster_ = 0.5 + value;
      break;
    case Control::BowPlace:                            // half way: the usual place
      place_ = value < 0.5 ? std::pow(kNearest, 1.0 - 2.0 * value) : std::pow(kFarthest, 2.0 * value - 1.0);
      break;
    case Control::Sustain:
      pedal_ = value >= 0.5;
      if (!pedal_) {
        for (const auto& key : kept_.keys)
          if (held_.find(key.note)) letGo(key.note);
        kept_.keys.clear();
      }
      pizzicato_->control(what, value);
      break;
    default:
      break;
  }
}

void Bowed::bend(double semitones) {
  wheel_ = 100.0 * semitones;
  pizzicato_->bend(semitones);
}

void Bowed::panic() {
  held_.keys.clear();
  kept_.keys.clear();
  hand_.clear();
  ++lifts_;
  lifted_ = -1;
  pedal_ = false;
  for (int s = 0; s < kStrings; ++s) {
    if (under_[s]) leave(s);
    strings_.damp(s, 5.0);
    ++fingered_[s];                                    // no slur ends any more
  }
  pizzicato_->panic();
}

// --- sound

void Bowed::run(int n, double* const* out) {
  const double fs = strings_.fs(), t0 = now(), seconds = n / fs;
  bool any = false;
  for (const bool x : under_) any = any || x;
  if (any && t0 - since_ > style_.longest) turn();
  const double before = level_;
  level_ += (goal_ * loud_ - before) * (1.0 - std::exp(-seconds / kSettle));
  if (any || !strings_.silent()) {
    double fast[kLongest], heavy[kLongest];
    const bool steady = std::abs(level_ - before) < 1e-12;
    for (int i = 0; i < n; ++i) {
      if (i && steady) {
        fast[i] = fast[0], heavy[i] = heavy[0];
        continue;
      }
      const double level = before + (level_ - before) * i / std::max(1, n - 1);
      fast[i] = style_.speed * std::pow(level, 0.7);
      heavy[i] = std::pow(level, 0.8);
    }
    bool moves = false;
    strings_.pressed = false;
    for (int s = 0; s < kStrings; ++s) {
      Track& track = tracks_[s];
      strings_.placed[s] = false;
      double *speed = strings_.bowSpeed[s], *force = strings_.bowForce[s];
      std::fill(speed, speed + n, 0.0);
      std::fill(force, force + n, 0.0);
      if (track.count == 0) continue;
      for (int i = 0; i < n; ++i) {
        const Point p = track.at(t0 + i / fs);
        speed[i] = p.speed * fast[i];
        force[i] = p.force * heavy[i];
        strings_.pressed = strings_.pressed || force[i] != 0.0;
      }
      int past = 0;
      while (track.count - past > 2 && track.points[past + 1].time < t0) ++past;
      if (past) {
        std::copy(track.points + past, track.points + track.count, track.points);
        track.count -= past;
      }
      if (!under_[s] && track.points[track.count - 1].time < t0) track.count = 0;
      if (!under_[s]) continue;
      const double usual = style_.place[static_cast<std::size_t>(s)], goal = usual * spot(s, kind_[s]) * closer(strings_.stopAt[s]), old = atPlace_[s];
      atPlace_[s] += (goal - old) * (1.0 - std::exp(-seconds / kTravel));
      if (std::abs(atPlace_[s] / usual - 1.0) > 0.02 || std::abs(old / usual - 1.0) > 0.02) {
        double* place = strings_.bowPlace[s];
        const double from = strings_.place(s, old), to = strings_.place(s, atPlace_[s]);
        for (int i = 0; i < n; ++i) place[i] = from + (to - from) * i / std::max(1, n - 1);
        strings_.placed[s] = moves = true;
      }
    }
    if (!moves) strings_.settleHair();
    for (int s = 0; s < kStrings; ++s) {
      const bool played = under_[s] && kind_[s] != Articulation::Harmonic;
      const bool moving = strings_.stopAt[s] > 0.0 && depth_ > 0.0 && (played || beside_[s] >= 0);
      strings_.sway[s] = wheel_ + cents_[s] + (moving ? sways_[static_cast<std::size_t>(s)].step(seconds, depth_, faster_) : 0.0);
    }
    strings_.run(n, out[0]);
  }
  if (!pizzicato_->silent()) pizzicato_->run(n, out);
}

}  // namespace vibestrings
