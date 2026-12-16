/**
 * @file algorithm.cpp Fast Fourier Transform algorithms.
 *
 * $URL$
 * $Id$
 */
#include "algorithm.h"

#include <mutex>
#include <vector>

namespace math::fft {

// Find the bit-reversed permutation of 2^logsize items
unsigned int* bitrevPerm(unsigned int logsize) {
  unsigned int i;
  unsigned int mask;
  unsigned int rev = 0;
  unsigned int size = 1 << logsize;

  unsigned int* perm = new unsigned int[size];
  for (i = 0; i < size - 1; i++) {
    perm[i] = rev;
    for (mask = size >> 1; rev >= mask; mask >>= 1) {
      rev -= mask;
    }
    rev += mask;
  }
  perm[size - 1] = size - 1;
  return perm;
}

const unsigned int* cachedBitrevPerm(unsigned int logsize) {
  constexpr unsigned int kMaxCachedLog = 24u;
  if (logsize > kMaxCachedLog) {
    return nullptr;
  }
  static std::once_flag flags[kMaxCachedLog + 1u];
  static std::vector<unsigned int> tables[kMaxCachedLog + 1u];
  std::call_once(flags[logsize], [logsize]() {
    const unsigned int size = 1u << logsize;
    auto& tbl = tables[logsize];
    tbl.resize(size);
    unsigned int rev = 0;
    for (unsigned int i = 0; i < size - 1; ++i) {
      tbl[i] = rev;
      unsigned int mask = size >> 1;
      for (; rev >= mask; mask >>= 1) {
        rev -= mask;
      }
      rev += mask;
    }
    tbl[size - 1] = size - 1;
  });
  return tables[logsize].data();
}

}  // namespace math::fft
