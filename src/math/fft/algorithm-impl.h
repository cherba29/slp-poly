#ifndef INTERP_MATH_FOURIER_H
#error Do not include this file. This is used internaly by algorithm.h
#endif

/**
 * @file Fourier-Impl.h Implementation of math::Fourier
 *
 * $URL$
 * $Id$
 */

#include "math/Base.h"
#include "math/util/modular-x86.h"
#include "util/SmartAssert.h"
#include "util/ThreadPool.h"

#include <algorithm>
#include <atomic>
#include <boost/scoped_array.hpp>
#include <vector>

namespace math::fft {

namespace detail {

/**
 * @brief Computes (2^{-logsize}) * R mod m in Montgomery form via binary
 *        exponentiation of 2^{-1} = (m + 1) / 2, replacing an expensive
 *        Extended Euclidean inversion in math::fft::inverse.
 */
template <typename F>
__forceinline typename F::ubase_type invPow2Mont(
    unsigned int logsize, const math::MontMod<typename F::ubase_type>& mont) {
  using U = typename F::ubase_type;
  const U m = mont.m;
  const U m_inv = mont.m_inv;
  // Base = (2^{-1}) * R mod m; acc starts at Montgomery 1 (R mod m).
  U base = mont.toMont(math::MontMod<U>::inv2(m));
  U acc = mont.one;
  unsigned int e = logsize;
  while (e) {
    if (e & 1u) {
      acc = math::MontMod<U>::mul(acc, base, m, m_inv);
    }
    e >>= 1u;
    if (e) {
      base = math::MontMod<U>::mul(base, base, m, m_inv);
    }
  }
  return acc;  // (2^{-logsize}) * R mod m
}

#ifdef __LP64__
/**
 * @brief Cache-friendly Goldilocks radix-2 DIT butterflies (p = 2^64 - 2^32 + 1).
 *        Uses 1-multiply GoldilocksMod::mul directly on standard [0, P) values
 *        and standard primitive roots with zero Montgomery conversion overhead.
 */
template <typename F>
void butterfliesGoldilocks(unsigned int logsize,
                           const F* __restrict__ roots,
                           F* __restrict__ result) {
  const unsigned int size = 1u << logsize;

  // Stage l = 0 (spread = 1): twiddle is 1, only branchless add/sub on pairs.
  for (unsigned int i = 0; i < size; i += 2) {
    const uint64_t u = result[i].rawVal();
    const uint64_t v = result[i + 1].rawVal();
    result[i].setRawVal(math::GoldilocksMod::add(u, v));
    result[i + 1].setRawVal(math::GoldilocksMod::sub(u, v));
  }
  if (logsize < 2) {
    return;
  }

  // Stage l = 1 (spread = 2): single non-trivial twiddle w1 kept in a register.
  {
    const uint64_t w1 = roots[1].rawVal();
    for (unsigned int i = 0; i < size; i += 4) {
      const uint64_t u0 = result[i].rawVal();
      const uint64_t v0 = result[i + 2].rawVal();
      result[i].setRawVal(math::GoldilocksMod::add(u0, v0));
      result[i + 2].setRawVal(math::GoldilocksMod::sub(u0, v0));

      const uint64_t u1 = result[i + 1].rawVal();
      const uint64_t t1 = math::GoldilocksMod::mul(w1, result[i + 3].rawVal());
      result[i + 1].setRawVal(math::GoldilocksMod::add(u1, t1));
      result[i + 3].setRawVal(math::GoldilocksMod::sub(u1, t1));
    }
  }
  if (logsize < 3) {
    return;
  }

  // Stages l >= 2: precompute stage twiddles tw[j] = roots[l]^j in standard
  // form, then sweep contiguous blocks for unit-stride cache locality.
  const unsigned int maxSpread = size >> 1;
  constexpr unsigned int kStackTwCap = 512;
  uint64_t stackTw[kStackTwCap];
  uint64_t* __restrict__ tw = stackTw;
  if (maxSpread > kStackTwCap) {
    thread_local std::vector<uint64_t> tlsTw;
    if (tlsTw.size() < maxSpread) {
      tlsTw.resize(maxSpread);
    }
    tw = tlsTw.data();
  }

  for (unsigned int l = 2, spread = 4; l < logsize; ++l, spread <<= 1) {
    const uint64_t wStep = roots[l].rawVal();
    tw[0] = UINT64_C(1);
    tw[1] = wStep;
    for (unsigned int j = 2; j < spread; ++j) {
      tw[j] = math::GoldilocksMod::mul(tw[j - 1], wStep);
    }

    const unsigned int step = spread << 1;
    for (unsigned int base = 0; base < size; base += step) {
      F* __restrict__ lo = result + base;
      F* __restrict__ hi = lo + spread;
      const uint64_t u0 = lo[0].rawVal();
      const uint64_t v0 = hi[0].rawVal();
      lo[0].setRawVal(math::GoldilocksMod::add(u0, v0));
      hi[0].setRawVal(math::GoldilocksMod::sub(u0, v0));
      for (unsigned int j = 1; j < spread; ++j) {
        const uint64_t u = lo[j].rawVal();
        const uint64_t t = math::GoldilocksMod::mul(tw[j], hi[j].rawVal());
        lo[j].setRawVal(math::GoldilocksMod::add(u, t));
        hi[j].setRawVal(math::GoldilocksMod::sub(u, t));
      }
    }
  }
}
#endif  // __LP64__

/**
 * @brief Cache-friendly Montgomery radix-2 DIT butterflies.
 *        Input and output elements remain in standard [0, m) form; rootsMont
 *        holds primitive roots in Montgomery form (root * R mod m), so each
 *        montMul(twiddle_mont, val_std) directly yields twiddle * val mod m.
 *        Automatically dispatches to 8-wide AVX2 butterflies for 31-bit and
 *        30-bit (lazy [0, 2p)) odd primes when logsize >= 4.
 */
template <typename F>
void butterfliesMont(unsigned int logsize,
                     const typename F::ubase_type* __restrict__ rootsMont,
                     F* __restrict__ result,
                     const math::MontMod<typename F::ubase_type>& mont) {
  using U = typename F::ubase_type;
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (logsize >= 4 && math::avx2::isOddMod31(mont.m) &&
        math::avx2::avx2Supported()) {
      math::avx2::butterfliesAvx2(logsize, rootsMont,
                                  reinterpret_cast<uint32_t*>(result), mont.m,
                                  mont.m_inv, mont.one);
      return;
    }
  }
#endif
  const unsigned int size = 1u << logsize;
  // Hoist modulus constants into registers for the entire FFT.
  const U m = mont.m;
  const U m_inv = mont.m_inv;
  const U oneMont = mont.one;

  // Stage l = 0 (spread = 1): twiddle is 1, so only add/sub on adjacent pairs.
  for (unsigned int i = 0; i < size; i += 2) {
    const U u = result[i].rawVal();
    const U v = result[i + 1].rawVal();
    result[i].setRawVal(math::addNorm(u, v, m));
    result[i + 1].setRawVal(math::subNorm(u, v, m));
  }
  if (logsize < 2) {
    return;
  }

  // Stage l = 1 (spread = 2): only one non-trivial twiddle w1 (kept in a
  // register), touching 4 contiguous elements per iteration.
  {
    const U w1 = rootsMont[1];
    for (unsigned int i = 0; i < size; i += 4) {
      // j = 0 butterfly (twiddle == 1, no multiply)
      const U u0 = result[i].rawVal();
      const U v0 = result[i + 2].rawVal();
      result[i].setRawVal(math::addNorm(u0, v0, m));
      result[i + 2].setRawVal(math::subNorm(u0, v0, m));

      // j = 1 butterfly (twiddle == w1 in Montgomery form)
      const U u1 = result[i + 1].rawVal();
      const U t1 = math::MontMod<U>::mul(w1, result[i + 3].rawVal(), m, m_inv);
      result[i + 1].setRawVal(math::addNorm(u1, t1, m));
      result[i + 3].setRawVal(math::subNorm(u1, t1, m));
    }
  }
  if (logsize < 3) {
    return;
  }

  // Stages l >= 2: precompute stage twiddle powers tw[j] = rootsMont[l]^j
  // (using stack storage up to size <= 1024 to avoid heap allocation), then
  // sweep contiguous blocks [base, base + 2*spread) for unit-stride locality.
  const unsigned int maxSpread = size >> 1;
  constexpr unsigned int kStackTwCap = 512;
  U stackTw[kStackTwCap];
  U* __restrict__ tw = stackTw;
  if (maxSpread > kStackTwCap) {
    thread_local std::vector<U> tlsTw;
    if (tlsTw.size() < maxSpread) {
      tlsTw.resize(maxSpread);
    }
    tw = tlsTw.data();
  }

  for (unsigned int l = 2, spread = 4; l < logsize; ++l, spread <<= 1) {
    // Build Montgomery-form powers tw[j] = (omega_{2*spread}^j) * R mod m.
    const U wStep = rootsMont[l];
    tw[0] = oneMont;
    tw[1] = wStep;
    for (unsigned int j = 2; j < spread; ++j) {
      tw[j] = math::MontMod<U>::mul(tw[j - 1], wStep, m, m_inv);
    }

    const unsigned int step = spread << 1;
    for (unsigned int base = 0; base < size; base += step) {
      F* __restrict__ lo = result + base;
      F* __restrict__ hi = lo + spread;
      // j = 0: twiddle is 1, skip multiplication.
      const U u0 = lo[0].rawVal();
      const U v0 = hi[0].rawVal();
      lo[0].setRawVal(math::addNorm(u0, v0, m));
      hi[0].setRawVal(math::subNorm(u0, v0, m));
      // j = 1..spread-1: unit-stride butterfly on lo[j], hi[j], tw[j].
      for (unsigned int j = 1; j < spread; ++j) {
        const U u = lo[j].rawVal();
        const U t = math::MontMod<U>::mul(tw[j], hi[j].rawVal(), m, m_inv);
        lo[j].setRawVal(math::addNorm(u, t, m));
        hi[j].setRawVal(math::subNorm(u, t, m));
      }
    }
  }
}

// Minimum FFT log-size (limit = 2^logdeg) for parallelizing a single
// polyProduct across pool threads. 32-bit AVX2 FFTs are much faster per core
// than 64-bit/CRT FFTs, so use a higher threshold for 32-bit fields.
template <typename F>
constexpr unsigned int parFftMinLogDeg() {
  return (sizeof(F) == 4) ? 15u : 13u;
}

// Chooses logP >= 1 (P = 2^logP independent sub-FFTs of size 2^(logdeg - logP))
// so that P >= numThreads when possible while keeping each sub-FFT >= 64
// elements (subLog >= 6) for AVX2 and cache-line alignment.
inline unsigned int chooseParLogP(unsigned int logdeg,
                                  unsigned int numThreads) {
  unsigned int logP = 1u;
  while ((1u << logP) < numThreads && (logdeg - logP) > 6u) {
    ++logP;
  }
  return logP;
}

// Computes the power-of-2 number of j-chunks per butterfly block at stage l so
// total parallel tasks >= numThreads while each j-chunk stays >= 64 elements
// (multiple of 8 for AVX2 and 16 for 64-byte cache lines).
inline unsigned int computeStageChunksPerBlock(unsigned int numArrays,
                                               unsigned int numBlocks,
                                               unsigned int spread,
                                               unsigned int numThreads) {
  unsigned int chunksPerBlock = 1u;
  while (numArrays * numBlocks * chunksPerBlock < numThreads &&
         (spread / chunksPerBlock) >= 128u) {
    chunksPerBlock <<= 1;
  }
  return chunksPerBlock;
}

#ifdef __LP64__
// Runs the final logP DIT butterfly stages [subLog, logdeg) across 1 or 2
// Goldilocks arrays in parallel (used by parallel polyProduct).
template <typename F>
void combineTopStagesGoldilocks(unsigned int logdeg, unsigned int subLog,
                                const F* __restrict__ roots, F* arr0, F* arr1,
                                util::ThreadPool* pool) {
  const unsigned int limit = 1u << logdeg;
  const unsigned int numArrays = (arr1 != nullptr) ? 2u : 1u;
  F* arrs[2] = {arr0, arr1};

  thread_local std::vector<uint64_t> tlsTw;
  if (tlsTw.size() < (limit >> 1)) {
    tlsTw.resize(limit >> 1);
  }
  uint64_t* __restrict__ tw = tlsTw.data();

  for (unsigned int l = subLog; l < logdeg; ++l) {
    const unsigned int spread = 1u << l;
    const unsigned int step = spread << 1;
    const unsigned int numBlocks = limit >> (l + 1u);

    const uint64_t wStep = roots[l].rawVal();
    tw[0] = UINT64_C(1);
    tw[1] = wStep;
    for (unsigned int j = 2; j < spread; ++j) {
      tw[j] = math::GoldilocksMod::mul(tw[j - 1], wStep);
    }

    const unsigned int chunksPerBlock =
        computeStageChunksPerBlock(numArrays, numBlocks, spread, pool->size());
    const unsigned int jChunk = spread / chunksPerBlock;
    const unsigned int tasksPerArr = numBlocks * chunksPerBlock;
    const unsigned int totalTasks = numArrays * tasksPerArr;

    pool->parallelFor(0u, totalTasks, [&](unsigned int t) {
      const unsigned int aIdx = t / tasksPerArr;
      const unsigned int rem = t % tasksPerArr;
      const unsigned int blk = rem / chunksPerBlock;
      const unsigned int jc = rem % chunksPerBlock;
      const unsigned int jBegin = jc * jChunk;
      const unsigned int jEnd = jBegin + jChunk;

      F* __restrict__ lo = arrs[aIdx] + blk * step;
      F* __restrict__ hi = lo + spread;
      for (unsigned int j = jBegin; j < jEnd; ++j) {
        const uint64_t u = lo[j].rawVal();
        const uint64_t prod = math::GoldilocksMod::mul(tw[j], hi[j].rawVal());
        lo[j].setRawVal(math::GoldilocksMod::add(u, prod));
        hi[j].setRawVal(math::GoldilocksMod::sub(u, prod));
      }
    });
  }
}
#endif  // __LP64__

// Runs the final logP DIT butterfly stages [subLog, logdeg) across 1 or 2
// Montgomery-kernel arrays in parallel (with 8-wide AVX2 for 31/30-bit primes).
template <typename F>
void combineTopStagesMont(unsigned int logdeg, unsigned int subLog,
                          const typename F::ubase_type* __restrict__ rootsMont,
                          F* arr0, F* arr1,
                          const math::MontMod<typename F::ubase_type>& mont,
                          util::ThreadPool* pool) {
  using U = typename F::ubase_type;
  const unsigned int limit = 1u << logdeg;
  const unsigned int numArrays = (arr1 != nullptr) ? 2u : 1u;
  F* arrs[2] = {arr0, arr1};
  const U m = mont.m;
  const U m_inv = mont.m_inv;
  const U oneMont = mont.one;

#if NTRP_HAS_AVX2_DISPATCH
  bool useAvx2 = false;
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    useAvx2 = math::avx2::isOddMod31(m) && math::avx2::avx2Supported();
  }
#endif

  thread_local std::vector<U> tlsTw;
  if (tlsTw.size() < (limit >> 1)) {
    tlsTw.resize(limit >> 1);
  }
  U* __restrict__ tw = tlsTw.data();

  for (unsigned int l = subLog; l < logdeg; ++l) {
    const unsigned int spread = 1u << l;
    const unsigned int step = spread << 1;
    const unsigned int numBlocks = limit >> (l + 1u);
    const U wStep = rootsMont[l];

#if NTRP_HAS_AVX2_DISPATCH
    if constexpr (std::is_same_v<U, uint32_t> &&
                  sizeof(F) == sizeof(uint32_t)) {
      if (useAvx2 && spread >= 8u) {
        math::avx2::buildTwiddlesAvx2(tw, spread, wStep, oneMont, m, m_inv);
      } else {
        tw[0] = oneMont;
        tw[1] = wStep;
        for (unsigned int j = 2; j < spread; ++j) {
          tw[j] = math::MontMod<U>::mul(tw[j - 1], wStep, m, m_inv);
        }
      }
    } else
#endif
    {
      tw[0] = oneMont;
      tw[1] = wStep;
      for (unsigned int j = 2; j < spread; ++j) {
        tw[j] = math::MontMod<U>::mul(tw[j - 1], wStep, m, m_inv);
      }
    }

    const unsigned int chunksPerBlock =
        computeStageChunksPerBlock(numArrays, numBlocks, spread, pool->size());
    const unsigned int jChunk = spread / chunksPerBlock;
    const unsigned int tasksPerArr = numBlocks * chunksPerBlock;
    const unsigned int totalTasks = numArrays * tasksPerArr;

    pool->parallelFor(0u, totalTasks, [&](unsigned int t) {
      const unsigned int aIdx = t / tasksPerArr;
      const unsigned int rem = t % tasksPerArr;
      const unsigned int blk = rem / chunksPerBlock;
      const unsigned int jc = rem % chunksPerBlock;
      const unsigned int jBegin = jc * jChunk;

      F* __restrict__ lo = arrs[aIdx] + blk * step + jBegin;
      F* __restrict__ hi = lo + spread;
      const U* __restrict__ twSlice = tw + jBegin;

#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (useAvx2) {
          math::avx2::butterflyStageRangeAvx2(reinterpret_cast<uint32_t*>(lo),
                                              reinterpret_cast<uint32_t*>(hi),
                                              twSlice, jChunk, m, m_inv);
          return;
        }
      }
#endif
      for (unsigned int j = 0; j < jChunk; ++j) {
        const U u = lo[j].rawVal();
        const U prod = math::MontMod<U>::mul(twSlice[j], hi[j].rawVal(), m, m_inv);
        lo[j].setRawVal(math::addNorm(u, prod, m));
        hi[j].setRawVal(math::subNorm(u, prod, m));
      }
    });
  }
}

// Runs the final logP DIT butterfly stages [subLog, logdeg) across 1 or 2
// generic field arrays (Field_uint2x, CRT, CRT2) in parallel.
template <typename F>
void combineTopStagesGeneric(unsigned int logdeg, unsigned int subLog,
                             const F* __restrict__ roots, F* arr0, F* arr1,
                             util::ThreadPool* pool) {
  const unsigned int limit = 1u << logdeg;
  const unsigned int numArrays = (arr1 != nullptr) ? 2u : 1u;
  F* arrs[2] = {arr0, arr1};

  thread_local std::vector<F> tlsTw;
  if (tlsTw.size() < (limit >> 1)) {
    tlsTw.resize(limit >> 1);
  }
  F* __restrict__ tw = tlsTw.data();

  for (unsigned int l = subLog; l < logdeg; ++l) {
    const unsigned int spread = 1u << l;
    const unsigned int step = spread << 1;
    const unsigned int numBlocks = limit >> (l + 1u);

    tw[0].template setTo<1>();
    tw[1] = roots[l];
    for (unsigned int j = 2; j < spread; ++j) {
      tw[j] = tw[j - 1] * roots[l];
    }

    const unsigned int chunksPerBlock =
        computeStageChunksPerBlock(numArrays, numBlocks, spread, pool->size());
    const unsigned int jChunk = spread / chunksPerBlock;
    const unsigned int tasksPerArr = numBlocks * chunksPerBlock;
    const unsigned int totalTasks = numArrays * tasksPerArr;

    pool->parallelFor(0u, totalTasks, [&](unsigned int t) {
      const unsigned int aIdx = t / tasksPerArr;
      const unsigned int rem = t % tasksPerArr;
      const unsigned int blk = rem / chunksPerBlock;
      const unsigned int jc = rem % chunksPerBlock;
      const unsigned int jBegin = jc * jChunk;

      F* __restrict__ lo = arrs[aIdx] + blk * step + jBegin;
      F* __restrict__ hi = lo + spread;
      const F* __restrict__ twSlice = tw + jBegin;
      for (unsigned int j = 0; j < jChunk; ++j) {
        const F prod = twSlice[j] * hi[j];
        hi[j] = lo[j] - prod;
        lo[j] += prod;
      }
    });
  }
}

}  // namespace detail

/******************************************************************************/
/* @brief
 * @param logsize - input size 2^logsize
 * @param roots - input, primitive roots of unity, will use logsize of them
 * @param result - input/output
 */
template <typename F>
void butterflies(unsigned int logsize, const F* roots, F* result) {
  const unsigned int size = (1 << logsize);
  F temp, root;

  for (unsigned int l = 0, spread = 1; l < logsize; ++l, spread <<= 1) {
    for (unsigned int i = 0; i < size; i += (spread << 1)) {
      temp = result[i + spread];
      result[i + spread] = result[i] - temp;
      result[i] += temp;
    }
    root = roots[l];  // Each recursive DFT uses l-th root of unity
    for (unsigned int j = 1; j < spread; ++j, root *= roots[l]) {
      for (unsigned int i = j; i < size; i += (spread << 1)) {
        temp = root * result[i + spread];
        result[i + spread] = result[i] - temp;
        result[i] += temp;
      }
    }
  }
}
/******************************************************************************/
// A radix-2 decimation-in-time (DIT) FFT
// Descrete Fourier Transform (DFT)
// Given vector coeffs returns vector result of size n=2^logsize
// such that
//  result[k] = sum_{j=0}^{n-1} coeffs[j] omega_n^{kj}
template <typename F>
void transform(unsigned int logsize, const F* coeffs, F* result) {
  if (logsize < 1) {
    result[0] = coeffs[0];
    return;
  }
  const unsigned int size = (1 << logsize);

  // Permute the input to bit-reversed order using thread-safe cached table.
  boost::scoped_array<unsigned int> ownedPerm;
  const unsigned int* __restrict__ perm = cachedBitrevPerm(logsize);
  if (perm == nullptr) {
    ownedPerm.reset(bitrevPerm(logsize));
    perm = ownedPerm.get();
  }
  for (unsigned int i = 0; i < size; i++) {
    result[i] = coeffs[perm[i]];
  }

#ifdef __LP64__
  // Specialized 1-multiply Goldilocks butterflies (p = 2^64 - 2^32 + 1).
  if constexpr (math::is_goldilocks_field<F>::value) {
    detail::butterfliesGoldilocks<F>(logsize, F::getPrimRoots(), result);
    return;
  }
#endif

  // Use Montgomery butterflies (with AVX2 for 31/30-bit primes) when available.
  if constexpr (math::has_mont_kernel<F>::value) {
    const auto mont = F::getMontMod();
    const auto* rootsMont = F::getPrimRootsMont();
    if (mont.isValid() && rootsMont != nullptr) {
      detail::butterfliesMont<F>(logsize, rootsMont, result, mont);
      return;
    }
  }
  butterflies(logsize, F::getPrimRoots(), result);
}
/******************************************************************************/
template <typename F>
void inverse(unsigned int logsize, const F* points, F* result) {
  if (logsize < 1) {
    result[0] = points[0];
    return;
  }

  const unsigned int size = (1 << logsize);

  // Permute the input to bit-reversed order using thread-safe cached table.
  boost::scoped_array<unsigned int> ownedPerm;
  const unsigned int* __restrict__ perm = cachedBitrevPerm(logsize);
  if (perm == nullptr) {
    ownedPerm.reset(bitrevPerm(logsize));
    perm = ownedPerm.get();
  }
  for (unsigned int i = 0; i < size; i++) {
    result[i] = points[perm[i]];
  }

#ifdef __LP64__
  // Fast Goldilocks path: 1-multiply inverse butterflies + O(1) 2^{-logsize}.
  if constexpr (math::is_goldilocks_field<F>::value) {
    detail::butterfliesGoldilocks<F>(logsize, F::getPrimRootInvs(), result);
    const uint64_t invSize = math::GoldilocksMod::invPow2(logsize);
    F* __restrict__ out = result;
    for (unsigned int i = 0; i < size; ++i) {
      out[i].setRawVal(math::GoldilocksMod::mul(out[i].rawVal(), invSize));
    }
    return;
  }
#endif

  // Fast Montgomery path: inverse butterflies + division-free 1/size scaling.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    const auto* invRootsMont = F::getPrimRootInvsMont();
    if (mont.isValid() && invRootsMont != nullptr) {
      detail::butterfliesMont<F>(logsize, invRootsMont, result, mont);
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      // invSizeMont = (2^{-logsize}) * R mod m; montMul yields standard form.
      const U invSizeMont = detail::invPow2Mont<F>(logsize, mont);
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (size >= 8 && math::avx2::isOddMod31(m) &&
            math::avx2::avx2Supported()) {
          math::avx2::mulScalarInPlaceAvx2(reinterpret_cast<uint32_t*>(result),
                                           invSizeMont, size, m, m_inv);
          return;
        }
      }
#endif
      F* __restrict__ out = result;
      for (unsigned int i = 0; i < size; ++i) {
        out[i].setRawVal(
            math::MontMod<U>::mul(out[i].rawVal(), invSizeMont, m, m_inv));
      }
      return;
    }
  }

  butterflies(logsize, F::getPrimRootInvs(), result);
  F fSize(size);

  // This should never happen for proper field, this is verified by unit tests
  // as 2 is not a zero devisor
  ASSERT0(fSize.hasInverse())
      .msg("Does not have inverse in math::fft::inverse");

  F invsize = fSize.getInverse();
  math::BulkOps<F>::mulScalarInPlace(result, invsize, size);
}
/******************************************************************************/
template <typename F>
void polyProduct(unsigned int nCoeffs, const F* left, const F* right, F* prod,
                 util::ThreadPool* pool) {
  if (nCoeffs < 1) {
    return;
  }
  if (nCoeffs < 2) {
    F::multiply(&prod[0], left[0], right[0]);
    return;
  }
  // product will be twice as big hence +1
  const unsigned int logdeg = 1 + math::intlog(nCoeffs);
  const unsigned int limit = static_cast<unsigned int>(1) << logdeg;

  // Reuse thread-local scratch buffer to avoid per-call malloc/mmap contention
  // and kernel TLB shootdowns across parallel worker threads.
  thread_local std::vector<F> tlsBuf;
  const size_t need = static_cast<size_t>(limit) * 3u;
  if (tlsBuf.size() < need) {
    tlsBuf.resize(need);
  }
  F* __restrict__ coeffs = tlsBuf.data();
  F* __restrict__ leftFT = coeffs + limit;
  F* __restrict__ rightFT = leftFT + limit;

  const bool useParallel =
      pool != nullptr && pool->size() > 1u && !util::ThreadPool::inWorker() &&
      logdeg >= detail::parFftMinLogDeg<F>();

#ifdef __LP64__
  // Specialized Goldilocks convolution path: 1-multiply butterflies, pointwise
  // product, and O(1) 2^{-logdeg} scaling with a single shared bitrevPerm.
  if constexpr (math::is_goldilocks_field<F>::value) {
    boost::scoped_array<unsigned int> ownedPerm;
    const unsigned int* __restrict__ p = cachedBitrevPerm(logdeg);
    if (p == nullptr) {
      ownedPerm.reset(bitrevPerm(logdeg));
      p = ownedPerm.get();
    }
    const F* roots = F::getPrimRoots();
    const F* invRoots = F::getPrimRootInvs();
    const uint64_t invSize = math::GoldilocksMod::invPow2(logdeg);

    if (useParallel) {
      const unsigned int logP = detail::chooseParLogP(logdeg, pool->size());
      const unsigned int P = 1u << logP;
      const unsigned int subLog = logdeg - logP;
      const unsigned int subN = 1u << subLog;

      // Forward bit-reversal + local sub-FFTs for both leftFT and rightFT.
      pool->parallelFor(0u, 2u * P, [&](unsigned int t) {
        const bool isRight = (t >= P);
        const unsigned int blk = isRight ? (t - P) : t;
        const F* __restrict__ src = isRight ? right : left;
        F* __restrict__ dst = (isRight ? rightFT : leftFT) + blk * subN;
        const unsigned int* __restrict__ pSlice = p + blk * subN;
        for (unsigned int j = 0; j < subN; ++j) {
          const unsigned int idx = pSlice[j];
          dst[j].setRawVal((idx < nCoeffs) ? src[idx].rawVal() : UINT64_C(0));
        }
        detail::butterfliesGoldilocks<F>(subLog, roots, dst);
      });

      // Top logP forward butterfly stages for both leftFT and rightFT together.
      detail::combineTopStagesGoldilocks<F>(logdeg, subLog, roots, leftFT,
                                            rightFT, pool);

      // Parallel pointwise multiply.
      pool->parallelFor(0u, P, [&](unsigned int blk) {
        const unsigned int base = blk * subN;
        for (unsigned int j = 0; j < subN; ++j) {
          leftFT[base + j].setRawVal(math::GoldilocksMod::mul(
              leftFT[base + j].rawVal(), rightFT[base + j].rawVal()));
        }
      });

      // Inverse bit-reversal + local sub-FFTs.
      pool->parallelFor(0u, P, [&](unsigned int blk) {
        const unsigned int base = blk * subN;
        F* __restrict__ dst = coeffs + base;
        const unsigned int* __restrict__ pSlice = p + base;
        for (unsigned int j = 0; j < subN; ++j) {
          dst[j] = leftFT[pSlice[j]];
        }
        detail::butterfliesGoldilocks<F>(subLog, invRoots, dst);
      });

      // Top logP inverse butterfly stages.
      detail::combineTopStagesGoldilocks<F>(logdeg, subLog, invRoots, coeffs,
                                            nullptr, pool);

      // Parallel final scaling into prod[0..nCoeffs-1].
      const unsigned int active = pool->size();
      const unsigned int rawChunk = (nCoeffs + active - 1u) / active;
      const unsigned int chunk = ((rawChunk + 7u) / 8u) * 8u;
      pool->parallelRun(active, [&](unsigned int w) {
        const unsigned int begin = w * chunk;
        const unsigned int end = std::min(begin + chunk, nCoeffs);
        for (unsigned int i = begin; i < end; ++i) {
          prod[i].setRawVal(
              math::GoldilocksMod::mul(coeffs[i].rawVal(), invSize));
        }
      });
      return;
    }

    for (unsigned int i = 0; i < limit; ++i) {
      const unsigned int idx = p[i];
      leftFT[i].setRawVal((idx < nCoeffs) ? left[idx].rawVal() : UINT64_C(0));
    }
    detail::butterfliesGoldilocks<F>(logdeg, roots, leftFT);

    for (unsigned int i = 0; i < limit; ++i) {
      const unsigned int idx = p[i];
      rightFT[i].setRawVal((idx < nCoeffs) ? right[idx].rawVal() : UINT64_C(0));
    }
    detail::butterfliesGoldilocks<F>(logdeg, roots, rightFT);

    for (unsigned int i = 0; i < limit; ++i) {
      leftFT[i].setRawVal(
          math::GoldilocksMod::mul(leftFT[i].rawVal(), rightFT[i].rawVal()));
    }

    for (unsigned int i = 0; i < limit; ++i) {
      coeffs[i] = leftFT[p[i]];
    }
    detail::butterfliesGoldilocks<F>(logdeg, invRoots, coeffs);

    for (unsigned int i = 0; i < nCoeffs; ++i) {
      prod[i].setRawVal(math::GoldilocksMod::mul(coeffs[i].rawVal(), invSize));
    }
    return;
  }
#endif

  // Fast Montgomery convolution path (AVX2-accelerated for 31/30-bit primes):
  // eliminates input/output Montgomery conversions by folding the R^{-1} from
  // pointwise montMul into the final inverse-FFT scale factor (2^{-logdeg}*R^2).
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    const auto* rootsMont = F::getPrimRootsMont();
    const auto* invRootsMont = F::getPrimRootInvsMont();
    if (mont.isValid() && rootsMont != nullptr && invRootsMont != nullptr) {
      // Reuse thread-safe cached bit-reversal permutation across all 3 FFTs.
      boost::scoped_array<unsigned int> ownedPerm;
      const unsigned int* __restrict__ p = cachedBitrevPerm(logdeg);
      if (p == nullptr) {
        ownedPerm.reset(bitrevPerm(logdeg));
        p = ownedPerm.get();
      }
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U invSizeR2 = mont.toMont(detail::invPow2Mont<F>(logdeg, mont));
#if NTRP_HAS_AVX2_DISPATCH
      bool useAvx2 = false;
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        useAvx2 = math::avx2::isOddMod31(m) && math::avx2::avx2Supported();
      }
#endif

      if (useParallel) {
        const unsigned int logP = detail::chooseParLogP(logdeg, pool->size());
        const unsigned int P = 1u << logP;
        const unsigned int subLog = logdeg - logP;
        const unsigned int subN = 1u << subLog;

        // Forward bit-reversal + local sub-FFTs for both leftFT and rightFT.
        pool->parallelFor(0u, 2u * P, [&](unsigned int t) {
          const bool isRight = (t >= P);
          const unsigned int blk = isRight ? (t - P) : t;
          const F* __restrict__ src = isRight ? right : left;
          F* __restrict__ dst = (isRight ? rightFT : leftFT) + blk * subN;
          const unsigned int* __restrict__ pSlice = p + blk * subN;
          for (unsigned int j = 0; j < subN; ++j) {
            const unsigned int idx = pSlice[j];
            dst[j].setRawVal((idx < nCoeffs) ? src[idx].rawVal() : U(0));
          }
          detail::butterfliesMont<F>(subLog, rootsMont, dst, mont);
        });

        // Top logP forward butterfly stages for both leftFT and rightFT.
        detail::combineTopStagesMont<F>(logdeg, subLog, rootsMont, leftFT,
                                        rightFT, mont, pool);

        // Parallel pointwise Montgomery multiply.
        pool->parallelFor(0u, P, [&](unsigned int blk) {
          const unsigned int base = blk * subN;
#if NTRP_HAS_AVX2_DISPATCH
          if constexpr (std::is_same_v<U, uint32_t> &&
                        sizeof(F) == sizeof(uint32_t)) {
            if (useAvx2) {
              math::avx2::montMulInPlaceAvx2(
                  reinterpret_cast<uint32_t*>(leftFT + base),
                  reinterpret_cast<const uint32_t*>(rightFT + base), subN, m,
                  m_inv);
              return;
            }
          }
#endif
          for (unsigned int j = 0; j < subN; ++j) {
            leftFT[base + j].setRawVal(math::MontMod<U>::mul(
                leftFT[base + j].rawVal(), rightFT[base + j].rawVal(), m,
                m_inv));
          }
        });

        // Inverse bit-reversal + local sub-FFTs.
        pool->parallelFor(0u, P, [&](unsigned int blk) {
          const unsigned int base = blk * subN;
          F* __restrict__ dst = coeffs + base;
          const unsigned int* __restrict__ pSlice = p + base;
          for (unsigned int j = 0; j < subN; ++j) {
            dst[j] = leftFT[pSlice[j]];
          }
          detail::butterfliesMont<F>(subLog, invRootsMont, dst, mont);
        });

        // Top logP inverse butterfly stages.
        detail::combineTopStagesMont<F>(logdeg, subLog, invRootsMont, coeffs,
                                        nullptr, mont, pool);

        // Parallel final scaling into prod[0..nCoeffs-1].
        const unsigned int align = (sizeof(U) == 4) ? 16u : 8u;
        const unsigned int active =
            std::min(pool->size(), (nCoeffs + align - 1u) / align);
        const unsigned int rawChunk = (nCoeffs + active - 1u) / active;
        const unsigned int chunk = ((rawChunk + align - 1u) / align) * align;
        pool->parallelRun(active, [&](unsigned int w) {
          const unsigned int begin = w * chunk;
          if (begin >= nCoeffs) {
            return;
          }
          const unsigned int len = std::min(chunk, nCoeffs - begin);
#if NTRP_HAS_AVX2_DISPATCH
          if constexpr (std::is_same_v<U, uint32_t> &&
                        sizeof(F) == sizeof(uint32_t)) {
            if (useAvx2 && len >= 8u) {
              math::avx2::mulScalarAvx2(
                  reinterpret_cast<uint32_t*>(prod + begin),
                  reinterpret_cast<const uint32_t*>(coeffs + begin), invSizeR2,
                  len, m, m_inv);
              return;
            }
          }
#endif
          for (unsigned int i = begin; i < begin + len; ++i) {
            prod[i].setRawVal(
                math::MontMod<U>::mul(coeffs[i].rawVal(), invSizeR2, m, m_inv));
          }
        });
        return;
      }

      // Fuse zero-padding and bit-reversal directly into leftFT, then forward FFT.
      for (unsigned int i = 0; i < limit; ++i) {
        const unsigned int idx = p[i];
        leftFT[i].setRawVal((idx < nCoeffs) ? left[idx].rawVal() : U(0));
      }
      detail::butterfliesMont<F>(logdeg, rootsMont, leftFT, mont);

      // Fuse zero-padding and bit-reversal directly into rightFT, then forward FFT.
      for (unsigned int i = 0; i < limit; ++i) {
        const unsigned int idx = p[i];
        rightFT[i].setRawVal((idx < nCoeffs) ? right[idx].rawVal() : U(0));
      }
      detail::butterfliesMont<F>(logdeg, rootsMont, rightFT, mont);

      // Pointwise Montgomery multiply: leftFT[i] * rightFT[i] * R^{-1} mod m.
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (limit >= 8 && useAvx2) {
          math::avx2::montMulInPlaceAvx2(reinterpret_cast<uint32_t*>(leftFT),
                                         reinterpret_cast<const uint32_t*>(rightFT),
                                         limit, m, m_inv);
        } else {
          for (unsigned int i = 0; i < limit; ++i) {
            leftFT[i].setRawVal(math::MontMod<U>::mul(
                leftFT[i].rawVal(), rightFT[i].rawVal(), m, m_inv));
          }
        }
      } else
#endif
      {
        for (unsigned int i = 0; i < limit; ++i) {
          leftFT[i].setRawVal(math::MontMod<U>::mul(leftFT[i].rawVal(),
                                                    rightFT[i].rawVal(), m,
                                                    m_inv));
        }
      }

      // Bit-reverse and run inverse butterflies (linear, preserves R^{-1}).
      for (unsigned int i = 0; i < limit; ++i) {
        coeffs[i] = leftFT[p[i]];
      }
      detail::butterfliesMont<F>(logdeg, invRootsMont, coeffs, mont);

      // Scale only the needed nCoeffs outputs by (2^{-logdeg} * R^2 mod m):
      // montMul(raw * R^{-1}, 2^{-logdeg} * R^2) == raw * 2^{-logdeg} (standard).
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (nCoeffs >= 8 && useAvx2) {
          math::avx2::mulScalarAvx2(reinterpret_cast<uint32_t*>(prod),
                                    reinterpret_cast<const uint32_t*>(coeffs),
                                    invSizeR2, nCoeffs, m, m_inv);
          return;
        }
      }
#endif
      for (unsigned int i = 0; i < nCoeffs; ++i) {
        prod[i].setRawVal(
            math::MontMod<U>::mul(coeffs[i].rawVal(), invSizeR2, m, m_inv));
      }
      return;
    }
  }

  // Generic path (Field_uint2x, CRT, CRT2).
  if (useParallel) {
    boost::scoped_array<unsigned int> ownedPerm;
    const unsigned int* __restrict__ p = cachedBitrevPerm(logdeg);
    if (p == nullptr) {
      ownedPerm.reset(bitrevPerm(logdeg));
      p = ownedPerm.get();
    }
    const F* roots = F::getPrimRoots();
    const F* invRoots = F::getPrimRootInvs();
    const unsigned int logP = detail::chooseParLogP(logdeg, pool->size());
    const unsigned int P = 1u << logP;
    const unsigned int subLog = logdeg - logP;
    const unsigned int subN = 1u << subLog;

    pool->parallelFor(0u, 2u * P, [&](unsigned int t) {
      const bool isRight = (t >= P);
      const unsigned int blk = isRight ? (t - P) : t;
      const F* __restrict__ src = isRight ? right : left;
      F* __restrict__ dst = (isRight ? rightFT : leftFT) + blk * subN;
      const unsigned int* __restrict__ pSlice = p + blk * subN;
      for (unsigned int j = 0; j < subN; ++j) {
        const unsigned int idx = pSlice[j];
        if (idx < nCoeffs) {
          dst[j] = src[idx];
        } else {
          dst[j].template setTo<0>();
        }
      }
      butterflies<F>(subLog, roots, dst);
    });

    detail::combineTopStagesGeneric<F>(logdeg, subLog, roots, leftFT, rightFT,
                                       pool);

    pool->parallelFor(0u, P, [&](unsigned int blk) {
      const unsigned int base = blk * subN;
      math::BulkOps<F>::mulInPlace(leftFT + base, rightFT + base, subN);
    });

    pool->parallelFor(0u, P, [&](unsigned int blk) {
      const unsigned int base = blk * subN;
      F* __restrict__ dst = coeffs + base;
      const unsigned int* __restrict__ pSlice = p + base;
      for (unsigned int j = 0; j < subN; ++j) {
        dst[j] = leftFT[pSlice[j]];
      }
      butterflies<F>(subLog, invRoots, dst);
    });

    detail::combineTopStagesGeneric<F>(logdeg, subLog, invRoots, coeffs,
                                       nullptr, pool);

    F fSize(limit);
    ASSERT0(fSize.hasInverse())
        .msg("Does not have inverse in math::fft::polyProduct");
    const F invsize = fSize.getInverse();
    const unsigned int active = pool->size();
    const unsigned int rawChunk = (nCoeffs + active - 1u) / active;
    const unsigned int chunk = ((rawChunk + 7u) / 8u) * 8u;
    pool->parallelRun(active, [&](unsigned int w) {
      const unsigned int begin = w * chunk;
      const unsigned int end = std::min(begin + chunk, nCoeffs);
      for (unsigned int i = begin; i < end; ++i) {
        prod[i] = coeffs[i] * invsize;
      }
    });
    return;
  }

  unsigned int i;
  // Copy over coefficients of left into double sized buffer.
  for (i = 0; i < nCoeffs; ++i) coeffs[i] = left[i];
  // Set higher degrees to 0
  for (; i < limit; ++i) coeffs[i].template setTo<0>();

  transform<F>(logdeg, coeffs, leftFT);  // do DFT

  // Repeat for 'right' polynomial coefficients
  for (i = 0; i < nCoeffs; ++i) coeffs[i] = right[i];
  transform<F>(logdeg, coeffs, rightFT);  // do DFT

  // Multiply transformed values
  math::BulkOps<F>::mulInPlace(leftFT, rightFT, limit);

  inverse<F>(logdeg, leftFT, coeffs);

  // mod x^nCoeffs
  for (i = 0; i < nCoeffs; ++i) prod[i] = coeffs[i];
}
/******************************************************************************/
template <typename F>
void rootsToPolyStage(unsigned int nRoots, unsigned int maxdeg, const F* in,
                      F* out, util::ThreadPool* pool) {
  const unsigned int maxdeg2 = maxdeg << 1;
  const unsigned int numBlocks = (nRoots + maxdeg2 - 1u) / maxdeg2;

  auto runBlock = [&](unsigned int i, F* left, F* right, F* prod,
                      util::ThreadPool* innerPool) {
    if (i + maxdeg >= nRoots) {  // Just copy remaining
      for (unsigned int j = i; j < nRoots; j++) {
        out[j] = in[j];
      }
    } else {
      for (unsigned int j = 0; j < maxdeg; j++) {
        left[j] = in[i + j];
        if (i + maxdeg + j < nRoots) {
          right[j] = in[i + maxdeg + j];
        } else {
          if (i + maxdeg + j > nRoots) {
            right[j].template setTo<0>();
          } else {
            right[j].template setTo<1>();
          }
        }
        left[maxdeg + j].template setTo<0>();
        right[maxdeg + j].template setTo<0>();
      }
      // (sum(left[i]*x^i) + x^maxdeg) * (sum(right[i]*x^i) + x^maxdeg)
      //  == x^2*maxdeg + x^maxdeg * (sum((left[i] + right[i])*x^i)
      // + sum(left[i]*x^i) * sum(right[i]*x^i)
      polyProduct<F>(maxdeg2, left, right, prod, innerPool);

      for (unsigned int j = 0; (i + j < nRoots) && (j < maxdeg2); j++) {
        out[i + j] = prod[j];
      }
      if (i + maxdeg < nRoots) {
        const unsigned int rightLen =
            ((nRoots - (i + maxdeg)) < maxdeg) ? (nRoots - (i + maxdeg))
                                               : maxdeg;
        math::BulkOps<F>::addInPlace(out + i + maxdeg, right, rightLen);
      }
      if (i + maxdeg2 <= nRoots) {
        math::BulkOps<F>::addInPlace(out + i + maxdeg, left, maxdeg);
      }
    }
  };

  const bool canParallel =
      pool != nullptr && pool->size() > 1u && !util::ThreadPool::inWorker();

  // Parallel across independent blocks when there are >= 2 blocks (unless there
  // are only 2 giant blocks where inner parallel FFT uses more cores).
  const unsigned int innerFftMinDeg2 = (sizeof(F) == 4) ? 8192u : 2048u;
  if (canParallel && numBlocks >= 2u &&
      !(numBlocks == 2u && maxdeg2 >= innerFftMinDeg2 && pool->size() >= 4u)) {
    std::atomic<unsigned int> nextBlock(0u);
    const unsigned int active = std::min(pool->size(), numBlocks);
    pool->parallelRun(active, [&](unsigned int) {
      boost::scoped_array<F> scratch(new F[maxdeg2 * 3u]);
      F* left = scratch.get();
      F* right = left + maxdeg2;
      F* prod = right + maxdeg2;
      for (;;) {
        const unsigned int blk =
            nextBlock.fetch_add(1u, std::memory_order_relaxed);
        if (blk >= numBlocks) {
          break;
        }
        runBlock(blk * maxdeg2, left, right, prod, nullptr);
      }
    });
    return;
  }

  boost::scoped_array<F> scratch(new F[maxdeg2 * 3u]);
  F* left = scratch.get();
  F* right = left + maxdeg2;
  F* prod = right + maxdeg2;
  util::ThreadPool* innerPool = canParallel ? pool : nullptr;
  for (unsigned int i = 0; i < nRoots; i += maxdeg2) {
    runBlock(i, left, right, prod, innerPool);
  }
}

//*****************************************************************************
template <typename F>
void rootsToPoly(unsigned int nRoots, const F* roots, F* coeffs) {
  for (unsigned int i = 0; i < nRoots; i += 2) {
    if (i + 1 >= nRoots) {
      coeffs[i] = -roots[i];
    } else {
      coeffs[i] = roots[i] * roots[i + 1];
      coeffs[i + 1] = -roots[i] - roots[i + 1];
    }
  }

  unsigned int logsize = math::intlog(nRoots);

  for (unsigned int logdeg = 1; logdeg < logsize; logdeg++) {
    unsigned int deg = 1 << logdeg;
    rootsToPolyStage<F>(nRoots, deg, coeffs, coeffs);
  }
}

//*****************************************************************************

template <typename F>
void polyInvert(unsigned int nCoeffs, const F* poly, F* result,
                util::ThreadPool* pool) {
  thread_local std::vector<F> tlsProd;
  if (tlsProd.size() < nCoeffs) {
    tlsProd.resize(nCoeffs);
  }
  F* prod = tlsProd.data();
  ASSERT1(poly[0].hasInverse())
      .msg(
          "Passed in polynomial has no invertible constant term, "
          "polynomial inverse does not exist");

  result[0] = poly[0].getInverse();
  for (unsigned int i = 1; i < nCoeffs; ++i) {
    result[i].template setTo<0>();
  }

  unsigned int newDeg;
  for (unsigned int oldDeg = 1, i = math::intlog(nCoeffs); i > 0;
       i--, oldDeg = newDeg) {
    newDeg = nCoeffs >> (i - 1);

    if ((newDeg << (i - 1)) < nCoeffs) {
      newDeg++;
    }

    polyProduct<F>(newDeg, poly, result, prod, pool);  // prod % x^oldDeg == 1

    for (unsigned int j = oldDeg; j < newDeg; j++) {
      prod[j] = -prod[j];
    }

    polyProduct<F>(newDeg - oldDeg, prod + oldDeg, result, result + oldDeg,
                   pool);
    // inverse += x^oldDeg * inverse * (prod / x^oldDeg)
  }
}

//*****************************************************************************

template <typename F>
void polyDivMod(unsigned int aNTerms, const F* a, unsigned int bNTerms,
                const F* b, F* remquo, util::ThreadPool* pool) {
  unsigned int i;
  for (i = 0; (i < aNTerms) && (i < bNTerms - 1); i++) {
    remquo[i] = a[i];
  }
  if (aNTerms < bNTerms) return;

  // Invert reverse of divisor using reusable thread-local scratch buffers.
  unsigned int qNTerms = aNTerms - bNTerms + 1;
  thread_local std::vector<F> tlsScratch;
  const size_t need = static_cast<size_t>(aNTerms) * 2u + qNTerms;
  if (tlsScratch.size() < need) {
    tlsScratch.resize(need);
  }
  F* tmp = tlsScratch.data();
  F* prod = tmp + aNTerms;
  F* bRevInverse = prod + aNTerms;

  for (i = 0; (i < qNTerms) && (i < bNTerms); i++) {
    tmp[i] = b[bNTerms - 1 - i];  // reverse b
  }
  for (; i < qNTerms; ++i) {
    tmp[i].template setTo<0>();
  }

  polyInvert<F>(qNTerms, tmp, bRevInverse, pool);  // compute inverse of rev b

  // Calculate quotient
  for (i = 0; i < qNTerms; i++) {
    tmp[i] = a[aNTerms - 1 - i];
  }  // rev a

  polyProduct<F>(qNTerms, tmp, bRevInverse, tmp, pool);

  for (i = 0; i < qNTerms; i++) {
    remquo[bNTerms - 1 + i] = tmp[qNTerms - 1 - i];
  }

  // Calculate remainder via r = a - b*q
  // tmp <- b
  for (i = 0; i < bNTerms; ++i) {
    tmp[i] = b[i];
  }
  for (; i < aNTerms; ++i) {
    tmp[i].template setTo<0>();
  }

  // prod <- q
  for (i = 0; i < qNTerms; i++) {
    prod[i] = remquo[bNTerms - 1 + i];
  }
  for (; i < aNTerms; ++i) {
    prod[i].template setTo<0>();
  }

  polyProduct<F>(aNTerms, prod, tmp, prod, pool);  // get b*q

  if (bNTerms > 1) {
    math::BulkOps<F>::subInPlace(remquo, prod, bNTerms - 1);
  }
}

}  // namespace math::fft
