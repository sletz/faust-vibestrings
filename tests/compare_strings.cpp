// The Faust strings against the kernel of VibeStrings, sample by sample: the same calls at the same samples on both.
//   compare_strings original.vsinst port.vsinst [pizz]
// SPDX-License-Identifier: GPL-3.0-only

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "ported.h"

using namespace vibestrings;

namespace {
int gLate = 0;                                          // samples of delay of the pickups
int gFar = 0;                                           // passages that differ by more than -60 dB
struct Both {
  WaveStrings& a;
  ported::FaustStrings& b;
  int pickups;
  std::vector<double> x, y;
  int voices;
  double worst = 0.0, peak = 0.0;
  void run(int samples, int block = 64) {
    for (int done = 0; done < samples; done += block) {
      const int n = std::min(block, samples - done);
      double pa[kLongest] = {}, pb[kLongest] = {};
      Table ea;
      ea.resize(4, kLongest);
      a.run(n, pa, ea);
      b.run(n, pb);
      const double* coils[3] = {};                       // of the program: after the output and the energies
      for (int k = 0; k < 3 && k < pickups; ++k) coils[k] = b.output(1 + voices + k);
      const auto eb = [&](int k, int i) { return coils[k] ? coils[k][i] : 0.0; };
      for (int i = 0; i < n; ++i) {
        x.push_back(pickups ? ea[0][i] + 1.3 * ea[1][i] + 0.7 * ea[2][i] : pa[i]);
        y.push_back(pickups ? eb(0, i) + 1.3 * eb(1, i) + 0.7 * eb(2, i) : pb[i]);
      }
    }
  }
  void report(const char* name) {
    double most = 0.0, high = 0.0;
    int first = -1;
    static std::size_t from = 0;
    for (std::size_t i = from; i + gLate < x.size(); ++i) {
      const double e = std::abs(x[i] - y[i + gLate]);
      if (e > most) most = e;
      high = std::max(high, std::abs(x[i]));
      if (first < 0 && e > 1e-6 * std::max(1e-30, high)) first = int(i);
    }
    std::printf("%-28s peak %-12.6g difference %-10.3g %7.1f dB  first > 1e-6: %d\n", name, high, most, 20 * std::log10(most / high + 1e-300), first < 0 ? -1 : int(first - from));
    gFar += !(most <= 1e-3 * high);
    from = x.size() - gLate;
  }
};
}  // namespace

int main(int argc, char** argv) {
  InstrumentFile file;
  if (argc < 3 || !file.load(argv[1])) {
    std::printf("%s cannot be read\n", argv[1]);
    return 1;
  }
  const std::string id(file.text("id"));
  const bool pizz = argc > 3 && !std::strcmp(argv[3], "pizz");
  const StringBank bank(file, pizz ? "pizzicato/strings" : "strings");
  WaveStrings original(bank, true);
  ported::InstrumentFile small;
  if (!small.load(argv[2])) return std::printf("%s cannot be read\n", argv[2]), 1;
  const ported::StringBank own(small, pizz ? "pizzicato/strings" : "strings");
  const auto held = ported::FaustStrings::of(id, own, pizz);
  ported::FaustStrings& faust = *held;
  int pickups = 0;
  for (const int k : bank.coilPickup) pickups = std::max(pickups, k + 1);
  gLate = pickups ? 1 : 0;
  Both both{original, faust, pickups, {}, {}, bank.strings};
  const auto all = [&](const auto& f) { f(original), f(faust); };
  const auto profiles = file.numbers("pluck/profile");
  struct Profile {                                       // the same for both
    const double* row;
    operator PluckProfile() const { return PluckProfile::from(row); }
    operator ported::PluckProfile() const { return ported::PluckProfile::from(row); }
  };
  const auto profile = [&](int s) { return Profile{profiles.row(s)}; };
  const int last = bank.strings - 1;
  both.run(100);
  all([&](auto& x) { x.jump(0, 0); x.pluck(0, 2.0, 0.6, profile(0)); });
  both.run(20000);
  both.report("open string");
  all([&](auto& x) { x.jump(1, 3.0); x.sway[1] = 0; x.pluck(1, 3.0, 0.9, profile(1)); });
  both.run(300);
  all([&](auto& x) { x.pluck(last, 1.0, -0.9, profile(last)); x.sway[1] = 30; });
  both.run(20000);
  both.report("three strings, a bend");
  all([&](auto& x) { x.jump(0, 12.0); x.pluck(0, 4.0, 0.5, profile(0)); });
  both.run(10000);
  both.report("new stop and pluck");
  all([&](auto& x) { x.stop(0, 5.0); });
  both.run(10000);
  both.report("lower without a pluck");
  all([&](auto& x) { x.stop(0, 14.0); x.pushEnd(0, 0.004, 1e-4, 3e-4, 0.0); });
  both.run(10000);
  both.report("hammered on");
  all([&](auto& x) { x.pluck(0, 2.0, 0.5, profile(0)); });
  both.run(10000, 17);
  both.report("again, blocks of 17");
  all([&](auto& x) { x.damp(0, 2.0); });
  both.run(10000);
  both.report("damped");
  double nearest = 0.05;
  all([&](auto& x) { x.jump(1, 0.0); std::printf(" touch %d", x.touch(1, node(x.length(1, 0.0), 3, nearest), 1.0)); x.pluck(1, 3.0, 0.5, profile(1)); });
  std::printf("\n");
  both.run(3000);
  both.report("harmonic, the finger on");
  all([&](auto& x) { x.touch(1, 0.0, 0.0); });
  both.run(10000);
  both.report("harmonic, the finger off");
  std::printf("motion %g %g  sounding %d %d\n", original.motion(1), faust.motion(1), original.sounding(), faust.sounding());
  if (gFar) std::printf("%d passages differ by more than -60 dB\n", gFar);
  return gFar != 0;
}
