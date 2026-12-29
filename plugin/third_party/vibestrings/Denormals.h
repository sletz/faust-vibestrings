// The mode of the processor in which the strings are computed.

#pragma once

#if defined(_M_X64) || defined(__SSE2__)
#include <pmmintrin.h>
#include <xmmintrin.h>
#endif

namespace vibestrings {

/// Numbers too small to be heard are zero while this exists: a string that fades away would cost ten times more. The mode belongs to the
/// thread: each one that computes strings needs its own, or the sound would depend on which thread computed it.
class NoDenormals {
public:
#if defined(_M_X64) || defined(__SSE2__)
  NoDenormals() : before_(_mm_getcsr()) { _mm_setcsr(before_ | _MM_FLUSH_ZERO_ON | _MM_DENORMALS_ZERO_ON); }
  ~NoDenormals() { _mm_setcsr(before_); }
  NoDenormals(const NoDenormals&) = delete;
  NoDenormals& operator=(const NoDenormals&) = delete;

private:
  unsigned before_;
#endif
};

}  // namespace vibestrings
