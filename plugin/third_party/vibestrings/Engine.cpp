#include "Engine.h"

// Modified for Faust VibeStrings: see Engine.h.

#include <cmath>
#include <numeric>
#include <stdexcept>

#include "Denormals.h"
#include "Simd.h"

namespace vibestrings {

namespace {

constexpr int kGrid = 16;                    // samples of the strings: smallest step between two events, 0.2 or 0.3 ms
constexpr double kKnee = 0.7;                // of full scale: above it the output bends instead of being cut
constexpr double kHalf = 24.0;               // coefficients on each side of the resampler, at the lower rate

constexpr const char* kArticulations[] = {"normal", "palm mute", "harmonic", "legato", "arco legato", "pizzicato", "spiccato", "tremolo", "sul ponticello", "sul tasto", "arco sustain"};
constexpr const char* kControls[] = {"dynamics", "vibrato", "vibrato rate", "bow place", "sustain", "sostenuto", "soft"};

template <class F>
void lines(std::string_view text, F&& each) {
  while (!text.empty()) {
    const auto end = text.find('\n');
    each(text.substr(0, end));
    if (end == std::string_view::npos) break;
    text.remove_prefix(end + 1);
  }
}

double bessel(double x) {
  double sum = 1.0, term = 1.0;
  for (int k = 1; k < 60; ++k) sum += term *= (0.5 * x / k) * (0.5 * x / k);
  return sum;
}

}  // namespace

const char* nameOf(Articulation x) { return kArticulations[static_cast<int>(x)]; }
const char* nameOf(Control x) { return kControls[static_cast<int>(x)]; }

Event noteOn(int note, int velocity) {
  Event e;
  e.kind = Event::NoteOn;
  e.a = note;
  e.b = std::min(127, std::max(1, velocity));
  return e;
}
Event noteOff(int note) {
  Event e;
  e.kind = Event::NoteOff;
  e.a = note;
  return e;
}
Event bend(double semitones) {
  Event e;
  e.kind = Event::Bend;
  e.x = semitones;
  return e;
}
Event control(Control what, double value) {
  Event e;
  e.kind = Event::Control;
  e.a = static_cast<int>(what);
  e.x = value < 0.0 && what == Control::Dynamics ? -1.0 : std::min(1.0, std::max(0.0, value));
  return e;
}
Event articulation(Articulation what) {
  Event e;
  e.kind = Event::Articulation;
  e.a = static_cast<int>(what);
  return e;
}
Event panic() {
  Event e;
  e.kind = Event::Panic;
  return e;
}

// --- instrument

Instrument::Instrument(std::shared_ptr<const InstrumentFile> file, bool withMute) : file_(std::move(file)) {
  const InstrumentFile& f = *file_;
  const auto kind = f.text("kind");
  name = f.text("name");
  id = f.text("id");
  fs = f.number("fs");
  gain = f.number("gain");
  lowest = static_cast<int>(f.number("lowest"));
  highest = static_cast<int>(f.number("highest"));
  stereo = f.number("channels") == 2.0;
  lines(f.text("articulations"), [&](std::string_view x) {
    for (int k = 0; k < static_cast<int>(std::size(kArticulations)); ++k)
      if (x == kArticulations[k]) articulations.push_back(static_cast<Articulation>(k));
    if (x == "arco") articulations.insert(articulations.end(), {Articulation::ArcoLegato, Articulation::ArcoSustain});      // files of before the two
  });
  lines(f.text("controls"), [&](std::string_view x) {
    for (int k = 0; k < static_cast<int>(std::size(kControls)); ++k)
      if (x == kControls[k]) controls.push_back(static_cast<Control>(k));
  });
  if (kind != "plucked" && kind != "board" && kind != "bowed") throw std::runtime_error("this engine does not play this kind of instrument");
  pluck_ = std::make_unique<PluckStyle>(f);
  if (kind == "board") board_ = std::make_unique<BoardBank>(f);
  else if (kind == "bowed") {
    bow_ = std::make_unique<BowStyle>(f);
    on_ = withMute && mutes();
    strings_ = std::make_unique<StringBank>(f, "strings");
    pizzicato_ = std::make_unique<StringBank>(f, "pizzicato/strings");
    if (on_) gain *= f.number("muted/level");
    else if (mutes()) muted_ = std::make_shared<const Instrument>(file_, true);
  } else strings_ = std::make_unique<StringBank>(f, "strings");
  const auto count = pluck_->neck.tuning.size();
  if (pluck_->force.size() != count || pluck_->profile.size() != count) throw std::runtime_error("the file has strings that this engine does not play");
  if (!f.has("circuit/state")) {
    if (kind == "board") throw std::runtime_error("the file has no pickups");
    return;
  }
  electric = true;
  const auto coil = f.numbers("circuit/coil"), level = f.numbers("circuit/levels");
  const auto on = f.integers("circuit/selected"), table = f.integers("circuit/position_selected");
  circuit.pickups = static_cast<int>(coil.shape(0));
  if (circuit.pickups < 1 || circuit.pickups > kMostPickups) throw std::runtime_error("the file has more pickups than this engine plays");
  for (int k = 0; k < circuit.pickups; ++k) {
    const auto j = static_cast<std::size_t>(k);
    circuit.coil[k] = {coil(k, 0), coil(k, 1), coil(k, 2), coil(k, 3)};
    circuit.level[k] = j < level.size() ? level[j] : 1.0;
    circuit.selected[k] = j < on.size() && on[j] != 0;
  }
  const auto value = [&](const char* what) { return f.number(std::string("circuit/") + what); };
  circuit.volumePot = value("volume_pot");
  circuit.tonePot = value("tone_pot");
  circuit.toneCapacitor = value("tone_capacitor");
  circuit.blendPot = value("blend_pot");
  circuit.cable = value("cable");
  circuit.amplifier = value("amplifier");
  circuit.volume = value("volume");
  circuit.tone = value("tone");
  lines(f.text("circuit/pickups"), [&](std::string_view x) { pickups.emplace_back(x); });
  lines(f.text("circuit/positions"), [&](std::string_view x) { positions.emplace_back(x); });
  for (std::size_t p = 0; p < positions.size() && p < table.shape(0); ++p) {
    selected.emplace_back();
    for (std::size_t k = 0; k < table.shape(1); ++k) selected.back().push_back(table(p, k) != 0);
  }
}

std::unique_ptr<Voice> Instrument::voice(Schedule& schedule) const {
  if (board_) return std::make_unique<Plucked>(*pluck_, FaustBoard::of(id, *board_), board_->thumb, schedule);
  if (!bow_) return std::make_unique<Plucked>(*pluck_, FaustStrings::of(id, *strings_, false), false, schedule);
  auto finger = std::make_unique<Plucked>(*pluck_, FaustStrings::of(id, *pizzicato_, true, on_), false, schedule);
  return std::make_unique<Bowed>(*bow_, *strings_, FaustStrings::of(id, *strings_, false, on_), std::move(finger), schedule);
}

// --- rate

std::vector<double> Resampler::design(int up, int down, int& taps) {
  const double ratio = double(down) / up;              // from the rate of the strings to that of the host
  taps = 2 * static_cast<int>(std::ceil(kHalf * std::max(1.0, ratio)));
  const int n = taps * up;
  const double cut = 0.92 * std::min(1.0, 1.0 / ratio) / up, middle = 0.5 * (n - 1);
  std::vector<double> h(static_cast<std::size_t>(n)), bank(h.size());
  for (int k = 0; k < n; ++k) {
    const double x = k - middle, window = bessel(7.0 * std::sqrt(std::max(0.0, 1.0 - x * x / (middle * middle))));
    h[static_cast<std::size_t>(k)] = window * (x == 0.0 ? cut : std::sin(kPi * cut * x) / (kPi * x));
  }
  for (int p = 0; p < up; ++p) {
    double sum = 0.0;
    for (int m = 0; m < taps; ++m) sum += h[static_cast<std::size_t>(m * up + p)];
    for (int m = 0; m < taps; ++m) bank[static_cast<std::size_t>(p * taps + taps - 1 - m)] = h[static_cast<std::size_t>(m * up + p)] / sum;
  }
  return bank;
}

void Resampler::prepare(const InstrumentFile& file, double from, double to, int channels, int longest) {
  const int a = static_cast<int>(std::lround(from)), b = static_cast<int>(std::lround(to));
  if (a <= 0 || b <= 0) throw std::runtime_error("this sample rate cannot be used");
  up_ = b / std::gcd(a, b);
  down_ = a / std::gcd(a, b);
  channels_ = channels;
  taps_ = 1;
  delay_ = 0.0;
  if (up_ != down_) {
    const auto made = file.numbers("resample/" + std::to_string(b) + "/bank");
    if (made && static_cast<int>(made.shape(0)) == up_) {
      taps_ = static_cast<int>(made.shape(1));
      bank_.assign(made.begin(), made.end());
    } else bank_ = design(up_, down_, taps_);
    delay_ = 0.5 * (taps_ - 1.0 / up_) / a;
  }
  buffer_.resize(channels, 2 * taps_ + static_cast<int>(std::ceil(double(longest) * down_ / up_)) + 8);
  clear();
}

void Resampler::clear() {
  buffer_.clear();
  kept_ = taps_ - 1;
  first_ = phase_ = 0;
}

int Resampler::need(int n) const {
  if (up_ == down_) return n;
  const long long last = first_ + (phase_ + static_cast<long long>(n - 1) * down_) / up_ + taps_;
  return static_cast<int>(std::max(0ll, last - kept_));
}

void Resampler::give(int given, int n, double* const* out) {
  if (up_ == down_) {
    for (int ch = 0; ch < channels_; ++ch) std::copy(buffer_[ch], buffer_[ch] + n, out[ch]);
    return;
  }
  int first = first_, phase = phase_;
  for (int i = 0; i < n; ++i) {
    for (int ch = 0; ch < channels_; ++ch) out[ch][i] = dot(bank_.data() + static_cast<std::size_t>(phase) * static_cast<std::size_t>(taps_), buffer_[ch] + first, taps_);
    phase += down_;
    first += phase / up_;
    phase %= up_;
  }
  const int have = kept_ + given, used = std::min(first, have);
  for (int ch = 0; ch < channels_; ++ch) std::copy(buffer_[ch] + used, buffer_[ch] + have, buffer_[ch]);
  kept_ = have - used;
  first_ = first - used;
  phase_ = phase;
}

// --- engine

Engine::Engine(std::shared_ptr<const Instrument> instrument, double rate, int longest)
    : instrument_(std::move(instrument)), rate_(rate), longest_(std::max(1, longest)), channels_(instrument_->stereo ? 2 : 1),
      articulation_(instrument_->articulations.empty() ? Articulation::Normal : instrument_->articulations.front()) {
  schedule_.fs = instrument_->fs;
  voice_ = instrument_->voice(schedule_);
  voice_->articulate(articulation_);
  if (instrument_->electric) electric_ = dynamic_cast<Plucked*>(voice_.get());
  setCircuit(instrument_->circuit);
  resampler_.prepare(instrument_->file(), instrument_->fs, rate, channels_, longest_);
  std::fill(std::begin(held_), std::end(held_), -1.0);
}

int Engine::latency() const { return static_cast<int>(std::lround(resampler_.delay() * rate_)); }

void Engine::setCircuit(const Circuit& circuit) {
  if (electric_) electric_->setCircuit(circuit);
}

void Engine::show(Shown& out) const {
  if (const auto* bowed = dynamic_cast<const Bowed*>(voice_.get())) bowed->show(out);
  else if (const auto* plucked = dynamic_cast<const Plucked*>(voice_.get())) plucked->show(out);
}

void Engine::send(int offset, Event event) {
  event.time = static_cast<long long>(std::max(0, offset) * instrument_->fs / rate_);
  schedule_.add(event);
}

void Engine::reset() {
  schedule_.clear();
  resampler_.clear();
  voice_->clear();
  restore();
}

/// The controls and the articulation, given back to a voice that was cleared.
void Engine::restore() {
  for (int k = 0; k < static_cast<int>(std::size(held_)); ++k)
    if (held_[k] >= 0.0 && instrument_->has(static_cast<Control>(k))) voice_->control(static_cast<Control>(k), held_[k]);
  voice_->articulate(articulation_);
  voice_->bend(bend_);
}

void Engine::handle(const Event& e) {
  switch (e.kind) {
    case Event::NoteOn: {
      const int before = voice_->refused;
      voice_->noteOn(e.a, e.b);
      refused += voice_->refused - before;
      break;
    }
    case Event::NoteOff:
      voice_->noteOff(e.a);
      break;
    case Event::Bend:
      voice_->bend(bend_ = e.x);
      break;
    case Event::Control:
      if (!instrument_->has(static_cast<Control>(e.a))) break;
      held_[e.a] = e.x;
      voice_->control(static_cast<Control>(e.a), e.x);
      break;
    case Event::Articulation:
      if (!instrument_->has(static_cast<Articulation>(e.a))) break;
      voice_->articulate(articulation_ = static_cast<Articulation>(e.a));
      break;
    case Event::Device:
      break;
    case Event::Panic:
      voice_->panic();
      break;
    case Event::Later:
      e.later.voice->remind(e.later);
      break;
  }
}

void Engine::skip(int frames) {
  schedule_.now += static_cast<long long>(frames * instrument_->fs / rate_);
  while (schedule_.due())
    if (const Event e = schedule_.take(); e.kind == Event::Control || e.kind == Event::Bend || e.kind == Event::Articulation) handle(e);
}

/// n samples at the rate of the strings, into the resampler.
void Engine::strings(int n) {
  for (int at = 0; at < n;) {
    while (schedule_.due()) handle(schedule_.take());
    const int size = std::min({n - at, kLongest, static_cast<int>(std::max<long long>(kGrid, schedule_.until(kLongest)))});
    double* out[2] = {resampler_.room(0) + at, channels_ == 2 ? resampler_.room(1) + at : nullptr};
    for (int ch = 0; ch < channels_; ++ch) std::fill(out[ch], out[ch] + size, 0.0);
    voice_->run(size, out);
    at += size;
    schedule_.now += size;
  }
}

void Engine::process(double* left, double* right, int frames) {
  double* out[2] = {left, right};
  render(out, frames);
  for (int ch = 0; ch < channels_; ++ch) bent += bend(out[ch], frames);
  if (channels_ == 1) std::copy(left, left + frames, right);
}

int Engine::bend(double* x, int frames) {
  int count = 0;
  for (int i = 0; i < frames; ++i)
    if (const double size = std::abs(x[i]); size > kKnee) {
      x[i] = std::copysign(kKnee + (1.0 - kKnee) * std::tanh((size - kKnee) / (1.0 - kKnee)), x[i]);
      ++count;
    }
  return count;
}

void Engine::render(double* const* outputs, int frames) {
  const NoDenormals guard;
  (void)guard;
  for (int at = 0; at < frames;) {
    const int n = std::min(frames - at, longest_), need = resampler_.need(n);
    double* out[2] = {outputs[0] + at, channels_ == 2 ? outputs[1] + at : nullptr};
    strings(need);
    bool sound = true;
    for (int ch = 0; ch < channels_; ++ch) {
      const double* x = resampler_.room(ch);
      double sum = 0.0;
      for (int i = 0; i < need; ++i) sum += std::abs(x[i]);
      sound = sound && std::isfinite(sum);
    }
    if (!sound) {                                      // the strings are not stable: a new instrument, at rest
      ++faults;
      reset();
      for (int ch = 0; ch < channels_; ++ch) std::fill(out[ch], out[ch] + n, 0.0);
      at += n;
      continue;
    }
    resampler_.give(need, n, out);
    const double step = (volume_ - reached_) / std::max(1, n - 1);
    for (int ch = 0; ch < channels_; ++ch)
      for (int i = 0; i < n; ++i) out[ch][i] = out[ch][i] * instrument_->gain * (reached_ + step * i);
    reached_ = volume_;
    at += n;
  }
}

}  // namespace vibestrings
