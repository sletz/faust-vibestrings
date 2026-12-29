// The host of the plugin and of the page, offline: the phrase of an instrument, in a hall, to a WAV file (16 bits).
//   render instrument sound.wav [block=samples] [seconds=most] [setting=value ...]       settings by their number (StringsHost.h)
// Prints the peak, the level, the notes that no hand could play, and the time it took.
// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "StringsHost.h"

using namespace faustvibestrings;

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "render instrument sound.wav [setting=value ...]\n"), 2;
  constexpr int kRate = 48000, kMost = 4096;
  int block = 256;
  double longest = 1e9;
  StringsHost host;
  int number = std::atoi(argv[1]);
  host.set(kPlayed, number);
  for (int k : {kVibrato, kBridgeLevel, kNeckLevel}) host.set(k, usualOf(k, *instrument(number)));
  for (int k = 3; k < argc; ++k)
    if (const char* at = std::strchr(argv[k], '=')) {
      if (!std::strncmp(argv[k], "block=", 6)) block = std::min(kMost, std::max(1, std::atoi(at + 1)));
      else if (!std::strncmp(argv[k], "seconds=", 8)) longest = std::atof(at + 1);
      else host.set(std::atoi(argv[k]), std::atof(at + 1));
    }
  host.prepare(kRate, block);
  host.demo(true);
  const Phrase& p = phrase(number);
  double last = 0.0;
  for (int k = 0; k < p.count; ++k) last = std::max(last, p.notes[k].start + p.notes[k].length);
  const int blocks = static_cast<int>(std::min(longest, last + 3.0) * kRate / block);
  std::vector<std::int16_t> sound;
  double left[kMost], right[kMost], peak = 0.0, sum = 0.0;
  const auto begin = std::chrono::steady_clock::now();
  for (int b = 0; b < blocks; ++b) {
    host.process(left, right, block);
    for (int i = 0; i < block; ++i)
      for (const double x : {left[i], right[i]}) {
        peak = std::max(peak, std::abs(x));
        sum += x * x;
        sound.push_back(static_cast<std::int16_t>(std::lround(32767.0 * std::max(-1.0, std::min(1.0, x)))));
      }
  }
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(), seconds = blocks * double(block) / kRate;
  std::printf("%-28s %-52s %5.1f s  peak %5.3f  level %6.1f dB  %.3f of a core\n", instrument(number)->name.c_str(), p.title, seconds, peak,
              10 * std::log10(sum / double(sound.size())), took / seconds);
  std::FILE* out = std::fopen(argv[2], "wb");
  if (!out) return 1;
  const std::uint32_t bytes = static_cast<std::uint32_t>(sound.size() * 2);
  const auto u32 = [&](std::uint32_t x) { std::fwrite(&x, 4, 1, out); };
  const auto u16 = [&](std::uint16_t x) { std::fwrite(&x, 2, 1, out); };
  std::fwrite("RIFF", 1, 4, out), u32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, out), u32(16), u16(1), u16(2), u32(kRate), u32(kRate * 4), u16(4), u16(16);
  std::fwrite("data", 1, 4, out), u32(bytes), std::fwrite(sound.data(), 1, bytes, out);
  std::fclose(out);
  return std::isfinite(sum) && peak > 0.01 ? 0 : 1;
}
