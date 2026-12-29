// An exported instrument that plays: messages in, blocks of stereo sound out. Knows nothing of plug-ins, MIDI ports or audio devices.
//
//     auto instrument = std::make_shared<const Instrument>(file);      // on a thread that may wait; throws if the file cannot be played
//     Engine engine(instrument, hostRate, longestBlock);               // the same: it takes all the memory it will need
//     engine.send(offset, noteOn(60, 100));                            // audio thread, before the block that holds it
//     engine.process(left, right, frames);                             // audio thread
//
// Port of python/vibestrings/live/engine.py and rate.py.

// Modified for Faust VibeStrings: one musician, whose strings are a Faust program; no keyboards, no sustainer.

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Bowed.h"
#include "InstrumentFile.h"
#include "Voice.h"

namespace vibestrings {

/// What an exported file says of an instrument, ready for any number of engines. Read only.
class Instrument {
public:
  /// withMute: with the mute on its bridge, if the file has it.
  explicit Instrument(std::shared_ptr<const InstrumentFile> file, bool withMute = false);
  std::unique_ptr<Voice> voice(Schedule& schedule) const;

  const InstrumentFile& file() const { return *file_; }
  bool has(Articulation x) const { return std::find(articulations.begin(), articulations.end(), x) != articulations.end(); }
  bool has(Control x) const { return std::find(controls.begin(), controls.end(), x) != controls.end(); }
  bool bowed() const { return bow_ != nullptr; }
  bool keyboard() const { return false; }
  /// A bowed instrument whose file also has its body with a mute; those exported before 2026-12-29 do not.
  bool mutes() const { return bow_ != nullptr && file_->has("muted/level"); }
  /// The same one with the mute on its bridge; none if it has no mute, or already has it on.
  std::shared_ptr<const Instrument> muted() const { return muted_; }

  std::string name, id;
  double fs = 48000.0, gain = 1.0;
  int lowest = 0, highest = 127;
  bool stereo = false;
  std::vector<Articulation> articulations;
  std::vector<Control> controls;
  bool electric = false;
  Circuit circuit;
  std::vector<std::string> pickups, positions;                      // names, and those of the switch
  std::vector<std::vector<bool>> selected;                          // pickups on at each position of the switch

private:
  std::shared_ptr<const InstrumentFile> file_;
  std::shared_ptr<const Instrument> muted_;
  std::unique_ptr<PluckStyle> pluck_;
  std::unique_ptr<BowStyle> bow_;
  std::unique_ptr<StringBank> strings_, pizzicato_;
  std::unique_ptr<BoardBank> board_;
  bool on_ = false;                          // with its mute
};

const char* nameOf(Articulation x);
const char* nameOf(Control x);

Event noteOn(int note, int velocity);
Event noteOff(int note);
Event bend(double semitones);
/// value: 0 to 1. Dynamics below 0: the level follows the velocity again, as before the control was first moved.
Event control(Control what, double value);
Event articulation(Articulation what);
Event panic();

/// From the rate of the strings to the one of the host, block by block.
class Resampler {
public:
  /// The filter comes from the file for the usual rates, and is computed for the others.
  void prepare(const InstrumentFile& file, double from, double to, int channels, int longest);
  void clear();
  int need(int n) const;                                            // samples to give for n more
  double* room(int channel) { return buffer_[channel] + kept_; }    // where to write them
  void give(int given, int n, double* const* out);
  double delay() const { return delay_; }                           // s
  static std::vector<double> design(int up, int down, int& taps);   // [phase, coefficient]

private:
  std::vector<double> bank_;
  Table buffer_;
  int up_ = 1, down_ = 1, taps_ = 1, channels_ = 1, kept_ = 0, first_ = 0, phase_ = 0;
  double delay_ = 0.0;
};

class Engine {
public:
  Engine(std::shared_ptr<const Instrument> instrument, double rate, int longest);
  /// offset: samples of the host from the start of the next block.
  void send(int offset, Event event);
  /// Any number of frames up to `longest`. The outputs are replaced.
  void process(double* left, double* right, int frames);
  /// The same without its last step: `channels()` outputs, which may still go over full scale.
  void render(double* const* out, int frames);
  /// The last step: bends the peaks instead of cutting them. Returns how many samples were over the knee.
  static int bend(double* x, int frames);
  int channels() const { return channels_; }
  /// Instead of `render`, for a player who does not play: only the controls are heard. Call `reset` before the next `render`.
  void skip(int frames);
  void setCircuit(const Circuit& circuit);
  void show(Shown& out) const;
  void setVolume(double gain) { volume_ = std::max(0.0, gain); }
  /// Everything at rest, and the controls where they were.
  void reset();
  /// Share of the real time that the last blocks took: some instruments can then do less.
  void busy(double load) { voice_->busy(load); }
  /// Round robin: how much each attack differs from the last one, 0 (the default) to 1.
  void setVariation(double share) { voice_->vary(share); }

  const Instrument& instrument() const { return *instrument_; }
  int latency() const;                                              // samples of the host
  Voice& voice() { return *voice_; }
  int sounding() const { return voice_->sounding(); }
  int faults = 0, bent = 0, refused = 0;                            // restarts; samples over the knee; notes that no hand could play

private:
  void handle(const Event& event);
  void strings(int n);
  void restore();

  std::shared_ptr<const Instrument> instrument_;
  double rate_;
  int longest_, channels_;
  Schedule schedule_;
  std::unique_ptr<Voice> voice_;
  Plucked* electric_ = nullptr;
  Resampler resampler_;
  double volume_ = 1.0, reached_ = 1.0, bend_ = 0.0;
  double held_[7];                                                  // where the controls are, below 0: never moved
  Articulation articulation_;
};

}  // namespace vibestrings
