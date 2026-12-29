#include "Strings.h"

#include <cmath>
#include <numeric>
#include <stdexcept>
#include <string>

// Modified for Faust VibeStrings: see Strings.h.

namespace vibestrings {

namespace {

/// An array that the file must have.
template <class T>
ArrayView<T> need(ArrayView<T> x, const std::string& name) {
  if (!x) throw std::runtime_error("the file has no " + name);
  return x;
}

}  // namespace

double node(double length, int partial, double nearest) {
  for (int k = partial / 2; k > 0; --k)
    if (std::gcd(k, partial) == 1 && length * k / partial > nearest) return length * k / partial;
  return 0.0;
}

double between(const ArrayView<double>& table, int s, double stop) {
  const int last = static_cast<int>(table.shape(1)) - 1;
  const double at = std::min(double(last), std::max(0.0, stop));
  const int k = std::min(static_cast<int>(at), std::max(0, last - 1));
  const double* row = table.row(s);
  return last == 0 ? row[0] : row[k] + (row[k + 1] - row[k]) * (at - k);
}

// --- coefficients

StringBank::StringBank(const InstrumentFile& file, const std::string& prefix) {
  const auto numbers = [&](const char* name) { return need(file.numbers(prefix + "/" + name), name); };
  const auto integers = [&](const char* name) { return need(file.integers(prefix + "/" + name), name); };
  const auto number = [&](const char* name) { return file.number(prefix + "/" + name); };
  const auto physics = numbers("physics");
  const auto firsts = integers("first_stop"), reaches = integers("reach");
  strings = static_cast<int>(physics.shape(0));
  sets = static_cast<int>(firsts.size());
  if (strings < 1 || strings > kMostStrings || sets < 1) throw std::runtime_error("the file has strings that this engine does not play");
  step = static_cast<int>(number("stops_per_set"));
  for (int k = 0; k < sets; ++k) first.push_back(static_cast<int>(firsts[static_cast<std::size_t>(k)]));
  for (int s = 0; s < strings; ++s) {
    reach.push_back(static_cast<int>(reaches[static_cast<std::size_t>(s)]));
    openLength.push_back(physics(s, 0));
  }
  layout.fs = number("fs");
  const auto pitch = numbers("set/pitch"), length = numbers("set/length");
  const auto dist = integers("set/dist"), nut = integers("set/nut_gap"), bridge = integers("set/bridge_gap"), period = integers("set/period");
  for (int k = 0; k < sets; ++k)
    for (int s = 0; s < strings; ++s) {
      StringSet x;
      x.impedance = physics(s, 2);
      x.pitch = pitch(k, s);
      x.dist = static_cast<int>(dist(k, s));
      x.nutGap = static_cast<int>(nut(k, s));
      x.bridgeGap = static_cast<int>(bridge(k, s));
      x.period = static_cast<int>(period(k, s));
      coefficients_.push_back(x);
      spacing_.push_back(2.0 * length(k, s) * x.pitch / layout.fs);
    }
  cents_ = numbers("cents");
  bendFirst_ = integers("bend/first");
  bendCount_ = integers("bend/count");
  bendCents_ = numbers("bend/cents");
  bendDelay_ = numbers("bend/delay");
}

int StringBank::setOf(int s, double stop) const {
  if (stop < 0.5) return 0;
  const int most = reach[static_cast<std::size_t>(s)];
  return std::min(1 + static_cast<int>((stop - 0.5) / step), most ? 1 + (most - 1) / step : 0);
}

double StringBank::offset(int s, double stop) const { return between(cents_, s, stop); }

double StringBank::delay(int s, int k, double cents) const {
  const auto from = bendFirst_(k, s);
  return interpolate(cents - 100.0 * first[static_cast<std::size_t>(k)], bendCents_.data() + from, bendDelay_.data() + from, static_cast<int>(bendCount_(k, s)));
}

double StringBank::place(int s, int k, double metres) const { return set(k, s).dist - metres / spacing(s, k); }

// --- strings above a fingerboard

BoardBank::BoardBank(const InstrumentFile& file) {
  const auto number = [&](const std::string& name) { return file.number("board/" + name); };
  const auto physics = need(file.numbers("board/physics"), "physics");
  const auto reaches = need(file.integers("board/reach"), "reach");
  strings = static_cast<int>(physics.shape(0));
  sets = static_cast<int>(need(file.integers("board/first_stop"), "first_stop").size());
  if (strings < 1 || strings > kMostStrings || sets < 1) throw std::runtime_error("the file has strings that this engine does not play");
  step = static_cast<int>(number("stops_per_set"));
  fs = number("fs");
  pluckPlace = file.number("pluck/place");
  thumb = file.number("pluck/slapped") != 0.0;
  cents = need(file.numbers("board/cents"), "cents");
  if (cents.shape(0) != physics.shape(0)) throw std::runtime_error("the file has strings that this engine does not play");
  for (int s = 0; s < strings; ++s) {
    reach.push_back(static_cast<int>(reaches[static_cast<std::size_t>(s)]));
    openLength.push_back(physics(s, 0));
    impedance.push_back(physics(s, 2));
    density.push_back(physics(s, 4));
  }
}

}  // namespace vibestrings
