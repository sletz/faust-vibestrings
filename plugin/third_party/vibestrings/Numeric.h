// Small tools shared by the engine.

#pragma once

#include <algorithm>
#include <cstddef>
#include <new>
#include <vector>

namespace vibestrings {

inline constexpr double kPi = 3.14159265358979323846;

/// Memory on multiples of 64 bytes. Taken when an instrument is prepared, never while it plays.
template <class T>
struct Aligned {
  using value_type = T;
  Aligned() = default;
  template <class U>
  Aligned(const Aligned<U>&) {}
  T* allocate(std::size_t n) { return static_cast<T*>(::operator new(n * sizeof(T), std::align_val_t(64))); }
  void deallocate(T* p, std::size_t) { ::operator delete(p, std::align_val_t(64)); }
  template <class U>
  bool operator==(const Aligned<U>&) const { return true; }
  template <class U>
  bool operator!=(const Aligned<U>&) const { return false; }
};
template <class T>
using BufferOf = std::vector<T, Aligned<T>>;
using Buffer = BufferOf<double>;

/// Rows of the same length, one after the other.
template <class T>
class TableOf {
public:
  TableOf() = default;
  TableOf(int rows, int columns) { resize(rows, columns); }
  void resize(int rows, int columns) {
    rows_ = rows;
    columns_ = columns;
    data_.assign(static_cast<std::size_t>(rows) * static_cast<std::size_t>(columns), T(0));
  }
  T* operator[](int row) { return data_.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_); }
  const T* operator[](int row) const { return data_.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_); }
  int rows() const { return rows_; }
  int columns() const { return columns_; }
  void clear() { std::fill(data_.begin(), data_.end(), T(0)); }

private:
  BufferOf<T> data_;
  int rows_ = 0, columns_ = 0;
};
using Table = TableOf<double>;

/// Straight lines between the points (x, y), flat beyond them. x increases.
inline double interpolate(double at, const double* x, const double* y, int n) {
  if (at <= x[0]) return y[0];
  if (at >= x[n - 1]) return y[n - 1];
  const int k = static_cast<int>(std::upper_bound(x, x + n, at) - x) - 1;
  return y[k] + (y[k + 1] - y[k]) / (x[k + 1] - x[k]) * (at - x[k]);
}

/// Index in a circular line, for i less than one length outside.
inline int wrap(int i, int size) { return i < 0 ? i + size : i >= size ? i - size : i; }

/// Python's modulo: never negative.
inline int modulo(long long i, int size) {
  const int x = static_cast<int>(i % size);
  return x < 0 ? x + size : x;
}

}  // namespace vibestrings
