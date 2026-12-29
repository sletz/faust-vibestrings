// The response of a hall of VibeStrings to one sample of 1, with its usual seat and microphones: pairs of doubles.
//   room_original hall array sound.f64
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Placement.h"

int main(int argc, char** argv) {
  if (argc < 4) return 2;
  vibestrings::Scene scene;
  scene.hall = static_cast<vibestrings::Hall>(std::atoi(argv[1]));
  scene.array = static_cast<vibestrings::Array>(std::atoi(argv[2]));
  vibestrings::Placement place(1, false, 48000.0, 256);
  place.set(scene, true);
  std::FILE* out = std::fopen(argv[3], "wb");
  std::vector<double> x(256), left(256), right(256);
  const double* sources[] = {x.data()};
  for (int block = 0; block < 750; ++block) {
    x[0] = block == 0;
    place.process(sources, left.data(), right.data(), 256, 1.0);
    for (int i = 0; i < 256; ++i) {
      const double two[2] = {left[i], right[i]};
      std::fwrite(two, sizeof(double), 2, out);
    }
  }
  std::fclose(out);
}
