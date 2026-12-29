// The host of the plugin (plugin/StringsHost.h) for the page: one instrument per WebAssembly module, 128 samples at a time.
// SPDX-License-Identifier: GPL-3.0-only

#include <emscripten.h>

#include <cstdio>
#include <memory>
#include <string>

#include "StringsHost.h"

using namespace faustvibestrings;

namespace {
constexpr int kBlock = 128;
std::unique_ptr<StringsHost> host;
double left[kBlock], right[kBlock];
float out[2 * kBlock], picture[1 + 3 * StringsPicture::kMost];

std::string list(const std::vector<std::string>& names) {
  std::string s = "[";
  for (const auto& n : names) s += (s.size() > 1 ? ",\"" : "\"") + n + "\"";
  return s + "]";
}
}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE void vs_start(double rate) {
  host = std::make_unique<StringsHost>();
  for (int k : {kVibrato, kBridgeLevel, kNeckLevel}) host->set(k, usualOf(k, *instrument(0)));
  host->prepare(rate, kBlock);
}
EMSCRIPTEN_KEEPALIVE void vs_set(int setting, double value) {
  host->set(setting, value);
  if (setting == kMute) host->refresh();
}
EMSCRIPTEN_KEEPALIVE double vs_get(int setting) { return host->get(setting); }
EMSCRIPTEN_KEEPALIVE void vs_midi(int status, int first, int second) { host->midi(0, status, first, second); }
EMSCRIPTEN_KEEPALIVE void vs_key(int note, int down) { host->key(note, down != 0); }
EMSCRIPTEN_KEEPALIVE void vs_demo(int on) { host->demo(on != 0); }
EMSCRIPTEN_KEEPALIVE int vs_playing() { return host->demo(); }
EMSCRIPTEN_KEEPALIVE void vs_stop() { host->stop(); }
EMSCRIPTEN_KEEPALIVE unsigned vs_moved() { return host->moved(); }
EMSCRIPTEN_KEEPALIVE int vs_sounds(int note) { return host->sounds(note); }

/// 128 samples of the left channel, then 128 of the right one.
EMSCRIPTEN_KEEPALIVE const float* vs_process() {
  host->process(left, right, kBlock);
  for (int i = 0; i < kBlock; ++i) out[i] = static_cast<float>(left[i]), out[kBlock + i] = static_cast<float>(right[i]);
  return out;
}

/// The number of strings, then the stop, the motion and the bow of each.
EMSCRIPTEN_KEEPALIVE const float* vs_picture() {
  const StringsPicture& p = host->picture;
  picture[0] = static_cast<float>(p.strings.load());
  for (int s = 0; s < StringsPicture::kMost; ++s) picture[1 + 3 * s] = p.stop[s].load(), picture[2 + 3 * s] = p.motion[s].load(), picture[3 + 3 * s] = p.bow[s].load();
  return picture;
}

/// What the page has to know to draw the instrument, as JSON.
EMSCRIPTEN_KEEPALIVE const char* vs_describe() {
  static std::string s;
  const auto x = instrument(0);
  std::vector<std::string> articulations;
  for (const auto a : x->articulations) articulations.push_back(vibestrings::nameOf(a));
  const auto tuning = x->file().integers("pluck/tuning");
  std::string usual;                                    // [setting, value] where the instrument has its own
  for (int k = 0; k < kSettings; ++k)
    if (const double value = usualOf(k, *x); value != rangeOf(k).usual) {
      char text[60];
      std::snprintf(text, sizeof text, "%s[%d,%g]", usual.empty() ? "" : ",", k, value);
      usual += text;
    }
  s = "{\"name\":\"" + x->name + "\",\"low\":" + std::to_string(x->lowest) + ",\"high\":" + std::to_string(x->highest) + ",\"tuning\":[";
  for (std::size_t k = 0; k < tuning.size(); ++k) s += (k ? "," : "") + std::to_string(static_cast<int>(tuning[k]));
  s += "],\"bowed\":" + std::to_string(x->bowed()) + ",\"fretted\":" + std::to_string(x->file().number("pluck/fretted") != 0.0) + ",\"electric\":" + std::to_string(x->electric) + ",\"mute\":" + std::to_string(x->muted() != nullptr) +
       ",\"blend\":" + std::to_string(x->electric && x->circuit.blendPot > 0.0) + ",\"articulations\":" + list(articulations) + ",\"positions\":" + list(x->positions) +
       ",\"usual\":[" + usual + "],\"first\":" + std::to_string(vibestrings::MidiMap(*x).firstSwitch) + ",\"phrase\":\"" + phrase(0).title + "\"}";
  return s.c_str();
}

/// The settings, the halls and the arrays of microphones, the same for all: JSON.
EMSCRIPTEN_KEEPALIVE const char* vs_settings() {
  static std::string s;
  s = "{\"settings\":[";
  for (int k = 0; k < kSettings; ++k) {
    const Range& r = rangeOf(k);
    char text[200];
    std::snprintf(text, sizeof text, "%s[\"%s\",\"%s\",%g,%g,%g,%g]", k ? "," : "", r.name, r.unit, r.low, r.high, r.step, r.usual);
    s += text;
  }
  s += "],\"halls\":" + list({std::begin(kHalls), std::end(kHalls)}) + ",\"arrays\":" + list({std::begin(kArrays), std::end(kArrays)}) + "}";
  return s.c_str();
}
}
