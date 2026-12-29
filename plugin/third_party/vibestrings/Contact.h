// What touches a string: finger, pick, quill, hammer and hair. Port of the solvers of python/vibestrings/dsp/string_kernel.py.

#pragma once

#include <algorithm>
#include <cmath>

namespace vibestrings {

inline constexpr int kSolverSteps = 60;

/// Steps of the solvers, for the tests: `failed` counts those that did not converge.
struct Diagnostics {
  long long failed = 0, limited = 0;      // limited: the tension wanted a shorter delay than the string has
  int most = 0;
  void count(int steps) {
    if (steps > kSolverSteps) ++failed;
    else most = std::max(most, steps);
  }
};

/// F = K d^p (1 + h dd/dt), never adhesive.
struct ContactLaw {
  double stiffness = 0.0, exponent = 1.0, damping = 0.0;
  double operator()(double d, double u) const {
    return d <= 0.0 ? 0.0 : std::max(0.0, stiffness * std::pow(d, exponent) * (1.0 + damping * u));
  }
};

struct Solved {
  double value;
  int steps;
};

/// Solve F = law(d, u), u = free - mobility F, d = d0 + halfT u.
///
/// law - F decreases with F, so [0, law(F = 0)] brackets the only root. Newton steps, with bisection when a step leaves the bracket or
/// shrinks it too little. On a failure the lower bracket is returned: it can only under-estimate the force.
inline Solved solveContact(double d0, double free, double mobility, double halfT, const ContactLaw& law) {
  double lo = 0.0, hi = law(d0 + halfT * free, free);
  if (hi <= 0.0) return {0.0, 0};
  double f = 0.0, g = hi, width = hi;
  for (int step = 1; step <= kSolverSteps; ++step) {
    double u = free - mobility * f;
    const double d = d0 + halfT * u;
    double slope = -1.0;
    if (d > 0.0 && 1.0 + law.damping * u > 0.0)
      slope -= mobility * law.stiffness * std::pow(d, law.exponent - 1.0) *
               (law.exponent * halfT * (1.0 + law.damping * u) + d * law.damping);
    f -= g / slope;
    if (!(lo < f && f < hi) || (step % 3 == 0 && hi - lo > 0.25 * width)) f = 0.5 * (lo + hi);
    if (step % 3 == 0) width = hi - lo;
    u = free - mobility * f;
    g = law(d0 + halfT * u, u) - f;
    (g > 0.0 ? lo : hi) = f;
    if (std::abs(g) <= 1e-11 * (1.0 + f) || hi - lo <= 1e-12 * (1.0 + hi)) return {f, step};
  }
  return {lo, kSolverSteps + 1};
}

/// What a hammer finds on each of its strings, and the force it gives them.
struct Struck {
  double extension, speed, back, mobility, force;      // back: speed of the string without force
};

/// All the forces of a hammer at once, by Newton from the ones of the sample before. Four times faster than one string within the other, but
/// nothing holds it: false if it has not arrived after a few steps. There is only one solution, so that it does not matter who finds it.
inline bool solveTogether(double hi, double a, double pushed, Struck* on, int n, double halfT, const ContactLaw& law, Solved& out) {
  for (int i = 0; i < n; ++i) on[i].force = pushed / n;
  for (int step = 1; step <= 12; ++step) {
    double total = 0.0;
    for (int i = 0; i < n; ++i) total += on[i].force;
    const double vp = hi - a * total;
    double left[3], give[3], sum = 0.0, slope = 1.0;
    bool good = true;
    for (int i = 0; i < n; ++i) {
      const Struck& s = on[i];
      const double u = vp - s.back - s.mobility * s.force, d = s.extension + halfT * (s.speed + u), rate = 1.0 + law.damping * u;
      double force = 0.0, g = 0.0;
      if (d > 0.0 && rate > 0.0) {
        const double k = law.stiffness * std::pow(d, law.exponent - 1.0);
        force = k * d * rate;
        g = k * (law.exponent * halfT * rate + d * law.damping);
      }
      left[i] = force - s.force;
      give[i] = g / (1.0 + s.mobility * g);
      good = good && std::abs(left[i]) <= 1e-11 * (1.0 + s.force);
      left[i] /= 1.0 + s.mobility * g;
      sum += left[i];
      slope += a * give[i];
    }
    if (good) {
      out = {vp, step};
      return true;
    }
    sum /= slope;
    for (int i = 0; i < n; ++i) on[i].force = std::max(0.0, on[i].force + left[i] - a * give[i] * sum);
  }
  return false;
}

/// Speed of a hammer at the end of the sample; the forces are left in `on`.
///
/// Trapezoidal rule: vp = speed - halfT / mass (pushed + sum of the forces), with `pushed` the sum of the sample before. The forces grow
/// with vp, so there is one solution, between the two values taken as bracket.
inline Solved solveHammer(double speed, double pushed, Struck* on, int n, double halfT, double inverseMass, const ContactLaw& law) {
  const double a = halfT * inverseMass, hi = speed - a * pushed;
  if (Solved quick{}; n <= 3 && solveTogether(hi, a, pushed, on, n, halfT, law, quick)) return quick;
  double lo = hi, vp = hi, top = hi;
  int worst = 0;
  for (int step = 1; step <= kSolverSteps; ++step) {
    double total = 0.0, slope = 1.0;
    for (int i = 0; i < n; ++i) {
      Struck& s = on[i];
      const double free = vp - s.back;
      const Solved one = solveContact(s.extension + halfT * s.speed, free, s.mobility, halfT, law);
      s.force = one.value;
      worst = std::max(worst, one.steps);
      total += s.force;
      const double u = free - s.mobility * s.force, d = s.extension + halfT * (s.speed + u);
      if (s.force > 0.0 && d > 0.0) {
        const double g = law.stiffness * std::pow(d, law.exponent - 1.0) *
                         (law.exponent * halfT * (1.0 + law.damping * u) + d * law.damping);
        slope += a * g / (1.0 + s.mobility * g);
      }
    }
    const double gap = vp + a * total - hi;
    if (std::abs(gap) <= 1e-12 * (1.0 + std::abs(hi) + a * total)) return {vp, std::max(worst, step)};
    if (step == 1) lo = vp - gap;
    else if (gap > 0.0) top = vp;
    else lo = vp;
    vp -= gap / slope;
    if (!(lo <= vp && vp <= top) || step % 8 == 0) vp = 0.5 * (lo + top);
  }
  return {vp, kSolverSteps + 1};
}

/// Friction of n groups of hairs for one sample: the sum of the forces; each one is left in `force`.
///
/// Group k slips at pull[k] - mobility[k] force[k] - shared * sum: `shared` is the twist of the string, felt by all. It sticks if that can
/// be zero with |force[k]| <= limit[k]; otherwise the force is the limit, against the slip. For a given sum each force is known, and
/// falls when the sum grows, so there is one solution.
inline Solved solveBow(const double* pull, const double* mobility, const double* limit, double shared, double* force, int n) {
  double lo = 0.0, hi = 0.0;
  for (int k = 0; k < n; ++k) {
    lo -= limit[k];
    hi += limit[k];
  }
  double total = 0.0, sum = 0.0;
  for (int step = 1; step <= kSolverSteps; ++step) {
    double slope = 1.0;
    sum = 0.0;
    for (int k = 0; k < n; ++k) {
      double f = (pull[k] - shared * total) / mobility[k];
      if (f > limit[k]) f = limit[k];
      else if (f < -limit[k]) f = -limit[k];
      else slope += shared / mobility[k];
      force[k] = f;
      sum += f;
    }
    const double gap = sum - total;
    if (std::abs(gap) <= 1e-10 * (1.0 + std::abs(total))) return {total, step};
    if (gap > 0.0) lo = std::max(lo, total);
    else hi = std::min(hi, total);
    total += gap / slope;      // exact once the sticking groups are known
    if (!(lo <= total && total <= hi) || step % 4 == 0) total = 0.5 * (lo + hi);
  }
  return {sum, kSolverSteps + 1};
}

/// Force at which the slip length and the speed of a pluck are given, N.
inline constexpr double kPluckReference = 2.5;

/// A finger, pick or quill: see python/vibestrings/exciters/pluck.py.
struct PluckProfile {
  ContactLaw law;
  double slipLength = 0.0, slipRatio = 1.0, speed = 0.0;
  static PluckProfile from(const double* row) { return {{row[0], row[1], row[2]}, row[3], row[4], row[5]}; }
  /// Seconds that the string takes to slip off.
  double releaseTime(double force, double impedance) const {
    return 2.0 * impedance * slipLength * std::pow(force / kPluckReference, 1.0 / law.exponent) / (slipRatio * force);
  }
  /// How far the finger is pressed by this force, m.
  double pressed(double force) const { return std::pow(force / law.stiffness, 1.0 / law.exponent); }
};

enum class Stage { Idle, Pulling, Releasing, Striking };

}  // namespace vibestrings
