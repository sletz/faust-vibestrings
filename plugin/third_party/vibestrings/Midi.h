// What the MIDI messages mean for an instrument. The same meaning as in the Play tab: python/vibestrings/live/midi.py.

#pragma once

#include <array>
#include <cstdint>

#include "Engine.h"

namespace vibestrings {

/// MIDI bytes to the events of an engine. MIDI 1.0 only: no MPE and no aftertouch.
class MidiMap {
public:
  static constexpr int kVolume = 7, kSoundOff = 120, kReset = 121, kNotesOff = 123;

  struct Meaning {
    enum Kind { Nothing, Play, Volume, Reset } kind = Nothing;       // Reset: the wheel and the sustain pedal are back at rest
    Event event;
    double volume = 1.0;
  };

  MidiMap() { ofNote_.fill(-1); }
  explicit MidiMap(const Instrument& x) : MidiMap() {
    const int count = static_cast<int>(x.articulations.size());
    if (count) {                                                     // from a C under the lowest note of the instrument
      const int first = x.lowest >= count ? (x.lowest - count) / 12 * 12 : -1;
      for (int k = 0; k < count && first >= 0; ++k) ofNote_[static_cast<std::size_t>(first + k)] = static_cast<int>(x.articulations[static_cast<std::size_t>(k)]);
      firstSwitch = first;
    }
    bowed_ = x.bowed();
    keyboard_ = x.keyboard();
  }

  /// bend: semitones at the end of the wheel.
  Meaning read(int status, int first, int second, double bend) const {
    Meaning m;
    const int kind = status & 0xF0;
    if (kind == 0x90 || kind == 0x80) {
      if (first < 0 || first > 127) return m;
      const bool on = kind == 0x90 && second > 0;
      const int chosen = ofNote_[static_cast<std::size_t>(first)];
      if (chosen >= 0) return on ? play(articulation(static_cast<Articulation>(chosen))) : m;
      return play(on ? noteOn(first, second) : noteOff(first));
    }
    if (kind == 0xE0) {
      const int value = (first | second << 7) - 8192;
      return play(vibestrings::bend(bend * value / (value > 0 ? 8191.0 : 8192.0)));
    }
    if (kind != 0xB0) return m;
    if (first == kSoundOff || first >= kNotesOff) return play(panic());
    if (first == kReset) {
      m.kind = Meaning::Reset;
      return m;
    }
    if (first == kVolume) {
      m.kind = Meaning::Volume;
      m.volume = second / 100.0 * (second / 100.0);
      return m;
    }
    Control what;
    return controlOf(first, what) ? play(vibestrings::control(what, second / 127.0)) : m;
  }

  /// The control moved by a controller; false: none.
  bool controlOf(int controller, Control& what) const {
    switch (controller) {
      case 1: what = bowed_ ? Control::Dynamics : Control::Vibrato; return !keyboard_;
      case 64: what = Control::Sustain; return true;
      case 66: what = Control::Sostenuto; return keyboard_;
      case 67: what = Control::Soft; return keyboard_;
      case 74: what = Control::BowPlace; return bowed_;
      case 76: what = Control::VibratoRate; return !keyboard_;
      case 77: what = Control::Vibrato; return bowed_;
      default: return false;
    }
  }

  int firstSwitch = -1;                      // note of the first articulation; the others follow. -1: none

private:
  static Meaning play(const Event& e) {
    Meaning m;
    m.kind = Meaning::Play;
    m.event = e;
    return m;
  }
  std::array<int, 128> ofNote_{};
  bool bowed_ = false, keyboard_ = false;
};

}  // namespace vibestrings
