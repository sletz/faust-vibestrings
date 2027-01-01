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

struct FaustProgram::Zones : public UI {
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

// --- what all the programs have in common

FaustProgram::FaustProgram(std::unique_ptr<::dsp> program, int strings, double fs, const std::vector<double>& openLength)
    : strings_(strings), fs_(fs), openLength_(openLength), program_(std::move(program)), zones_(std::make_unique<Zones>()) {
  if (!program_) throw std::runtime_error("no Faust program for this instrument");
  program_->init(static_cast<int>(fs));
  program_->buildUserInterface(zones_.get());
  const int given = program_->getNumInputs(), heard = program_->getNumOutputs();
  each_ = given / strings;
  in_.assign(static_cast<std::size_t>(given) * kLongest, 0.0);
  out_.assign(static_cast<std::size_t>(heard) * kLongest, 0.0);
  for (int k = 0; k < given; ++k) inRows_.push_back(in_.data() + k * kLongest);
  for (int k = 0; k < heard; ++k) outRows_.push_back(out_.data() + k * kLongest);
  pushes_.reserve(64);
}

FaustProgram::~FaustProgram() = default;

void FaustProgram::set(int s, const char* name, double value) { *zones_->at.at("string " + std::to_string(s) + "/" + name) = value; }

void FaustProgram::control(const char* name, double value) { *zones_->at.at(name) = value; }

void FaustProgram::empty() {
  program_->instanceConstants(static_cast<int>(fs_));      // empties the lines, which are tables
  program_->instanceClear();
  pushes_.clear();
  still_ = 1 << 20;
  for (int s = 0; s < strings_; ++s) {
    if (zones_->at.count("string " + std::to_string(s) + "/pluck")) set(s, "pluck", plucks_[s] = 0);
    set(s, "set", 0);
    set(s, "damp", 0.0);
    set(s, "touch", 0.0);
    stopAt[s] = sway[s] = pace_[s] = swayed_[s] = 0.0;
    energy_[s] = leaving_[s] = 0.0;
  }
}

double FaustProgram::length(int s, double semitones) const { return openLength_[static_cast<std::size_t>(s)] * std::pow(2.0, -semitones / 12.0); }

void FaustProgram::strike(int s, const ContactLaw& law, double force, double samples) {
  set(s, "force", force);
  set(s, "stiffness", law.stiffness);
  set(s, "exponent", law.exponent);
  set(s, "crush", law.damping);
  set(s, "damp", 0.0);
  set(s, "pluck", ++plucks_[s]);
  leaving_[s] = samples;
  energy_[s] = 1.0;                                    // it sounds from now on
}

void FaustProgram::letGo(int s, const PluckProfile& profile, double force, double angle, double impedance) {
  const double samples = std::max(1.0, profile.releaseTime(force, impedance) * fs_);
  set(s, "across", std::cos(angle));
  set(s, "along", std::sin(angle));
  set(s, "samples", samples);
  set(s, "depth", profile.pressed(force));
  strike(s, profile.law, force, samples);
}

bool FaustProgram::silent() const {
  for (int s = 0; s < strings_; ++s)
    if (energy_[s] >= kQuiet || leaving_[s] > 0.0) return false;
  return still_ > 4096;
}

int FaustProgram::sounding() const {
  int count = 0;
  for (int s = 0; s < strings_; ++s) count += energy_[s] > 1e-9;
  return count;
}

void FaustProgram::show(Shown& out) const {
  out.strings = strings_;
  for (int s = 0; s < strings_; ++s) {
    out.stop[s] = stopAt[s];
    out.motion[s] = std::min(1.0, std::max(0.0, 1.0 + 0.4 * std::log10(motion(s) + 1e-12)));      // 1 for 1 N, 0 for 50 dB less
    out.bow[s] = 0.0;
  }
}

void FaustProgram::setCircuit(const Circuit& circuit) {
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

void FaustProgram::rest() {
  for (int s = 0; s < strings_; ++s) pitch_[s] = target_[s], swayed_[s] = sway[s];
  std::fill(out_.begin(), out_.end(), 0.0);
}

void FaustProgram::compute(int n, double* out) {
  program_->compute(n, inRows_.data(), outRows_.data());
  const double* body = outRows_[0];
  double most = 0.0;
  for (int i = 0; i < n; ++i) {
    out[i] += body[i];
    most = std::max(most, std::abs(body[i]));
  }
  still_ = most < kStill ? std::min(still_ + n, 1 << 20) : 0;
  for (int s = 0; s < strings_; ++s) {
    energy_[s] = outRows_[static_cast<std::size_t>(1 + s)][n - 1];
    leaving_[s] = std::max(0.0, leaving_[s] - n);
  }
}

// --- strings that are waves

FaustStrings::FaustStrings(const StringBank& bank, std::unique_ptr<::dsp> program, bool muted)
    : FaustProgram(std::move(program), bank.strings, bank.layout.fs, bank.openLength), bank_(bank), bowed_(each_ > 3) {
  if (muted) control("mute", 1.0);
  for (Table* x : {&bowSpeed, &bowForce, &bowPlace}) x->resize(bank_.strings, kLongest);
  clear();
}

std::unique_ptr<FaustStrings> FaustStrings::of(const std::string& instrument, const StringBank& bank, bool pizzicato, bool muted) {
  return std::make_unique<FaustStrings>(bank, makeProgram(instrument, pizzicato), muted);
}

void FaustStrings::clear() {
  empty();
  pressed = false;
  for (int s = 0; s < bank_.strings; ++s) {
    used_[s] = 0;
    slides_[s] = 0.0;
    target_[s] = pitch_[s] = bank_.offset(s, 0.0);
    placed[s] = false;
  }
}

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
  slides_[s] = 0.0;
}

void FaustStrings::slide(int s, double semitones, double seconds) {
  stop(s, semitones);
  slideFrom_[s] = pitch_[s];
  slid_[s] = 0.0;
  slides_[s] = std::max(1.0, seconds * fs());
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
  set(s, "share", std::min(p.dist * 2.0 * p.pitch / fs(), 0.45));
  letGo(s, profile, force, angle, p.impedance);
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

bool FaustStrings::silent() const { return !pressed && FaustProgram::silent(); }

void FaustStrings::show(Shown& out) const {
  FaustProgram::show(out);
  for (int s = 0; s < bank_.strings; ++s)
    if (bowed_ && pressed && bowForce[s][0] > 0.0) out.bow[s] = std::min(1.0, std::max(-1.0, bowSpeed[s][0]));
}

void FaustStrings::bends(int s, int n) {
  double* out = row(s, 0);
  const double a = pitch_[s], b = target_[s], from = swayed_[s], to = sway[s];
  const int set = used_[s];
  if (a == b && from == to) {
    std::fill(out, out + n, bank_.delay(s, set, a + from));
    return;
  }
  const int pieces = 1 + n / 64;
  const auto way = [&](double x) {
    if (slides_[s] <= 0.0) return a + (b < a ? -1.0 : 1.0) * std::min(pace_[s] * x, std::abs(b - a));
    const double share = std::min(1.0, (slid_[s] + x) / slides_[s]);
    return slideFrom_[s] + (b - slideFrom_[s]) * share * share * (3.0 - 2.0 * share);
  };
  const auto at = [&](double x) { return bank_.delay(s, set, way(x) + from + (to - from) * x / n); };
  double x0 = 0.0, y0 = at(0.0);
  int i = 0;
  for (int k = 1; k <= pieces; ++k) {
    const double x1 = double(n) * k / pieces, y1 = at(x1);
    for (; i < n && i <= x1; ++i) out[i] = y0 + (y1 - y0) / (x1 - x0) * (i - x0);
    x0 = x1;
    y0 = y1;
  }
  if (slides_[s] > 0.0) {
    pitch_[s] = way(n);
    slid_[s] += n;
    if (slid_[s] >= slides_[s]) slides_[s] = 0.0, pitch_[s] = b;
  } else pitch_[s] = pace_[s] * n >= std::abs(b - a) ? b : way(n);
  swayed_[s] = to;
}

void FaustStrings::run(int n, double* out) {
  if (silent() && pushes_.empty()) return rest();      // nothing to compute until the next gesture
  // of each string: bend, the end across and along, then speed, force and place of the bow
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
  compute(n, out);
}

// --- strings that are points, above their fingerboard

namespace {
constexpr double kPopForce = 3.0, kPopPlace = 0.215;         // of performance/slap.py: pull per N of an ordinary pluck, m from the bridge
constexpr double kThumbSpeed = 0.6;                          // m/s per N
constexpr double kThumbPlace = 0.255;                        // m
const ContactLaw kThumb{1.6e6, 1.5, 0.3};
const PluckProfile kHook{{6.0e5, 2.0, 1.0}, 0.25e-3, 0.40, 0.08};
}  // namespace

FaustBoard::FaustBoard(const BoardBank& bank, std::unique_ptr<::dsp> program)
    : FaustProgram(std::move(program), bank.strings, bank.fs, bank.openLength), bank_(bank) {
  clear();
}

std::unique_ptr<FaustBoard> FaustBoard::of(const std::string& instrument, const BoardBank& bank) {
  return std::make_unique<FaustBoard>(bank, makeProgram(instrument, false));
}

void FaustBoard::clear() {
  empty();
  for (int s = 0; s < bank_.strings; ++s) {
    target_[s] = pitch_[s] = bank_.offset(s, 0.0);
    end_[s][0] = end_[s][1] = 0.0;
    pulled_[s] = false;
  }
}

void FaustBoard::stop(int s, double semitones, double seconds) {
  set(s, "set", bank_.setOf(semitones));
  stopAt[s] = semitones;
  target_[s] = 100.0 * semitones + bank_.offset(s, semitones);
  pace_[s] = std::abs(target_[s] - pitch_[s]) / std::max(1.0, seconds * fs());
}

void FaustBoard::jump(int s, double semitones) {
  stop(s, semitones);
  pitch_[s] = target_[s];
  pace_[s] = 0.0;
}

void FaustBoard::pushEnd(int s, double seconds, double across, double along, double lifted) {
  if (!awake(s)) return;                               // nothing is computed that could move
  const int n = std::max(1, static_cast<int>(seconds * fs()));
  end_[s][0] += lifted;
  if (pushes_.size() < pushes_.capacity()) pushes_.push_back({s, n, across / n, along / n});      // metres here, not a speed
}

void FaustBoard::pull(int s, double force, double angle, const PluckProfile& profile, double place) {
  set(s, "place", place);
  set(s, "touch", 0.0);
  letGo(s, profile, force, angle, bank_.impedance[static_cast<std::size_t>(s)]);
  pulled_[s] = true;
}

void FaustBoard::slap(int s, double force) {
  if (2 * s >= bank_.strings) return pull(s, kPopForce * force, 0.0, kHook, kPopPlace);
  set(s, "place", kThumbPlace);
  strike(s, kThumb, kThumbSpeed * force, 1.0);         // the force of a thumb is its speed
}

bool FaustBoard::touch(int s, double place, double resistance) {
  set(s, "touch", resistance);
  if (resistance > 0.0) set(s, "touch place", place);
  return true;
}

double FaustBoard::motion(int s) const {
  const auto j = static_cast<std::size_t>(s);
  const double z = bank_.impedance[j], period = 2.0 * length(s, stopAt[s]) * bank_.density[j] / z * fs();
  return 2.0 * z * std::sqrt(std::max(0.0, energy_[s]) / period);
}

/// Pitch and end of a string during this call, from the finger and what it does.
void FaustBoard::lead(int s, int n) {
  const double a = pitch_[s], b = target_[s], from = swayed_[s], to = sway[s], way = b < a ? -1.0 : 1.0;
  double* const cents = row(s, 0);
  for (int i = 0; i < n; ++i) cents[i] = a + way * std::min(pace_[s] * (i + 1), std::abs(b - a)) + from + (to - from) * (i + 1) / n;
  if (pulled_[s]) set(s, "bent", cents[0] - a);        // the finger finds its place on the string as it is without vibrato
  pulled_[s] = false;
  pitch_[s] = pace_[s] * n >= std::abs(b - a) ? b : a + way * pace_[s] * n;
  swayed_[s] = to;
  double* const ends[2] = {row(s, 1), row(s, 2)};
  for (int axis = 0; axis < 2; ++axis) std::fill(ends[axis], ends[axis] + n, end_[s][axis]);
  for (Push& push : pushes_) {
    if (push.string != s || push.left <= 0) continue;
    for (int i = 0; i < n; ++i) {
      const int m = std::min(i + 1, push.left);
      ends[0][i] += push.across * m;
      ends[1][i] += push.along * m;
    }
    push.left -= std::min(push.left, n);
  }
  const bool back = std::abs(ends[0][n - 1]) <= 1e-9 && std::abs(ends[1][n - 1]) <= 1e-9;
  for (int axis = 0; axis < 2; ++axis) end_[s][axis] = back ? 0.0 : ends[axis][n - 1];
}

void FaustBoard::run(int n, double* out) {
  if (silent() && pushes_.empty()) return rest();
  for (int s = 0; s < bank_.strings; ++s) lead(s, n);
  pushes_.erase(std::remove_if(pushes_.begin(), pushes_.end(), [](const Push& x) { return x.left <= 0; }), pushes_.end());
  compute(n, out);
}

}  // namespace vibestrings
