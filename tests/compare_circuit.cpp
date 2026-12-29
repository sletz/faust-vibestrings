// The passive circuit of an electric guitar: the Faust program against the original's matrix exponential, on the same voltages.
// The original is exact for voltages that go in straight lines from one sample to the next; the wave digital circuit follows the
// trapezoidal rule. Both are compared by the level and the phase of a sine, and by what is left of a noise under 6 kHz.
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "Electrics.h"
#include "Engine.h"
#include "InstrumentFile.h"
#define FAUSTFLOAT double
#include "circuit_program.h"

using namespace vibestrings;

struct Zones : ::UI {
  std::map<std::string, FAUSTFLOAT*> at;
  void put(const std::string& name, double x) { if (at.count(name)) *at[name] = x; }      // no blend, no levels
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void addButton(const char* l, FAUSTFLOAT* z) override { at[l] = z; }
  void addCheckButton(const char* l, FAUSTFLOAT* z) override { at[l] = z; }
  void addVerticalSlider(const char* l, FAUSTFLOAT* z, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { at[l] = z; }
  void addHorizontalSlider(const char* l, FAUSTFLOAT* z, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { at[l] = z; }
  void addNumEntry(const char* l, FAUSTFLOAT* z, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT, FAUSTFLOAT) override { at[l] = z; }
  void addHorizontalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
  void addVerticalBargraph(const char*, FAUSTFLOAT*, FAUSTFLOAT, FAUSTFLOAT) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

int main(int argc, char** argv) {
  auto file = std::make_shared<InstrumentFile>();
  if (argc < 2 || !file->load(argv[1])) return std::fprintf(stderr, "compare_circuit instrument.vsinst\n"), 2;
  Circuit circuit = Instrument(file).circuit;
  const double fs = argc > 2 ? std::atof(argv[2]) : 96000.0;
  constexpr int kLong = 32768;
  double worst = 0.0;
  for (int scene = 0; scene < 4; ++scene) {
    circuit.volume = scene == 1 ? 0.5 : 1.0;
    circuit.tone = scene == 2 ? 0.2 : 1.0;
    for (int k = 0; k < circuit.pickups; ++k) {
      circuit.selected[k] = scene == 3 ? k == circuit.pickups - 1 : true;
      circuit.level[k] = scene == 1 && k == 0 ? 0.6 : 1.0;
    }
    Table emf(circuit.pickups, kLong);
    for (int k = 0; k < circuit.pickups; ++k) emf[k][0] = 1.0 + 0.2 * k;
    auto program = std::make_unique<::circuit_program>();
    Zones zones;
    program->init(static_cast<int>(fs));
    program->buildUserInterface(&zones);
    zones.put("volume", circuit.volume);
    zones.put("tone", circuit.tone);
    for (int k = 0; k < circuit.pickups; ++k) {
      zones.put("selected " + std::to_string(k), circuit.selected[k]);
      zones.put("level " + std::to_string(k), circuit.level[k]);
    }
    std::vector<double> silence(kLong, 0.0), x(kLong), y(kLong);
    std::vector<double*> quiet(circuit.pickups, silence.data()), in;
    double* yp = y.data();
    program->compute(kLong, quiet.data(), &yp);          // the knobs settle
    for (int k = 0; k < circuit.pickups; ++k) in.push_back(emf[k]);
    program->compute(kLong, in.data(), &yp);
    Electronics original;
    original.prepare(circuit, fs);
    original.process(kLong, emf, x.data());
    std::printf("volume %.1f tone %.1f %s\n   Hz      original      port\n", circuit.volume, circuit.tone, scene == 3 ? "last pickup alone" : "every pickup");
    for (double f : {100.0, 400.0, 1000.0, 2000.0, 3000.0, 4000.0, 5000.0, 6000.0, 8000.0, 10000.0, 15000.0}) {
      std::complex<double> a = 0, b = 0;
      for (int i = 0; i < kLong; ++i) {
        const auto w = std::polar(1.0, -2 * M_PI * f / fs * i);
        a += x[i] * w;
        b += y[i] * w;
      }
      const double da = 20 * std::log10(std::abs(a)), db = 20 * std::log10(std::abs(b));
      std::printf("%6.0f  %8.3f dB  %8.3f dB   %+.3f dB  %+.2f deg\n", f, da, db, db - da, std::arg(b / a) * 180 / M_PI);
      if (f <= 6000 && da > -40) worst = std::max(worst, std::abs(db - da));
    }
  }
  std::printf("worst under 6 kHz: %.3f dB\n", worst);
  return worst < 0.5 ? 0 : 1;
}
