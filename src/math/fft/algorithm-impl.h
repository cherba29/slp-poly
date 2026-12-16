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

#include <boost/scoped_array.hpp>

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
  boost::scoped_array<uint64_t> heapTw;
  uint64_t* __restrict__ tw = stackTw;
  if (maxSpread > kStackTwCap) {
    heapTw.reset(new uint64_t[maxSpread]);
    tw = heapTw.get();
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
  boost::scoped_array<U> heapTw;
  U* __restrict__ tw = stackTw;
  if (maxSpread > kStackTwCap) {
    heapTw.reset(new U[maxSpread]);
    tw = heapTw.get();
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
void polyProduct(unsigned int nCoeffs, const F* left, const F* right, F* prod) {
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

  // Do single memory allocation, and ensure automatic deallocation
  boost::scoped_array<F> buffer(new F[(limit << 1) + limit]);  // 3 times
  F* __restrict__ coeffs = buffer.get();
  F* __restrict__ leftFT = coeffs + limit;
  F* __restrict__ rightFT = leftFT + limit;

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

    const uint64_t invSize = math::GoldilocksMod::invPow2(logdeg);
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
      const U m = mont.m;
      const U m_inv = mont.m_inv;
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (limit >= 8 && math::avx2::isOddMod31(m) &&
            math::avx2::avx2Supported()) {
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
      const U invSizeR2 = mont.toMont(detail::invPow2Mont<F>(logdeg, mont));
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (nCoeffs >= 8 && math::avx2::isOddMod31(m) &&
            math::avx2::avx2Supported()) {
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
                      F* out) {
  unsigned int i;
  unsigned int j;
  // unsigned int logdeg = math::intlog(maxdeg);

  const unsigned int maxdeg2 = maxdeg << 1;
  F* left = new F[maxdeg2];
  F* right = new F[maxdeg2];
  F* prod = new F[maxdeg2];

  for (i = 0; i < nRoots; i += maxdeg2) {
    if (i + maxdeg >= nRoots) {  // Just copy remaining
      for (j = i; j < nRoots; j++) {
        out[j] = in[j];
      }
    } else {
      for (j = 0; j < maxdeg; j++) {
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
        // right[j] = (i+maxdeg+j < nRoots)?
        //     in[i+maxdeg+j]: F((i+maxdeg+j > nRoots)? 0: 1);
        left[maxdeg + j].template setTo<0>();
        right[maxdeg + j].template setTo<0>();
      }
      // (sum(left[i]*x^i) + x^maxdeg) * (sum(right[i]*x^i) + x^maxdeg)
      //  == x^2*maxdeg +	x^maxdeg * (sum((left[i] + right[i])*x^i)
      // + sum(left[i]*x^i) * sum(right[i]*x^i)

      polyProduct<F>(maxdeg2, left, right, prod);

      for (j = 0; (i + j < nRoots) && (j < maxdeg2); j++) {
        out[i + j] = prod[j];
      }
      if (i + maxdeg < nRoots) {
        const unsigned int rightLen =
            ((nRoots - (i + maxdeg)) < maxdeg) ? (nRoots - (i + maxdeg)) : maxdeg;
        math::BulkOps<F>::addInPlace(out + i + maxdeg, right, rightLen);
      }
      if (i + maxdeg2 <= nRoots) {
        math::BulkOps<F>::addInPlace(out + i + maxdeg, left, maxdeg);
      }
    }
  }
  delete[] left;
  delete[] right;
  delete[] prod;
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
void polyInvert(unsigned int nCoeffs, const F* poly, F* result) {
  F* prod = new F[nCoeffs];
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

    polyProduct<F>(newDeg, poly, result, prod);  // prod % x^oldDeg == 1

    for (unsigned int j = oldDeg; j < newDeg; j++) {
      prod[j] = -prod[j];
    }

    polyProduct<F>(newDeg - oldDeg, prod + oldDeg, result, result + oldDeg);
    // inverse += x^oldDeg * inverse * (prod / x^oldDeg)
  }

  delete[] prod;
}

//*****************************************************************************

template <typename F>
void polyDivMod(unsigned int aNTerms, const F* a, unsigned int bNTerms,
                const F* b, F* remquo) {
  unsigned int i;
  for (i = 0; (i < aNTerms) && (i < bNTerms - 1); i++) {
    remquo[i] = a[i];
  }
  if (aNTerms < bNTerms) return;

  // Invert reverse of divisor
  unsigned int qNTerms = aNTerms - bNTerms + 1;
  F* tmp = new F[aNTerms];  // (temporary of max needed size)// qNTerms];
  F* bRevInverse = new F[qNTerms];
  for (i = 0; (i < qNTerms) && (i < bNTerms); i++) {
    tmp[i] = b[bNTerms - 1 - i];  // reverse b
  }
  for (; i < qNTerms; ++i) {
    tmp[i].template setTo<0>();
  }

  polyInvert<F>(qNTerms, tmp, bRevInverse);  // compute inverse of rev b

  // Calculate quotient
  for (i = 0; i < qNTerms; i++) {
    tmp[i] = a[aNTerms - 1 - i];
  }  // rev a

  polyProduct<F>(qNTerms, tmp, bRevInverse, tmp);

  for (i = 0; i < qNTerms; i++) {
    remquo[bNTerms - 1 + i] = tmp[qNTerms - 1 - i];
  }

  // delete[] tmp;
  delete[] bRevInverse;

  // Calculate remainder via r = a - b*q
  // F* rTemp = new F[aNTerms]; // rCoeffs <= lCoeffs
  // tmp <- b
  for (i = 0; i < bNTerms; ++i) {
    tmp[i] = b[i];
  }
  for (; i < aNTerms; ++i) {
    tmp[i].template setTo<0>();
  }

  // prod <- q
  F* prod = new F[aNTerms];  // qCoeffs == lCoeffs - rCoeffs+1
  for (i = 0; i < qNTerms; i++) {
    prod[i] = remquo[bNTerms - 1 + i];
  }
  for (; i < aNTerms; ++i) {
    prod[i].template setTo<0>();
  }

  polyProduct<F>(aNTerms, prod, tmp, prod);  // get b*q

  if (bNTerms > 1) {
    math::BulkOps<F>::subInPlace(remquo, prod, bNTerms - 1);
  }

  delete[] tmp;
  delete[] prod;
}

}  // namespace math::fft
