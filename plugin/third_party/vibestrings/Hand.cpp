#include "Hand.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace vibestrings {

namespace {

constexpr int kEmpty = -128;                 // no stop there, in the table of a hand
constexpr int kThumb = 5;                    // number of the thumb on the string; 0 is the open string
constexpr double kRings = 2.0;               // cost of taking a string that the pedal lets ring
constexpr int kGrips = 3, kWays = 4;         // kept for one position, and for one string

std::vector<std::vector<int>> rows(const ArrayView<std::int64_t>& table) {
  std::vector<std::vector<int>> out(table.shape(0));
  for (std::size_t r = 0; r < out.size(); ++r)
    for (std::size_t k = 0; k < table.shape(1); ++k)
      if (const auto x = table(r, k); x != kEmpty) out[r].push_back(static_cast<int>(x));
  return out;
}

}  // namespace

Neck::Neck(const InstrumentFile& file, const std::string& prefix, double cost) : skip(cost) {
  for (const auto x : file.integers(prefix + "/tuning")) tuning.push_back(static_cast<int>(x));
  if (tuning.empty() || strings() > Hand::kMost) throw std::runtime_error("the file has strings that this engine does not play");
  reach = static_cast<int>(file.number(prefix + "/reach"));
  topReach = static_cast<int>(file.number(prefix + "/top_reach"));
  if (const auto x = file.integers(prefix + "/hand/fingers"); x.size()) fingers = rows(x);
  if (const auto x = file.integers(prefix + "/hand/thumb"); x.size()) thumb = rows(x);
  barre = file.number(prefix + "/hand/barre") != 0.0;
  share = file.number(prefix + "/hand/share");
  thumbFrom = static_cast<int>(file.number(prefix + "/hand/thumb_from"));
  for (const auto* hand : {&fingers, &thumb})
    for (const auto& finger : *hand) offsets.insert(offsets.end(), finger.begin(), finger.end());
  std::sort(offsets.begin(), offsets.end());
  offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
}

Hand::Hand(Neck neck) : neck_(std::move(neck)) {
  std::fill(held_, held_ + kMost, kNone);
}

void Hand::take(int s, int pitch) {
  if (held_[s] == kNone) order_[count_++] = s;
  held_[s] = pitch;
}

void Hand::leave(int s) {
  if (held_[s] == kNone) return;
  held_[s] = kNone;
  count_ = static_cast<int>(std::remove(order_, order_ + count_, s) - order_);
}

void Hand::clear() {
  count_ = 0;
  std::fill(held_, held_ + kMost, kNone);
}

/// Costs of the best ways to hold the stops with the hand at a position, the cheapest first; returns how many.
int Hand::grips(const int* stops, const int* strings, int n, int position, double* costs) const {
  struct Option { double cost; int finger; };
  constexpr int kOptions = 16;
  Option options[kMost][kOptions];
  int counts[kMost];
  for (int i = 0; i < n; ++i) {
    counts[i] = 0;
    if (stops[i] == 0) {
      options[i][counts[i]++] = {0.0, 0};
      continue;
    }
    const auto add = [&](const std::vector<std::vector<int>>& hand, bool thumb) {
      for (std::size_t f = 0; f < hand.size(); ++f)
        for (std::size_t k = 0; k < hand[f].size(); ++k)
          if (position + hand[f][k] == stops[i] && counts[i] < kOptions)
            options[i][counts[i]++] = {0.5 * double(k) + (thumb ? 0.3 * (f == 0) : 0.2 * (f == 3)), thumb ? (f ? static_cast<int>(f) : kThumb) : static_cast<int>(f) + 1};
    };
    if (neck_.thumb.empty() || position <= neck_.thumbFrom) add(neck_.fingers, false);
    if (!neck_.thumb.empty() && position >= neck_.thumbFrom) add(neck_.thumb, true);
    if (counts[i] == 0) return 0;
  }
  // Every choice of one option per note.
  int found = 0, at[kMost] = {};
  for (int level = 0; level >= 0;) {
    if (level < n && at[level] < counts[level]) {
      if (level + 1 < n) {
        at[++level] = 0;
        continue;
      }
      double cost = 0.0, bars = 0.0;
      int stopOf[kThumb + 1], stringOf[kThumb + 1];
      bool held[kThumb + 1] = {}, barred[kThumb + 1] = {}, good = true;
      for (int i = 0; i < n && good; ++i) {
        const Option& o = options[i][at[i]];
        cost += o.cost;
        const int f = o.finger;
        if (f && held[f]) {
          const bool across = neck_.barre && f == 1;
          good = stopOf[f] == stops[i] && (across || std::abs(strings[i] - stringOf[f]) == 1);
          barred[f] = true;
        }
        held[f] = true;
        stopOf[f] = stops[i];
        stringOf[f] = strings[i];
      }
      // Fingers are in the order of the stops: the hand does not cross itself. The thumb is the lowest.
      for (int i = 0; i < n && good; ++i)
        for (int j = 0; j < n && good; ++j) {
          const int f = options[i][at[i]].finger, g = options[j][at[j]].finger;
          if (f && g && stops[i] < stops[j]) good = f % kThumb <= g % kThumb;
        }
      if (good) {
        for (int f = 1; f <= kThumb; ++f)
          if (barred[f]) bars += neck_.barre && f == 1 ? 0.5 : neck_.share;
        cost += bars;
        int k = std::min(found, kGrips);
        for (; k > 0 && costs[k - 1] > cost; --k)
          if (k < kGrips) costs[k] = costs[k - 1];
        if (k < kGrips) costs[k] = cost;
        found = std::min(found + 1, kGrips);
      }
      ++at[level];
    } else {
      if (--level >= 0) ++at[level];
    }
  }
  return found;
}

/// The cheapest ways to hold notes sorted by pitch, each on its string.
int Hand::ways(const Note* chord, int n, Way* best) const {
  int stops[kMost] = {}, strings[kMost] = {}, found = 0, first = 0;
  double cost = 0.0;
  for (int i = 0; i < n; ++i) {
    const int s = strings[i] = chord[i].string, x = stops[i] = chord[i].pitch - neck_.tuning[static_cast<std::size_t>(s)];
    if ((i && s <= strings[i - 1]) || !neck_.has(chord[i].pitch, s)) return 0;
    cost += 0.15 * x + 3.0 * (x > 7 && s < neck_.strings() - 1) + 0.8 * (x == 0 && n == 1);
    if (!first) first = x;
  }
  cost += neck_.skip * (strings[n - 1] - strings[0] - n + 1);
  const auto add = [&](int place, int position) {
    double costs[kGrips];
    const int count = grips(stops, strings, n, position, costs);
    for (int g = 0; g < count; ++g) {
      const Way way{cost + costs[g], place};
      int k = std::min(found, kWays);
      for (; k > 0 && best[k - 1].cost > way.cost; --k)
        if (k < kWays) best[k] = best[k - 1];
      if (k < kWays) best[k] = way;
      found = std::min(found + 1, kWays);
    }
  };
  if (!first) add(kNone, 1);
  else
    for (auto d = neck_.offsets.rbegin(); d != neck_.offsets.rend(); ++d)
      if (first - *d >= 1) add(first - *d, first - *d);
  return found;
}

int Hand::place(int pitch, const bool* ringing, int beside, int wanted) {
  const int count = neck_.strings();
  int chosen = -1, position = position_, spare = -1, spareCost = 0;
  double least = 0.0;
  for (int s = 0; s < count; ++s) {
    if (held_[s] != kNone || (beside >= 0 && std::abs(s - beside) != 1) || !neck_.has(pitch, s)) continue;
    const bool rings = ringing && ringing[s];
    // If no hand can hold the chord: the lowest stop among the free strings.
    if (const int x = 1000 * rings + pitch - neck_.tuning[static_cast<std::size_t>(s)]; spare < 0 || x < spareCost) spare = s, spareCost = x;
    Note chord[kMost];
    int n = 0;
    for (int k = 0; k <= count_; ++k) {                // sorted by pitch; of two equal ones, the first taken comes first
      const Note note = k < count_ ? Note{held_[order_[k]], order_[k]} : Note{pitch, s};
      int at = n++;
      for (; at > 0 && chord[at - 1].pitch > note.pitch; --at) chord[at] = chord[at - 1];
      chord[at] = note;
    }
    const double extra = kRings * rings + (last_ >= 0 ? 0.8 * std::abs(s - last_) : 0.0) - 3.0 * (s == wanted);
    Way found[kWays];
    const int options = ways(chord, n, found);
    for (int k = 0; k < options; ++k) {
      double cost = found[k].cost + extra;
      const int place = found[k].place;
      if (place != kNone && position_ != kNone && place != position_) cost += 0.8 + 0.25 * std::abs(place - position_);
      if (chosen < 0 || cost < least) {
        chosen = s;
        least = cost;
        position = place == kNone ? position_ : place;
      }
    }
  }
  if (chosen < 0) {
    if (spare < 0) return -1;
    chosen = spare;
  }
  position_ = position;
  last_ = chosen;
  take(chosen, pitch);
  return chosen;
}

Hand::Move Hand::exchange(int pitch, const bool* fresh, bool neighbour) const {
  Move best;
  for (int s = 0; s < neck_.strings(); ++s) {
    if (!fresh[s] || held_[s] == kNone || !neck_.has(pitch, s)) continue;
    for (int t = 0; t < neck_.strings(); ++t) {
      const int apart = std::abs(s - t);
      if (held_[t] != kNone || !neck_.has(held_[s], t) || (neighbour && apart != 1)) continue;
      if (best.from < 0 || apart < std::abs(best.from - best.to)) best = {s, t};
    }
  }
  return best;
}

}  // namespace vibestrings
