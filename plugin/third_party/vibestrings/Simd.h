// Sums over the modes of a body or the taps of a filter, several values at a time.
//
// These loops take most of the time of the engine, and compilers do not reorder a sum of doubles by themselves. They are written once,
// for a pack of four doubles or of eight floats: AVX2 and FMA where the build allows them, plain C++ elsewhere. Only the last bits depend on it.

#pragma once

#include <algorithm>
#include <cstddef>

#include "Numeric.h"

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace vibestrings {

struct Pack {
  static constexpr int kSize = 4;
#if defined(__AVX2__)
  __m256d x;
  static Pack load(const double* p) { return {_mm256_loadu_pd(p)}; }
  static Pack all(double a) { return {_mm256_set1_pd(a)}; }
  void store(double* p) const { _mm256_storeu_pd(p, x); }
  friend Pack operator+(Pack a, Pack b) { return {_mm256_add_pd(a.x, b.x)}; }
  friend Pack operator-(Pack a, Pack b) { return {_mm256_sub_pd(a.x, b.x)}; }
  friend Pack operator*(Pack a, Pack b) { return {_mm256_mul_pd(a.x, b.x)}; }
  /// a * b + c
  static Pack fma(Pack a, Pack b, Pack c) { return {_mm256_fmadd_pd(a.x, b.x, c.x)}; }
  /// c - a * b
  static Pack less(Pack a, Pack b, Pack c) { return {_mm256_fnmadd_pd(a.x, b.x, c.x)}; }
  bool positive() const { return _mm256_movemask_pd(_mm256_cmp_pd(x, _mm256_setzero_pd(), _CMP_LE_OQ)) == 0; }      // all of them
  double sum() const {
    const __m128d half = _mm_add_pd(_mm256_castpd256_pd128(x), _mm256_extractf128_pd(x, 1));
    return _mm_cvtsd_f64(_mm_add_sd(half, _mm_unpackhi_pd(half, half)));
  }
#else
  double x[4];
  static Pack load(const double* p) { return {{p[0], p[1], p[2], p[3]}}; }
  static Pack all(double a) { return {{a, a, a, a}}; }
  void store(double* p) const { for (int i = 0; i < 4; ++i) p[i] = x[i]; }
  friend Pack operator+(Pack a, Pack b) { for (int i = 0; i < 4; ++i) a.x[i] += b.x[i]; return a; }
  friend Pack operator-(Pack a, Pack b) { for (int i = 0; i < 4; ++i) a.x[i] -= b.x[i]; return a; }
  friend Pack operator*(Pack a, Pack b) { for (int i = 0; i < 4; ++i) a.x[i] *= b.x[i]; return a; }
  static Pack fma(Pack a, Pack b, Pack c) { return a * b + c; }
  static Pack less(Pack a, Pack b, Pack c) { return c - a * b; }
  bool positive() const { return x[0] > 0.0 && x[1] > 0.0 && x[2] > 0.0 && x[3] > 0.0; }
  double sum() const { return (x[0] + x[2]) + (x[1] + x[3]); }
#endif
};

/// The same with eight floats: twice the work at a time, for the modes of a body.
struct PackF {
  static constexpr int kSize = 8;
#if defined(__AVX2__)
  __m256 x;
  static PackF load(const float* p) { return {_mm256_loadu_ps(p)}; }
  static PackF all(float a) { return {_mm256_set1_ps(a)}; }
  void store(float* p) const { _mm256_storeu_ps(p, x); }
  friend PackF operator+(PackF a, PackF b) { return {_mm256_add_ps(a.x, b.x)}; }
  friend PackF operator-(PackF a, PackF b) { return {_mm256_sub_ps(a.x, b.x)}; }
  friend PackF operator*(PackF a, PackF b) { return {_mm256_mul_ps(a.x, b.x)}; }
  static PackF fma(PackF a, PackF b, PackF c) { return {_mm256_fmadd_ps(a.x, b.x, c.x)}; }
  double sum() const {
    const __m128 four = _mm_add_ps(_mm256_castps256_ps128(x), _mm256_extractf128_ps(x, 1)), two = _mm_add_ps(four, _mm_movehl_ps(four, four));
    return _mm_cvtss_f32(_mm_add_ss(two, _mm_movehdup_ps(two)));
  }
#else
  float x[8];
  static PackF load(const float* p) { PackF a; for (int i = 0; i < 8; ++i) a.x[i] = p[i]; return a; }
  static PackF all(float v) { PackF a; for (int i = 0; i < 8; ++i) a.x[i] = v; return a; }
  void store(float* p) const { for (int i = 0; i < 8; ++i) p[i] = x[i]; }
  friend PackF operator+(PackF a, PackF b) { for (int i = 0; i < 8; ++i) a.x[i] += b.x[i]; return a; }
  friend PackF operator-(PackF a, PackF b) { for (int i = 0; i < 8; ++i) a.x[i] -= b.x[i]; return a; }
  friend PackF operator*(PackF a, PackF b) { for (int i = 0; i < 8; ++i) a.x[i] *= b.x[i]; return a; }
  static PackF fma(PackF a, PackF b, PackF c) { return a * b + c; }
  double sum() const { return ((x[0] + x[4]) + (x[2] + x[6])) + ((x[1] + x[5]) + (x[3] + x[7])); }
#endif
};

template <class T> struct PackFor;
template <> struct PackFor<double> { using type = Pack; };
template <> struct PackFor<float> { using type = PackF; };
template <class T> using PackOf = typename PackFor<T>::type;

/// Two doubles, for the two axes of a string.
struct Pair {
#if defined(_M_X64) || defined(__SSE2__)
  __m128d x;
  static Pair load(const double* p) { return {_mm_loadu_pd(p)}; }
  static Pair all(double a) { return {_mm_set1_pd(a)}; }
  void store(double* p) const { _mm_storeu_pd(p, x); }
  friend Pair operator+(Pair a, Pair b) { return {_mm_add_pd(a.x, b.x)}; }
  friend Pair operator-(Pair a, Pair b) { return {_mm_sub_pd(a.x, b.x)}; }
  friend Pair operator*(Pair a, Pair b) { return {_mm_mul_pd(a.x, b.x)}; }
#else
  double x[2];
  static Pair load(const double* p) { return {{p[0], p[1]}}; }
  static Pair all(double a) { return {{a, a}}; }
  void store(double* p) const { p[0] = x[0], p[1] = x[1]; }
  friend Pair operator+(Pair a, Pair b) { return {{a.x[0] + b.x[0], a.x[1] + b.x[1]}}; }
  friend Pair operator-(Pair a, Pair b) { return {{a.x[0] - b.x[0], a.x[1] - b.x[1]}}; }
  friend Pair operator*(Pair a, Pair b) { return {{a.x[0] * b.x[0], a.x[1] * b.x[1]}}; }
#endif
};

/// Two pairs side by side, for two strings that go through filters of their own.
inline Pack join(const double* a, const double* b) {
#if defined(__AVX2__)
  return {_mm256_insertf128_pd(_mm256_castpd128_pd256(_mm_loadu_pd(a)), _mm_loadu_pd(b), 1)};
#else
  return {{a[0], a[1], b[0], b[1]}};
#endif
}
inline Pack join(double a, double b) {
  const double x[2] = {a, a}, y[2] = {b, b};
  return join(x, y);
}
inline void part(Pack p, double* a, double* b) {
#if defined(__AVX2__)
  _mm_storeu_pd(a, _mm256_castpd256_pd128(p.x));
  _mm_storeu_pd(b, _mm256_extractf128_pd(p.x, 1));
#else
  a[0] = p.x[0], a[1] = p.x[1], b[0] = p.x[2], b[1] = p.x[3];
#endif
}

/// Sum of a[i] b[i].
template <class T>
double dot(const T* a, const T* b, int n) {
  using P = PackOf<T>;
  constexpr int size = P::kSize;
  P s = P::all(T(0)), t = s;
  int i = 0;
  for (; i + 2 * size <= n; i += 2 * size) {
    s = P::fma(P::load(a + i), P::load(b + i), s);
    t = P::fma(P::load(a + i + size), P::load(b + i + size), t);
  }
  double total = (s + t).sum();
  for (; i < n; ++i) total += a[i] * b[i];
  return total;
}

/// out[j] = sum of rows[j][i] x[i], for four rows read together.
template <class T>
void dot4(const T* const rows[4], const T* x, int n, double* out) {
  using P = PackOf<T>;
  P s[4] = {P::all(T(0)), P::all(T(0)), P::all(T(0)), P::all(T(0))};
  int i = 0;
  for (; i + P::kSize <= n; i += P::kSize) {
    const P y = P::load(x + i);
    for (int j = 0; j < 4; ++j) s[j] = P::fma(P::load(rows[j] + i), y, s[j]);
  }
  for (int j = 0; j < 4; ++j) {
    out[j] = s[j].sum();
    for (int k = i; k < n; ++k) out[j] += rows[j][k] * x[k];
  }
}

/// y = (y, unless `fresh`) + sum of g[j] rows[j], for `count` rows read together, four at most.
template <int count, class T>
void addScaled(T* y, const T* const* rows, const double* g, int n, bool fresh) {
  using P = PackOf<T>;
  P gain[count];
  for (int j = 0; j < count; ++j) gain[j] = P::all(static_cast<T>(g[j]));
  int i = 0;
  for (; i + P::kSize <= n; i += P::kSize) {
    P sum = fresh ? P::all(T(0)) : P::load(y + i);
    for (int j = 0; j < count; ++j) sum = P::fma(gain[j], P::load(rows[j] + i), sum);
    sum.store(y + i);
  }
  for (; i < n; ++i) {
    T sum = fresh ? T(0) : y[i];
    for (int j = 0; j < count; ++j) sum += static_cast<T>(g[j]) * rows[j][i];
    y[i] = sum;
  }
}

/// The same for the first `count` rows of a table: out = rows x, and y = rows^T g.
template <class T>
void project(const TableOf<T>& rows, int count, const T* x, int n, double* out) {
  int j = 0;
  for (; j + 4 <= count; j += 4) {
    const T* const four[4] = {rows[j], rows[j + 1], rows[j + 2], rows[j + 3]};
    dot4(four, x, n, out + j);
  }
  for (; j < count; ++j) out[j] = dot(rows[j], x, n);
}
template <class T>
void spread(T* y, const TableOf<T>& rows, int count, const double* g, int n) {
  int j = 0;
  for (; j + 4 <= count; j += 4) {
    const T* const four[4] = {rows[j], rows[j + 1], rows[j + 2], rows[j + 3]};
    addScaled<4>(y, four, g + j, n, j == 0);
  }
  for (; j < count; ++j) {
    const T* const one[1] = {rows[j]};
    addScaled<1>(y, one, g + j, n, j == 0);
  }
  if (count == 0) std::fill(y, y + n, T(0));
}

}  // namespace vibestrings
