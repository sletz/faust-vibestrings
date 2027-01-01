// The Faust strings under a bow against the kernel of VibeStrings, sample by sample: the same strokes on both.
//   compare_bow original.vsinst port.vsinst [force]
// Hair that sticks and slips makes the smallest rounding grow. So the last column compares the original with itself, its bow pressed harder by
// one part in 10^14: a port cannot do better than that.
// SPDX-License-Identifier: GPL-3.0-only

#include <cmath>
#include <cstdio>
#include <string>

#include "ported.h"

using namespace vibestrings;

namespace {
std::vector<double> x, y, z;
std::size_t from = 0;

struct Stroke {
  double speed, force, place;                          // m/s, N, samples towards the bridge
  double rise = 0.03;                                  // s
};

template <class Strings>
void play(Strings& it, const Stroke* strokes, int samples, int block, std::vector<double>& out, double harder = 1.0) {
  for (int done = 0; done < samples; done += block) {
    const int n = std::min(block, samples - done);
    it.pressed = false;
    for (int s = 0; s < 4; ++s) {
      it.placed[s] = strokes[s].place != 0.0;
      for (int i = 0; i < n; ++i) {
        const double on = std::min(1.0, (done + i) / (strokes[s].rise * it.fs()));
        it.bowSpeed[s][i] = strokes[s].speed * on;
        it.bowForce[s][i] = strokes[s].force * harder;
        it.bowPlace[s][i] = strokes[s].place * on;
      }
      it.pressed = it.pressed || strokes[s].force > 0.0;
    }
    if (!it.placed[0] && !it.placed[1] && !it.placed[2] && !it.placed[3]) it.settleHair();
    double p[kLongest] = {};
    if constexpr (std::is_same_v<Strings, WaveStrings>) {
      Table none;
      it.run(n, p, none);
    } else it.run(n, p);
    out.insert(out.end(), p, p + n);
  }
}

double loud(const std::vector<double>& v, std::size_t a, std::size_t b) {
  double sum = 0.0;
  for (std::size_t i = a; i < b; ++i) sum += v[i] * v[i];
  return 10 * std::log10(sum / double(b - a) + 1e-300);
}

// Passages that differ in their first 10 ms by more than -80 dB, and by 6 dB more than the original from itself: with the hair of
// VibeStrings 0.2.0, just after a finger lands six semitones higher on the violin, one part in 10^15 of bow force moved the original by -72 dB.
int gFar = 0;

/// Milliseconds before two sounds differ by more than -80 dB of the highest peak, and their levels over the second half.
void report(const char* name, double fs, bool glides = false) {
  double high = 0.0;
  for (std::size_t i = from; i < x.size(); ++i) high = std::max(high, std::abs(x[i]));
  const std::size_t half = (from + x.size()) / 2;
  const auto agree = [&](const std::vector<double>& v) {
    std::size_t i = from;
    while (i < x.size() && std::abs(x[i] - v[i]) <= 1e-4 * high) ++i;
    return 1000.0 * double(i - from) / fs;
  };
  const auto early = [&](const std::vector<double>& v) {
    double e = 0.0;
    for (std::size_t i = from; i < from + std::size_t(0.01 * fs); ++i) e = std::max(e, std::abs(x[i] - v[i]));
    return high > 0.0 ? 20 * std::log10(e / high + 1e-20) : -400.0;
  };
  std::printf("%-26s %8.3g Pa   port %5.0f ms, first 10 ms %6.0f dB, level %+.2f dB   original against itself %5.0f ms, %6.0f dB, level %+.2f dB\n", name, high, agree(y), early(y),
              loud(y, half, x.size()) - loud(x, half, x.size()), agree(z), early(z), loud(z, half, x.size()) - loud(x, half, x.size()));
  gFar += !glides && !(early(y) <= std::max(-80.0, early(z) + 6.0));
  from = x.size();
}
}  // namespace

int main(int argc, char** argv) {
  InstrumentFile file;
  ported::InstrumentFile small;
  if (argc < 3 || !file.load(argv[1]) || !small.load(argv[2])) return std::printf("compare_bow original.vsinst port.vsinst [force]\n"), 1;
  const StringBank bank(file, "strings");
  WaveStrings original(bank, true), other(bank, true);
  const ported::StringBank own(small, "strings");
  const auto held = ported::FaustStrings::of(std::string(file.text("id")), own, false);
  ported::FaustStrings& faust = *held;
  const auto all = [&](const auto& f) { f(original), f(other), f(faust); };
  const auto strokes = [&](std::initializer_list<Stroke> list, double seconds, int block = 64) {
    Stroke four[4] = {};
    std::copy(list.begin(), list.end(), four);
    const int n = static_cast<int>(seconds * bank.layout.fs);
    play(original, four, n, block, x);
    play(other, four, n, block, z, 1.0 + 1e-14);
    play(faust, four, n, block, y);
  };
  const double f = bank.strings == 4 && bank.layout.fs > 0 ? (argc > 3 ? std::atof(argv[3]) : 0.6) : 0.6;
  const auto start = [&] {
    all([&](auto& it) {
      it.clear();
      for (int s = 0; s < 4; ++s) it.bow(s), it.startHair(s, 0.1 + 0.2 * s);
    });
    from = x.size();
  };
  const double fs = bank.layout.fs;
  std::printf("%s\n", std::string(file.text("id")).c_str());
  const char* names[] = {"the lowest string", "the next one", "the third", "the highest"};
  for (int s = 0; s < 4; ++s) {
    start();
    Stroke one[4] = {};
    one[s] = {0.3, f, 0};
    strokes({one[0], one[1], one[2], one[3]}, 0.5), report(names[s], fs);
  }
  start(), strokes({{-0.3, f, 0}, {-0.3, f, 0}}, 0.3), report("two strings, up bow", fs);
  start(), strokes({{0.3, f, 0}}, 0.03), from = x.size(), strokes({}, 0.2), report("the bow leaves", fs);
  strokes({{0.3, f, 0}}, 0.1), report("and comes back", fs);
  const double places[] = {0.4, 2.0, -3.0, -5.2};
  for (const double at : places) {
    start(), strokes({{0.3, f, at}}, 0.2);
    char name[64];
    std::snprintf(name, sizeof name, "the bow %.1f samples aside", at), report(name, fs);
  }
  for (const double to : {2.0, 6.0, 14.0}) {
    start(), strokes({{0, 0, 0}, {0.3, f, 0}}, 0.03), from = x.size();
    all([&](auto& it) { it.jump(1, to); });
    strokes({{0, 0, 0}, {0.3, f, 0}}, 0.2);
    char name[64];
    std::snprintf(name, sizeof name, "%.0f semitones higher", to), report(name, fs, to > 6.0);      // the bow glides to its new place: docs/port.md
  }
  start();
  all([&](auto& it) { it.jump(1, 2.0); });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.03), from = x.size();
  all([&](auto& it) { it.stop(1, 4.0, 0.004), it.pushEnd(1, 0.004, 1e-4, 3e-4, 0.0); });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.2, 17), report("a finger, blocks of 17", fs);
  start();
  all([&](auto& it) { it.jump(1, 2.0); });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.03), from = x.size();
  all([&](auto& it) { it.stop(1, 4.0, 0.03), it.sway[1] = 12.0; });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.2), report("a slide", fs);
  start();
  all([&](auto& it) { it.jump(1, 2.0); });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.03), from = x.size();
  all([&](auto& it) { it.slide(1, 4.0, 0.022), it.damp(1, 0.2 * it.impedance(1)); });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.012, 17);
  all([&](auto& it) { it.damp(1, 0.0); });
  strokes({{0, 0, 0}, {0.3, f, 0}}, 0.2, 17), report("a slur", fs);
  start(), strokes({{0.3, f, 0}}, 0.03), from = x.size();
  all([&](auto& it) { it.damp(0, 4.0); });
  strokes({}, 0.2), report("damped", fs);
  start();
  all([&](auto& it) { it.touch(2, it.length(2, 0.0) / 3, 0.5); });
  strokes({{0, 0, 0}, {0, 0, 0}, {0.3, f, 0}}, 0.4), report("a harmonic", fs);
  if (gFar) std::printf("%d passages differ too much in their first 10 ms\n", gFar);
  return gFar != 0;
}
