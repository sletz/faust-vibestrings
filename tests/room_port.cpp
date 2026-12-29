// The response of a hall of the port (dsp/room.dsp) to one sample of 1, once its controls have settled: pairs of doubles.
//   room_port hall array sound.f64
#define FAUSTFLOAT double
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "room_dsp.h"

struct Set : UI {
  const char* name;
  double value;
  Set(const char* n, double v) : name(n), value(v) {}
  void put(const char* label, double* zone) { if (!std::strcmp(label, name)) *zone = value; }
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void addButton(const char* l, double* z) override { put(l, z); }
  void addCheckButton(const char* l, double* z) override { put(l, z); }
  void addVerticalSlider(const char* l, double* z, double, double, double, double) override { put(l, z); }
  void addHorizontalSlider(const char* l, double* z, double, double, double, double) override { put(l, z); }
  void addNumEntry(const char* l, double* z, double, double, double, double) override { put(l, z); }
  void addHorizontalBargraph(const char*, double*, double, double) override {}
  void addVerticalBargraph(const char*, double*, double, double) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

int main(int argc, char** argv) {
  if (argc < 4) return 2;
  auto room = std::make_unique<room_dsp>();
  room->init(48000);
  Set hall("Hall", std::atof(argv[1])), array("Array", std::atof(argv[2]));
  room->buildUserInterface(&hall);
  room->buildUserInterface(&array);
  std::FILE* out = std::fopen(argv[3], "wb");
  std::vector<double> x(256), left(256), right(256);
  double *in[] = {x.data()}, *outs[] = {left.data(), right.data()};
  for (int block = -188; block < 750; ++block) {
    x[0] = block == 0;
    room->compute(256, in, outs);
    for (int i = 0; i < 256 && block >= 0; ++i) {
      const double two[2] = {left[i], right[i]};
      std::fwrite(two, sizeof(double), 2, out);
    }
  }
  std::fclose(out);
}
