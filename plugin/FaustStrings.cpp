// See FaustStrings.h. SPDX-License-Identifier: GPL-3.0-only

#include "FaustStrings.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "programs.h"

namespace vibestrings {

namespace {
constexpr double kQuiet = 1e-13;                       // of a string, as in WaveStrings::silent
constexpr double kStill = 1e-10;                       // Pa, of the body
}  // namespace

struct FaustStrings::Zones : public UI {
  std::vector<std::string> boxes;
  std::unordered_map<std::string, double*> at;
  void openTabBox(const char* x) override { boxes.push_back(x); }
  void openHorizontalBox(const char* x) override { boxes.push_back(x); }
  void openVerticalBox(const char* x) override { boxes.push_back(x); }
  void closeBox() override { boxes.pop_back(); }
  void add(const char* label, double* zone) { at[(boxes.size() > 1 ? boxes.back() + "/" : std::string()) + label] = zone; }
  void addButton(const char* x, double* z) override { add(x, z); }
  void addCheckButton(const char* x, double* z) override { add(x, z); }
  void addVerticalSlider(const char* x, double* z, double, double, double, double) override { add(x, z); }
  void addHorizontalSlider(const char* x, double* z, double, double, double, double) override { add(x, z); }
  void addNumEntry(const char* x, double* z, double, double, double, double) override { add(x, z); }
  void addHorizontalBargraph(const char* x, double* z, double, double) override { add(x, z); }
  void addVerticalBargraph(const char* x, double* z, double, double) override { add(x, z); }
  void addSoundfile(const char*, const char*, Soundfile**) override {}
  void declare(double*, const char*, const char*) override {}
};

FaustStrings::FaustStrings(const StringBank& bank, std::unique_ptr<::dsp> program, bool muted)
    : bank_(bank), program_(std::move(program)), zones_(std::make_unique<Zones>()) {
  if (!program_) throw std::runtime_error("no Faust program for this instrument");
  program_->init(static_cast<int>(bank_.layout.fs));
  program_->buildUserInterface(zones_.get());
  if (muted) *zones_->at.at("mute") = 1.0;
  given_ = program_->getNumInputs();
  heard_ = program_->getNumOutputs();
  bowed_ = given_ > 3 * bank_.strings;
  in_.assign(static_cast<std::size_t>(given_) * kLongest, 0.0);
  out_.assign(static_cast<std::size_t>(heard_) * kLongest, 0.0);
  for (int k = 0; k < given_; ++k) inRows_.push_back(in_.data() + k * kLongest);
  for (int k = 0; k < heard_; ++k) outRows_.push_back(out_.data() + k * kLongest);
  for (Table* x : {&bowSpeed, &bowForce, &bowPlace}) x->resize(bank_.strings, kLongest);
  pushes_.reserve(64);
  clear();
}

FaustStrings::~FaustStrings() = default;

std::unique_ptr<FaustStrings> FaustStrings::of(const std::string& instrument, const StringBank& bank, bool pizzicato, bool muted) {
  return std::make_unique<FaustStrings>(bank, makeProgram(instrument, pizzicato), muted);
}

void FaustStrings::set(int s, const char* name, double value) { *zones_->at.at("string " + std::to_string(s) + "/" + name) = value; }

void FaustStrings::clear() {
  program_->instanceConstants(static_cast<int>(fs()));      // empties the lines, which are tables
  program_->instanceClear();
  pushes_.clear();
  pressed = false;
  still_ = 1 << 20;
  for (int s = 0; s < bank_.strings; ++s) {
    used_[s] = 0;
    set(s, "set", 0);
    if (!bowed_) set(s, "pluck", plucks_[s] = 0);
    set(s, "damp", 0.0);
    set(s, "touch", 0.0);
    stopAt[s] = sway[s] = pace_[s] = swayed_[s] = 0.0;
    target_[s] = pitch_[s] = bank_.offset(s, 0.0);
    placed[s] = false;
    energy_[s] = leaving_[s] = 0.0;
  }
}

double FaustStrings::length(int s, double semitones) const { return bank_.openLength[static_cast<std::size_t>(s)] * std::pow(2.0, -semitones / 12.0); }

bool FaustStrings::canTouch(int s, double semitones, int partial, double nearest) const {
  const int k = bank_.setOf(s, semitones);
  const double at = node(length(s, semitones), partial, nearest);
  if (at <= 0.0) return false;
  const double o = bank_.place(s, k, at);
  return -bank_.set(k, s).nutGap <= o && o <= bank_.set(k, s).dist - 2;
}

void FaustStrings::stop(int s, double semitones, double seconds) {
  if (const int k = bank_.setOf(s, semitones); k != used_[s]) set(s, "set", used_[s] = k);
  stopAt[s] = semitones;
  target_[s] = 100.0 * semitones + bank_.offset(s, semitones);
  pace_[s] = std::abs(target_[s] - pitch_[s]) / std::max(1.0, seconds * fs());
}

void FaustStrings::jump(int s, double semitones) {
  stop(s, semitones);
  pitch_[s] = target_[s];
  pace_[s] = 0.0;
}

void FaustStrings::pushEnd(int s, double seconds, double across, double along, double) {
  const int n = std::max(1, static_cast<int>(seconds * fs()));
  if (pushes_.size() < pushes_.capacity()) pushes_.push_back({s, n, across / n * fs(), along / n * fs()});
}

void FaustStrings::pluck(int s, double force, double angle, const PluckProfile& profile) {
  const StringSet& p = bank_.set(used_[s], s);
  set(s, "force", force);
  set(s, "across", std::cos(angle));
  set(s, "along", std::sin(angle));
  set(s, "share", std::min(p.dist * 2.0 * p.pitch / fs(), 0.45));
  set(s, "stiffness", profile.law.stiffness);
  set(s, "exponent", profile.law.exponent);
  set(s, "crush", profile.law.damping);
  set(s, "samples", leaving_[s] = std::max(1.0, profile.releaseTime(force, p.impedance) * fs()));
  set(s, "depth", profile.pressed(force));
  set(s, "damp", 0.0);
  set(s, "pluck", ++plucks_[s]);
  energy_[s] = 1.0;                                    // it sounds from now on
}

void FaustStrings::damp(int s, double resistance) { set(s, "damp", resistance); }

bool FaustStrings::touch(int s, double place, double resistance) {
  if (resistance > 0.0) {
    const StringSet& p = bank_.set(used_[s], s);
    const double at = bank_.place(s, used_[s], place);
    if (at < -p.nutGap || at > p.dist - 2) return false;
    set(s, "touch place", at);
  }
  set(s, "touch", resistance);
  return true;
}

void FaustStrings::bow(int s) { set(s, "damp", 0.0); }

void FaustStrings::startHair(int s, double metres) { set(s, "hair", metres); }

bool FaustStrings::quiet(int s) const { return energy_[s] < 1e-6 && leaving_[s] <= 0.0; }

double FaustStrings::motion(int s) const {
  const StringSet& p = bank_.set(used_[s], s);
  return 2.0 * p.impedance * std::sqrt(std::max(0.0, energy_[s]) / p.period);
}

bool FaustStrings::silent() const {
  if (pressed) return false;
  for (int s = 0; s < bank_.strings; ++s)
    if (energy_[s] >= kQuiet || leaving_[s] > 0.0) return false;
  return still_ > 4096;
}

int FaustStrings::sounding() const {
  int count = 0;
  for (int s = 0; s < bank_.strings; ++s) count += energy_[s] > 1e-9;
  return count;
}

void FaustStrings::show(Shown& out) const {
  out.strings = bank_.strings;
  for (int s = 0; s < bank_.strings; ++s) {
    out.stop[s] = stopAt[s];
    out.motion[s] = std::min(1.0, std::max(0.0, 1.0 + 0.4 * std::log10(motion(s) + 1e-12)));      // 1 for 1 N, 0 for 50 dB less
    out.bow[s] = bowed_ && pressed && bowForce[s][0] > 0.0 ? std::min(1.0, std::max(-1.0, bowSpeed[s][0])) : 0.0;
  }
}

void FaustStrings::bends(int s, int n) {
  double* out = inRows_[static_cast<std::size_t>(s * (given_ / bank_.strings))];
  const double a = pitch_[s], b = target_[s], from = swayed_[s], to = sway[s];
  const int set = used_[s];
  if (a == b && from == to) {
    std::fill(out, out + n, bank_.delay(s, set, a + from));
    return;
  }
  const int pieces = 1 + n / 64;
  const auto way = [&](double x) { return a + (b < a ? -1.0 : 1.0) * std::min(pace_[s] * x, std::abs(b - a)); };
  const auto at = [&](double x) { return bank_.delay(s, set, way(x) + from + (to - from) * x / n); };
  double x0 = 0.0, y0 = at(0.0);
  int i = 0;
  for (int k = 1; k <= pieces; ++k) {
    const double x1 = double(n) * k / pieces, y1 = at(x1);
    for (; i < n && i <= x1; ++i) out[i] = y0 + (y1 - y0) / (x1 - x0) * (i - x0);
    x0 = x1;
    y0 = y1;
  }
  pitch_[s] = pace_[s] * n >= std::abs(b - a) ? b : way(n);
  swayed_[s] = to;
}

void FaustStrings::setCircuit(const Circuit& circuit) {
  const auto put = [&](const std::string& name, double value) {
    if (const auto found = zones_->at.find(name); found != zones_->at.end()) *found->second = value;
  };
  put("volume", circuit.volume);
  put("tone", circuit.tone);
  for (int k = 0; k < circuit.pickups; ++k) {
    put("selected " + std::to_string(k), circuit.selected[k]);
    put("level " + std::to_string(k), circuit.level[k]);
  }
}

void FaustStrings::run(int n, double* out) {
  if (silent() && pushes_.empty()) {                   // at rest: nothing to compute until the next gesture
    for (int s = 0; s < bank_.strings; ++s) pitch_[s] = target_[s], swayed_[s] = sway[s];
    std::fill(out_.begin(), out_.end(), 0.0);
    return;
  }
  const int each = given_ / bank_.strings;             // bend, the end across and along, then speed, force and place of the bow
  const auto row = [&](int s, int k) { return inRows_[static_cast<std::size_t>(s * each + k)]; };
  for (int s = 0; s < bank_.strings; ++s) {
    bends(s, n);
    for (int k = 1; k < 3; ++k) std::fill(row(s, k), row(s, k) + n, 0.0);
    if (!bowed_) continue;
    const auto give = [&](const Table& x, int k, bool on) {
      if (on) std::copy(x[s], x[s] + n, row(s, k));
      else std::fill(row(s, k), row(s, k) + n, 0.0);
    };
    give(bowSpeed, 3, pressed);
    give(bowForce, 4, pressed);
    give(bowPlace, 5, pressed && placed[s]);
  }
  for (Push& push : pushes_) {
    const int m = std::min(push.left, n);
    for (int i = 0; i < m; ++i) {
      row(push.string, 1)[i] += push.across;
      row(push.string, 2)[i] += push.along;
    }
    push.left -= m;
  }
  pushes_.erase(std::remove_if(pushes_.begin(), pushes_.end(), [](const Push& x) { return x.left <= 0; }), pushes_.end());
  program_->compute(n, inRows_.data(), outRows_.data());
  const double* body = outRows_[0];
  double most = 0.0;
  for (int i = 0; i < n; ++i) {
    out[i] += body[i];
    most = std::max(most, std::abs(body[i]));
  }
  still_ = most < kStill ? std::min(still_ + n, 1 << 20) : 0;
  for (int s = 0; s < bank_.strings; ++s) {
    energy_[s] = outRows_[static_cast<std::size_t>(1 + s)][n - 1];
    leaving_[s] = std::max(0.0, leaving_[s] - n);
  }
}

}  // namespace vibestrings
