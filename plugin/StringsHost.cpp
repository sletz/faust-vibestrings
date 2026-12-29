// See StringsHost.h. SPDX-License-Identifier: GPL-3.0-only

#include "StringsHost.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "Denormals.h"
#include "Instruments.h"
#include "programs.h"

namespace faustvibestrings {

std::unique_ptr<::dsp> new_room();

namespace {
constexpr double kSilence = -60.0;                     // dB, the lowest volume
constexpr double kFade = 0.05;                         // s, into a hall or out of it
constexpr Range kRanges[kSettings] = {
    {"Instrument", "", 0, 11, 1, 0},
    {"Articulation", "", 0, 19, 1, 0},
    {"Dynamics", "", -0.01, 1, 0.01, -0.01},           // below 0: the level follows the velocity
    {"Vibrato", "", 0, 1, 0.01, 0.5},
    {"Vibrato rate", "", 0, 1, 0.01, 0.5},
    {"Bow place", "", 0, 1, 0.01, 0.5},
    {"Mute", "", 0, 1, 1, 0},
    {"Volume", "dB", kSilence, 12, 0.1, 0},
    {"Guitar volume", "", 0, 1, 0.01, 1},
    {"Tone", "", 0, 1, 0.01, 1},
    {"Pickups", "", 0, 4, 1, 0},
    {"Bridge pickup", "", 0, 1, 0.01, 1},
    {"Neck pickup", "", 0, 1, 0.01, 1},
    {"Bend range", "st", 0, 2, 0.1, 2},
    {"Variation", "", 0, 1, 0.01, 0.5},
    {"Hall", "", 0, 4, 1, 2},
    {"Room level", "dB", -40, 12, 0.1, 0},
    {"Microphones", "", 0, 6, 1, 2},
    {"Mic. back", "m", -3, 20, 0.1, 3},
    {"Mic. height", "m", 0.5, 12, 0.1, 3},
    {"Seat angle", "deg", -90, 90, 1, 0},
    {"Seat distance", "m", 1, 10, 0.1, 3}};
/// The settings that are controls of the hands.
constexpr std::pair<int, vs::Control> kHands[] = {
    {kDynamics, vs::Control::Dynamics}, {kVibrato, vs::Control::Vibrato}, {kVibratoRate, vs::Control::VibratoRate}, {kBowPlace, vs::Control::BowPlace}};

double fromDecibels(double x) { return std::pow(10.0, x / 20.0); }
}  // namespace

const Range& rangeOf(int setting) { return kRanges[setting]; }

double usualOf(int setting, const vs::Instrument& instrument) {
  if (setting == kVibrato && !instrument.bowed()) return 0.0;
  if ((setting == kBridgeLevel || setting == kNeckLevel) && instrument.electric && instrument.circuit.blendPot > 0.0)
    return instrument.circuit.level[static_cast<std::size_t>(setting - kBridgeLevel)];
  return kRanges[setting].usual;
}

int instruments() { return static_cast<int>(embedded().size()); }

std::shared_ptr<const vs::Instrument> instrument(int number, bool muted) {
  static std::mutex one;
  static std::vector<std::shared_ptr<const vs::Instrument>> made(embedded().size());
  const std::lock_guard<std::mutex> turn(one);
  const auto k = static_cast<std::size_t>(std::clamp(number, 0, static_cast<int>(made.size()) - 1));
  if (!made[k]) {
    auto file = std::make_shared<vs::InstrumentFile>();
    if (!file->loadFromMemory(embedded()[k].data, embedded()[k].size)) throw std::runtime_error(file->error());
    made[k] = std::make_shared<const vs::Instrument>(std::move(file));
  }
  return muted && made[k]->muted() ? made[k]->muted() : made[k];
}

/// An instrument that plays, and what it was last told.
struct StringsHost::Seat {
  Seat(std::shared_ptr<const vs::Instrument> i, double rate, int longest) : instrument(i), engine(i, rate, longest), map(*i) { std::fill(std::begin(given), std::end(given), NAN); }
  std::shared_ptr<const vs::Instrument> instrument;
  vs::Engine engine;
  vs::MidiMap map;
  double given[std::size(kHands)];
  int articulation = -1;
};

/// The Faust program of the halls (dsp/room.dsp). It rests when no hall is chosen.
struct StringsHost::Hall : public UI {
  Hall(double rate, int longest) : program(new_room()), left(static_cast<std::size_t>(longest)), right(left), step(1.0 / (kFade * rate)) {
    program->init(static_cast<int>(std::lround(rate)));
    program->buildUserInterface(this);
  }
  void set(const char* name, double value) {
    for (const auto& [label, zone] : zones)
      if (!std::strcmp(label, name)) *zone = value;
  }
  /// x: the sound without a room; the outputs are replaced.
  void process(const double* x, double* l, double* r, int n, bool on) {
    if (!on && wet <= 0.0) {
      std::copy(x, x + n, l);
      std::copy(x, x + n, r);
      return;
    }
    double* in[] = {const_cast<double*>(x)};
    double* out[] = {left.data(), right.data()};
    if (on && wet <= 0.0) program->instanceClear();
    program->compute(n, in, out);
    for (int i = 0; i < n; ++i) {
      wet = std::clamp(wet + (on ? step : -step), 0.0, 1.0);
      l[i] = x[i] + wet * (left[static_cast<std::size_t>(i)] - x[i]);
      r[i] = x[i] + wet * (right[static_cast<std::size_t>(i)] - x[i]);
    }
  }
  std::unique_ptr<::dsp> program;
  std::vector<double> left, right;
  double step, wet = 0.0;
  std::vector<std::pair<const char*, double*>> zones;

  void add(const char* label, double* zone) { zones.emplace_back(label, zone); }
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void addButton(const char* l, double* z) override { add(l, z); }
  void addCheckButton(const char* l, double* z) override { add(l, z); }
  void addVerticalSlider(const char* l, double* z, double, double, double, double) override { add(l, z); }
  void addHorizontalSlider(const char* l, double* z, double, double, double, double) override { add(l, z); }
  void addNumEntry(const char* l, double* z, double, double, double, double) override { add(l, z); }
  void addHorizontalBargraph(const char*, double*, double, double) override {}
  void addVerticalBargraph(const char*, double*, double, double) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

StringsHost::StringsHost() {
  for (int k = 0; k < kSettings; ++k) settings_[static_cast<std::size_t>(k)].store(kRanges[k].usual);
  messages_.reserve(2048);
}

StringsHost::~StringsHost() {
  delete next_.load();
  delete done_.load();
  delete playing_;
}

// --- main

void StringsHost::prepare(double rate, int longest) {
  {
    const std::lock_guard<std::mutex> turn(main_);
    longest = std::max(longest, 16);
    if (rate == rate_ && longest == longest_) {
      stop();
      return;
    }
    rate_ = rate;
    longest_ = longest;
    delete std::exchange(playing_, nullptr);
    delete done_.exchange(nullptr);
    delete next_.exchange(nullptr);
    chosen_.reset();
    dry_.assign(static_cast<std::size_t>(longest), 0.0);
    old_ = dry_;
    hall_ = std::make_unique<Hall>(rate, longest);
  }
  refresh();
}

void StringsHost::refresh() {
  const std::lock_guard<std::mutex> turn(main_);
  delete done_.exchange(nullptr);
  const auto wanted = instrument(static_cast<int>(get(kPlayed)), get(kMute) > 0.5);
  if (longest_ == 0 || wanted == chosen_) return;
  auto seat = std::make_unique<Seat>(wanted, rate_, longest_);
  chosen_ = wanted;
  latency_.store(seat->engine.latency());
  delete next_.exchange(seat.release());
}

std::shared_ptr<const vs::Instrument> StringsHost::shown() const {
  const std::lock_guard<std::mutex> turn(main_);
  return chosen_ ? chosen_ : instrument(static_cast<int>(get(kPlayed)));
}

// --- audio

void StringsHost::midi(int offset, int status, int first, int second) {
  if (messages_.size() < messages_.capacity()) messages_.push_back({offset, status, first, second});
}

void StringsHost::send(Seat& seat, const Message& m) {
  const auto x = seat.map.read(m.status, m.first, m.second, get(kBendRange));
  using Meaning = vs::MidiMap::Meaning;
  if (x.kind == Meaning::Volume) midiVolume_ = x.volume;
  else if (x.kind == Meaning::Reset) {
    bend_ = 0.0;
    seat.engine.send(m.offset, vs::bend(0.0));
    seat.engine.send(m.offset, vs::control(vs::Control::Sustain, 0.0));
  } else if (x.kind == Meaning::Play) {
    seat.engine.send(m.offset, x.event);
    const auto key = [&](bool on) {
      auto& word = down_[x.event.a >> 6];
      word.store(on ? word.load() | bit(x.event.a) : word.load() & ~bit(x.event.a));
    };
    switch (x.event.kind) {
      case vs::Event::NoteOn: key(true); break;
      case vs::Event::NoteOff: key(false); break;
      case vs::Event::Bend: bend_ = x.event.x; break;
      case vs::Event::Panic: down_[0] = down_[1] = 0; break;
      case vs::Event::Articulation: {
        const auto& all = seat.instrument->articulations;
        const auto at = std::find(all.begin(), all.end(), static_cast<vs::Articulation>(x.event.a)) - all.begin();
        settings_[kArticulation].store(seat.articulation = static_cast<int>(at));
        moved_.fetch_or(1u << kArticulation);
        break;
      }
      case vs::Event::Control:
        for (std::size_t k = 0; k < std::size(kHands); ++k)
          if (static_cast<int>(kHands[k].second) == x.event.a) {
            settings_[static_cast<std::size_t>(kHands[k].first)].store(seat.given[k] = x.event.x);
            moved_.fetch_or(1u << kHands[k].first);
          }
        break;
      default: break;
    }
  }
}

/// The settings that have moved, the mouse, the phrase, then the messages.
void StringsHost::feed(Seat& seat, int frames) {
  for (std::size_t k = 0; k < std::size(kHands); ++k)
    if (const double x = get(kHands[k].first); x != seat.given[k]) {
      seat.given[k] = x;
      seat.engine.send(0, vs::control(kHands[k].second, x));
    }
  const auto& all = seat.instrument->articulations;
  const bool fresh = seat.articulation < 0;
  if (const int x = std::clamp(static_cast<int>(get(kArticulation)), 0, std::max(0, static_cast<int>(all.size()) - 1)); x != seat.articulation && !all.empty()) {
    seat.articulation = x;
    seat.engine.send(0, vs::articulation(all[static_cast<std::size_t>(x)]));
  }
  if (fresh) seat.engine.send(0, vs::bend(bend_));
  for (int w = 0; w < 2; ++w) {
    const std::uint64_t now = mouse_[w].load(), other = now ^ applied_[w];
    for (int b = 0; other && b < 64; ++b)
      if (other >> b & 1) send(seat, {0, now >> b & 1 ? 0x90 : 0x80, 64 * w + b, 100});
    applied_[w] = now;
  }
  if (const bool on = demo_.load(); on != demoOn_) {
    demoOn_ = on;
    time_ = 0.0;
    send(seat, {0, 0xB0, vs::MidiMap::kNotesOff, 0});
  } else if (on) {
    const Phrase& p = phrase(static_cast<int>(get(kPlayed)));
    const double to = time_ + frames / rate_;
    bool over = true;
    for (int off = 1; off >= 0; --off)                 // a string that plays twice is left before it is taken again
      for (int k = 0; k < p.count; ++k) {
        const Note& n = p.notes[k];
        const double at = off ? n.start + n.length : n.start;
        over = over && n.start + n.length + 1.0 < time_;
        if (at >= time_ && at < to) send(seat, {static_cast<int>((at - time_) * rate_), off ? 0x80 : 0x90, n.key, n.velocity});
      }
    time_ = to;
    if (over) demo_.store(false);
  }
  for (const Message& m : messages_) send(seat, m);
  messages_.clear();
  if (seat.instrument->electric) {
    vs::Circuit c = seat.instrument->circuit;
    c.tone = get(kTone);
    c.volume = get(kKnob);
    if (const auto at = static_cast<std::size_t>(std::max(0.0, get(kSwitch))); !seat.instrument->selected.empty()) {
      const auto& on = seat.instrument->selected[std::min(at, seat.instrument->selected.size() - 1)];
      for (int k = 0; k < c.pickups; ++k) c.selected[k] = on[static_cast<std::size_t>(k)];
    }
    if (c.blendPot > 0.0) c.level[0] = get(kBridgeLevel), c.level[1] = get(kNeckLevel);
    seat.engine.setCircuit(c);
  }
  seat.engine.setVariation(get(kVariation));
}

void StringsHost::play(Seat& seat, int frames) {
  double* out[2] = {dry_.data(), nullptr};
  seat.engine.render(out, frames);
}

void StringsHost::show(Seat& seat) {
  vs::Shown now;
  seat.engine.show(now);
  picture.strings.store(now.strings);
  for (int s = 0; s < now.strings; ++s) {
    picture.stop[s].store(static_cast<float>(now.stop[s]));
    picture.motion[s].store(static_cast<float>(now.motion[s]));
    picture.bow[s].store(static_cast<float>(now.bow[s]));
  }
}

void StringsHost::process(double* left, double* right, int frames) {
  using Clock = std::chrono::steady_clock;
  const auto begin = Clock::now();
  const vs::NoDenormals guard;
  (void)guard;
  if (frames > longest_ && longest_ > 0) {             // more than the host said: in pieces
    for (Message& m : messages_) m.offset = std::min(m.offset, longest_ - 1);
    for (int at = 0; at < frames; at += longest_) process(left + at, right + at, std::min(longest_, frames - at));
    return;
  }
  Seat* leaving = nullptr;
  if (!done_.load() && next_.load()) leaving = playing_, playing_ = next_.exchange(nullptr);
  if (!playing_) {
    std::fill(left, left + frames, 0.0);
    std::fill(right, right + frames, 0.0);
    messages_.clear();
    return;
  }
  if (leaving) down_[0] = down_[1] = applied_[0] = applied_[1] = 0;
  if (stop_.exchange(false)) {
    send(*playing_, {0, 0xB0, vs::MidiMap::kSoundOff, 0});
    mouse_[0] = mouse_[1] = applied_[0] = applied_[1] = 0;
    demoOn_ = false;
  }
  feed(*playing_, frames);
  play(*playing_, frames);
  if (leaving) {                                       // fades out while the new one starts
    std::swap(dry_, old_);
    play(*leaving, frames);
    for (int i = 0; i < frames; ++i) old_[static_cast<std::size_t>(i)] += (1.0 - (i + 1.0) / frames) * dry_[static_cast<std::size_t>(i)];
    std::swap(dry_, old_);
    done_.store(leaving);
  }
  const int hall = static_cast<int>(get(kHall));
  if (hall > 0) hall_->set("Hall", hall);
  hall_->set("Room level", get(kRoomLevel));
  hall_->set("Array", get(kArray));
  hall_->set("Microphones back", get(kArrayBack));
  hall_->set("Microphones height", get(kArrayHeight));
  hall_->set("Seat angle", get(kSeatAngle));
  hall_->set("Seat distance", get(kSeatDistance));
  hall_->process(dry_.data(), left, right, frames, hall > 0);
  const double decibels = get(kVolume), gain = decibels <= kSilence ? 0.0 : fromDecibels(decibels) * midiVolume_, from = gain_ < 0.0 ? gain : gain_;
  const double step = (gain - from) / std::max(1, frames - 1);
  for (double* x : {left, right}) {
    for (int i = 0; i < frames; ++i) x[i] *= from + step * i;
    vs::Engine::bend(x, frames);
  }
  gain_ = gain;
  show(*playing_);
  const double took = std::chrono::duration<double>(Clock::now() - begin).count() * rate_ / std::max(1, frames);
  smooth_ += 0.05 * (took - smooth_);
  load_.store(smooth_);
}

}  // namespace faustvibestrings
