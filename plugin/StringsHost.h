// What the plugin and the page both play: an instrument, its hall and its settings. MIDI in, stereo sound out.
//
// Two threads. "Main": use, prepare, tidy. "Audio": midi, process. Any thread: set, get, demo, stop, and what is shown.
// The meaning of the MIDI messages and the way from one instrument to the next are those of Player.cpp of VibeStrings.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Engine.h"
#include "Midi.h"

namespace faustvibestrings {

namespace vs = vibestrings;

/// Numbers of the settings, and of the parameters of the plugin: add at the end only.
enum Setting { kPlayed, kArticulation, kDynamics, kVibrato, kVibratoRate, kBowPlace, kMute, kVolume, kKnob, kTone, kSwitch, kBridgeLevel, kNeckLevel, kBendRange,
               kVariation, kHall, kRoomLevel, kArray, kArrayBack, kArrayHeight, kSeatAngle, kSeatDistance, kSettings };
struct Range {
  const char *name, *unit;
  double low, high, step, usual;
};
const Range& rangeOf(int setting);
/// The value of a setting when this instrument is chosen: the vibrato of the plucked ones and the levels of the pickups are theirs.
double usualOf(int setting, const vs::Instrument& instrument);
inline constexpr const char* kHalls[] = {"Off", "Small room", "Chamber hall", "Concert hall", "Church"};
inline constexpr const char* kArrays[] = {"A/B", "X/Y", "ORTF", "NOS", "Blumlein", "Decca tree", "Mid-side"};

/// What there is to see of the strings.
struct StringsPicture {
  static constexpr int kMost = 8;
  std::atomic<int> strings{0};
  std::atomic<float> stop[kMost]{}, motion[kMost]{}, bow[kMost]{};   // semitones; 0 to 1; signed speed of the bow under pressure, -1 to 1
};

/// The instrument of this number, or with its mute; made once, on the main thread.
std::shared_ptr<const vs::Instrument> instrument(int number, bool muted = false);
int instruments();

class StringsHost {
public:
  StringsHost();
  ~StringsHost();
  StringsHost(const StringsHost&) = delete;
  StringsHost& operator=(const StringsHost&) = delete;

  // --- main
  /// Before the first block, and when the rate or the longest block changes: no block may be running.
  void prepare(double rate, int longest);
  /// Brings the instrument and its mute to what the settings ask for. Call it now and then, and before an offline render.
  void refresh();
  int latency() const { return latency_.load(); }
  std::shared_ptr<const vs::Instrument> shown() const;

  // --- any thread
  void set(int setting, double value) { settings_[static_cast<std::size_t>(setting)].store(value); }
  double get(int setting) const { return settings_[static_cast<std::size_t>(setting)].load(); }
  /// A key pressed with the mouse.
  void key(int note, bool down) { mouse_[note >> 6].store(down ? mouse_[note >> 6].load() | bit(note) : mouse_[note >> 6].load() & ~bit(note)); }
  bool sounds(int note) const { return down_[note >> 6].load() & bit(note); }
  void stop() {
    demo_.store(false);
    stop_.store(true);
  }
  void demo(bool on) { demo_.store(on); }
  bool demo() const { return demo_.load(); }
  /// The settings that MIDI moved since the last call, one bit each.
  unsigned moved() { return moved_.exchange(0u); }
  double load() const { return load_.load(); }                       // share of the real time
  StringsPicture picture;

  // --- audio
  void midi(int offset, int status, int first, int second);
  void process(double* left, double* right, int frames);

private:
  struct Seat;
  struct Hall;
  struct Message { int offset, status, first, second; };
  static std::uint64_t bit(int note) { return std::uint64_t(1) << (note & 63); }
  void feed(Seat& seat, int frames);
  void play(Seat& seat, int frames);
  void send(Seat& seat, const Message& m);
  void show(Seat& seat);

  mutable std::mutex main_;
  std::shared_ptr<const vs::Instrument> chosen_;
  double rate_ = 0.0;
  int longest_ = 0;
  std::atomic<int> latency_{0};
  std::atomic<Seat*> next_{nullptr}, done_{nullptr};                 // to the audio thread, and back from it
  Seat* playing_ = nullptr;                                          // audio
  std::unique_ptr<Hall> hall_;

  std::array<std::atomic<double>, kSettings> settings_;
  std::atomic<std::uint64_t> mouse_[2]{}, down_[2]{};
  std::atomic<unsigned> moved_{0u};
  std::atomic<bool> stop_{false}, demo_{false};
  std::atomic<double> load_{0.0};
  std::vector<Message> messages_;                                    // audio, all below
  std::vector<double> dry_, old_;
  std::uint64_t applied_[2]{};
  double bend_ = 0.0, midiVolume_ = 1.0, gain_ = -1.0, smooth_ = 0.0, time_ = 0.0;
  bool demoOn_ = false;
};

/// The phrase that shows an instrument (music/phrases.txt).
struct Note { double start, length; int key, velocity; };            // s
struct Phrase { const char* title; const Note* notes; int count; };
const Phrase& phrase(int instrument);

}  // namespace faustvibestrings
