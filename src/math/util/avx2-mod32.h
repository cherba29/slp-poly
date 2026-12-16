#ifndef NTRP_MATH_UTIL_AVX2_MOD32_H
#define NTRP_MATH_UTIL_AVX2_MOD32_H

/**
 * @file avx2-mod32.h
 * @brief AVX2-vectorized 8-wide modular arithmetic, bulk array kernels,
 *        radix-2 DIT FFT butterflies, and Vandermonde QuadSolver kernels for
 *        31-bit (p < 2^31) and 30-bit (p < 2^30) odd primes.
 *
 * All kernels use GCC/Clang target("avx2") attributes with cached runtime
 * CPUID dispatch (__builtin_cpu_supports("avx2")), so they compile and execute
 * with real AVX2 instructions even when the translation unit is built without
 * -mavx2, while falling back safely on non-AVX2 CPUs.
 *
 * Core vector sequences (8 lanes per 256-bit YMM register):
 *  - Addition  (p < 2^31): vpaddd + vpsubd + vpminud  (3 instructions / 8 ops)
 *  - Subtract  (p < 2^31): vpsubd + vpaddd + vpminud  (3 instructions / 8 ops)
 *  - Montgomery REDC (odd p < 2^31, neg_m_inv = -p^{-1} mod 2^32):
 *      6x vpmuludq + 2x vpaddq + 3x vpsrlq + vpblendd + vpsubd + vpminud
 *      (14 instructions / 8 muls; 13 instructions when multiplier is broadcast).
 *  - Lazy 30-bit REDC (odd p < 2^30):
 *      keeps intermediates in [0, 2p) inside FFT butterflies, eliminating the
 *      per-butterfly vpsubd + vpminud canonicalization (12 instructions / 8 muls)
 *      with a single vectorized [0, 2p) -> [0, p) reduction pass at the end.
 */

#include "math/Base.h"

#include <boost/scoped_array.hpp>
#include <cstdint>
#include <vector>

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#define NTRP_HAS_AVX2_DISPATCH 1
#include <immintrin.h>
#if defined(__AVX2__)
#define NTRP_AVX2_FN __forceinline
#define NTRP_AVX2_ENTRY inline
#else
// When -mavx2 is not enabled globally, mark internal vector helpers
// always_inline+target("avx2") and top-level kernel entry points
// noinline+target("avx2") so GCC never rejects inlining across target mismatch.
#define NTRP_AVX2_FN __attribute__((target("avx2"), always_inline)) inline
#define NTRP_AVX2_ENTRY __attribute__((target("avx2"), noinline)) inline
#endif
#else
#define NTRP_HAS_AVX2_DISPATCH 0
#endif

namespace math::avx2 {

// Thresholds for 31-bit exact and 30-bit lazy AVX2 modular arithmetic.
static constexpr uint32_t kMax31BitMod = (static_cast<uint32_t>(1) << 31);
static constexpr uint32_t kMax30BitMod = (static_cast<uint32_t>(1) << 30);

// Returns true iff the host CPU supports AVX2 instructions (cached after first
// call, or compile-time true when compiled with -mavx2 / -march=native).
__forceinline bool avx2Supported() {
#if defined(__AVX2__)
  return true;
#elif NTRP_HAS_AVX2_DISPATCH
  static const bool supported = (__builtin_cpu_supports("avx2") != 0);
  return supported;
#else
  return false;
#endif
}

// Returns true if modulus m fits in 31 bits (a + b < 2^32 never overflows).
__forceinline bool isMod31(uint32_t m) { return m >= 2u && m < kMax31BitMod; }

// Returns true if odd modulus m fits in 31 bits (valid for AVX2 Montgomery).
__forceinline bool isOddMod31(uint32_t m) {
  return m >= 3u && ((m & 1u) != 0u) && m < kMax31BitMod;
}

// Returns true if odd modulus m fits in 30 bits (valid for lazy [0, 2p) FFT).
__forceinline bool isOddMod30(uint32_t m) {
  return m >= 3u && ((m & 1u) != 0u) && m < kMax30BitMod;
}

#if NTRP_HAS_AVX2_DISPATCH

namespace detail {

// Scalar helpers marked target("avx2") so AVX2 entry points can handle tails
// without triggering GCC target-mismatch errors on non-avx2 always_inline calls.
NTRP_AVX2_FN uint32_t addScalar31(uint32_t a, uint32_t b, uint32_t m) {
  const uint32_t s = a + b;
  return (s >= m) ? (s - m) : s;
}

NTRP_AVX2_FN uint32_t subScalar31(uint32_t a, uint32_t b, uint32_t m) {
  const uint32_t d = a - b;
  return (a < b) ? (d + m) : d;
}

NTRP_AVX2_FN uint32_t montMulScalar31(uint32_t a, uint32_t b, uint32_t m,
                                      uint32_t neg_m_inv) {
  const uint64_t t = static_cast<uint64_t>(a) * b;
  const uint32_t u = static_cast<uint32_t>(t) * neg_m_inv;
  const uint32_t r =
      static_cast<uint32_t>((t + static_cast<uint64_t>(u) * m) >> 32);
  return (r >= m) ? (r - m) : r;
}

// 8-wide modular addition for 0 <= a, b < m < 2^31 (3 instructions: vpaddd,
// vpsubd, vpminud). Also works for lazy [0, 2p) inputs when m == 2p < 2^31.
NTRP_AVX2_FN __m256i add8(__m256i a, __m256i b, __m256i vm) {
  const __m256i s = _mm256_add_epi32(a, b);
  const __m256i d = _mm256_sub_epi32(s, vm);
  return _mm256_min_epu32(s, d);
}

// 8-wide modular subtraction for 0 <= a, b < m < 2^31 (3 instructions: vpsubd,
// vpaddd, vpminud). Also works for lazy [0, 2p) inputs when m == 2p < 2^31.
NTRP_AVX2_FN __m256i sub8(__m256i a, __m256i b, __m256i vm) {
  const __m256i d = _mm256_sub_epi32(a, b);
  const __m256i dp = _mm256_add_epi32(d, vm);
  return _mm256_min_epu32(d, dp);
}

// 8-wide additive Montgomery REDC returning a result in [0, 2p) (unreduced):
//   - For 31-bit odd p < 2^31 and inputs a, b in [0, p):
//       T + u*p <= (p-1)^2 + (2^32-1)*p < 3*2^62 < 2^64, result < 1.5*p < 2p.
//   - For 30-bit odd p < 2^30 and lazy a in [0, 2p), canonical b in [0, p):
//       T + u*p < 2p^2 + 2^32*p < 3*2^61 < 2^64, result < 1.5*p < 2p.
// Uses vpmuludq on even lanes (0,2,4,6) and shifted odd lanes (1,3,5,7),
// repacking high 32-bit halves via vpsrlq + vpblendd.
NTRP_AVX2_FN __m256i montMul8Raw(__m256i a, __m256i b, __m256i vp,
                                 __m256i v_neg_minv) {
  // Even lanes (0, 2, 4, 6): vpmuludq reads low 32 bits of each 64-bit lane.
  const __m256i t_ev = _mm256_mul_epu32(a, b);
  const __m256i u_ev = _mm256_mul_epu32(t_ev, v_neg_minv);
  const __m256i um_ev = _mm256_mul_epu32(u_ev, vp);
  const __m256i s_ev = _mm256_add_epi64(t_ev, um_ev);

  // Odd lanes (1, 3, 5, 7): shift down by 32 into even positions for vpmuludq.
  const __m256i a_od = _mm256_srli_epi64(a, 32);
  const __m256i b_od = _mm256_srli_epi64(b, 32);
  const __m256i t_od = _mm256_mul_epu32(a_od, b_od);
  const __m256i u_od = _mm256_mul_epu32(t_od, v_neg_minv);
  const __m256i um_od = _mm256_mul_epu32(u_od, vp);
  const __m256i s_od = _mm256_add_epi64(t_od, um_od);

  // High 32 bits of s_ev move to even lanes; high 32 bits of s_od already sit
  // in odd lanes (1, 3, 5, 7), so a single vpblendd merges all 8 lanes.
  const __m256i s_ev_hi = _mm256_srli_epi64(s_ev, 32);
  return _mm256_blend_epi32(s_ev_hi, s_od, 0xAA);
}

// 8-wide canonical Montgomery product in [0, p) for odd p < 2^31.
NTRP_AVX2_FN __m256i montMul8(__m256i a, __m256i b, __m256i vp,
                              __m256i v_neg_minv) {
  const __m256i s = montMul8Raw(a, b, vp, v_neg_minv);
  return _mm256_min_epu32(s, _mm256_sub_epi32(s, vp));
}

// Specialized 8-wide canonical Montgomery multiply when v_b is a broadcast
// scalar across all 8 lanes (skips shifting v_b for the odd-lane multiply).
NTRP_AVX2_FN __m256i montMulScalar8(__m256i a, __m256i v_b, __m256i vp,
                                    __m256i v_neg_minv) {
  const __m256i t_ev = _mm256_mul_epu32(a, v_b);
  const __m256i u_ev = _mm256_mul_epu32(t_ev, v_neg_minv);
  const __m256i um_ev = _mm256_mul_epu32(u_ev, vp);
  const __m256i s_ev = _mm256_add_epi64(t_ev, um_ev);

  const __m256i a_od = _mm256_srli_epi64(a, 32);
  const __m256i t_od = _mm256_mul_epu32(a_od, v_b);
  const __m256i u_od = _mm256_mul_epu32(t_od, v_neg_minv);
  const __m256i um_od = _mm256_mul_epu32(u_od, vp);
  const __m256i s_od = _mm256_add_epi64(t_od, um_od);

  const __m256i s_ev_hi = _mm256_srli_epi64(s_ev, 32);
  const __m256i s = _mm256_blend_epi32(s_ev_hi, s_od, 0xAA);
  return _mm256_min_epu32(s, _mm256_sub_epi32(s, vp));
}

// Templated radix-2 DIT FFT butterfly engine for 31-bit (Lazy30 == false) and
// 30-bit lazy [0, 2p) (Lazy30 == true) primes. Requires logsize >= 4
// (size >= 16, so all stages process exact multiples of 16 or 8 elements).
template <bool Lazy30>
NTRP_AVX2_ENTRY void butterfliesImpl(unsigned int logsize,
                                     const uint32_t* __restrict__ rootsMont,
                                     uint32_t* __restrict__ data, uint32_t m,
                                     uint32_t m_inv, uint32_t oneMont) {
  const unsigned int size = 1u << logsize;
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_addm =
      _mm256_set1_epi32(static_cast<int>(Lazy30 ? (m << 1) : m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));

  // Stage l = 0 (spread = 1): 8 butterflies per 16 elements via in-lane
  // vshufps deinterleave -> add/sub -> vpunpckldq/vpunpckhdq reinterleave.
  for (unsigned int i = 0; i < size; i += 16) {
    const __m256i v0 =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
    const __m256i v1 =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i + 8));
    const __m256i ev = _mm256_castps_si256(_mm256_shuffle_ps(
        _mm256_castsi256_ps(v0), _mm256_castsi256_ps(v1), 0x88));
    const __m256i od = _mm256_castps_si256(_mm256_shuffle_ps(
        _mm256_castsi256_ps(v0), _mm256_castsi256_ps(v1), 0xDD));
    const __m256i sum = add8(ev, od, v_addm);
    const __m256i dif = sub8(ev, od, v_addm);
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i),
                        _mm256_unpacklo_epi32(sum, dif));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i + 8),
                        _mm256_unpackhi_epi32(sum, dif));
  }

  // Stage l = 1 (spread = 2): 8 butterflies per 16 elements via in-lane
  // vpunpcklqdq/vpunpckhqdq with twiddle pattern [1, w1, 1, w1, ...].
  {
    const int w0i = static_cast<int>(oneMont);
    const int w1i = static_cast<int>(rootsMont[1]);
    const __m256i v_tw1 =
        _mm256_setr_epi32(w0i, w1i, w0i, w1i, w0i, w1i, w0i, w1i);
    for (unsigned int i = 0; i < size; i += 16) {
      const __m256i v0 =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
      const __m256i v1 =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i + 8));
      const __m256i lo = _mm256_unpacklo_epi64(v0, v1);
      const __m256i hi = _mm256_unpackhi_epi64(v0, v1);
      const __m256i t = Lazy30 ? montMul8Raw(hi, v_tw1, vp, v_neg_minv)
                               : montMul8(hi, v_tw1, vp, v_neg_minv);
      const __m256i sum = add8(lo, t, v_addm);
      const __m256i dif = sub8(lo, t, v_addm);
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i),
                          _mm256_unpacklo_epi64(sum, dif));
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i + 8),
                          _mm256_unpackhi_epi64(sum, dif));
    }
  }

  // Stage l = 2 (spread = 4): 8 butterflies per 16 elements via 128-bit lane
  // permutes with twiddle pattern [1, w, w^2, w^3, 1, w, w^2, w^3].
  {
    const uint32_t w1 = rootsMont[2];
    const uint32_t w2 = montMulScalar31(w1, w1, m, neg_m_inv);
    const uint32_t w3 = montMulScalar31(w2, w1, m, neg_m_inv);
    const __m256i v_tw2 = _mm256_setr_epi32(
        static_cast<int>(oneMont), static_cast<int>(w1), static_cast<int>(w2),
        static_cast<int>(w3), static_cast<int>(oneMont), static_cast<int>(w1),
        static_cast<int>(w2), static_cast<int>(w3));
    for (unsigned int i = 0; i < size; i += 16) {
      const __m256i v0 =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
      const __m256i v1 =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i + 8));
      const __m256i lo = _mm256_permute2x128_si256(v0, v1, 0x20);
      const __m256i hi = _mm256_permute2x128_si256(v0, v1, 0x31);
      const __m256i t = Lazy30 ? montMul8Raw(hi, v_tw2, vp, v_neg_minv)
                               : montMul8(hi, v_tw2, vp, v_neg_minv);
      const __m256i sum = add8(lo, t, v_addm);
      const __m256i dif = sub8(lo, t, v_addm);
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i),
                          _mm256_permute2x128_si256(sum, dif, 0x20));
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i + 8),
                          _mm256_permute2x128_si256(sum, dif, 0x31));
    }
  }

  // Stages l >= 3 (spread >= 8, always a multiple of 8): contiguous unit-stride
  // 8-wide butterflies with zero shuffles and vectorized twiddle generation.
  const unsigned int maxSpread = size >> 1;
  constexpr unsigned int kStackTwCap = 512;
  uint32_t stackTw[kStackTwCap];
  uint32_t* __restrict__ tw = stackTw;
  if (maxSpread > kStackTwCap) {
    thread_local std::vector<uint32_t> tlsTw;
    if (tlsTw.size() < maxSpread) {
      tlsTw.resize(maxSpread);
    }
    tw = tlsTw.data();
  }

  for (unsigned int l = 3, spread = 8; l < logsize; ++l, spread <<= 1) {
    // Build canonical [0, p) Montgomery twiddle table tw[0..spread-1]:
    // first 8 entries scalar, remaining blocks of 8 scaled by wStep^8 in AVX2.
    const uint32_t wStep = rootsMont[l];
    tw[0] = oneMont;
    for (unsigned int j = 1; j < 8; ++j) {
      tw[j] = montMulScalar31(tw[j - 1], wStep, m, neg_m_inv);
    }
    if (spread > 8) {
      const uint32_t wStep8 = montMulScalar31(tw[7], wStep, m, neg_m_inv);
      const __m256i v_wStep8 = _mm256_set1_epi32(static_cast<int>(wStep8));
      __m256i cur = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(tw));
      for (unsigned int j = 8; j < spread; j += 8) {
        cur = montMulScalar8(cur, v_wStep8, vp, v_neg_minv);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(tw + j), cur);
      }
    }

    const unsigned int step = spread << 1;
    for (unsigned int base = 0; base < size; base += step) {
      uint32_t* __restrict__ lo = data + base;
      uint32_t* __restrict__ hi = lo + spread;
      for (unsigned int j = 0; j < spread; j += 8) {
        const __m256i vu =
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(lo + j));
        const __m256i vv =
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(hi + j));
        const __m256i vw =
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(tw + j));
        const __m256i vt = Lazy30 ? montMul8Raw(vv, vw, vp, v_neg_minv)
                                  : montMul8(vv, vw, vp, v_neg_minv);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(lo + j),
                            add8(vu, vt, v_addm));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(hi + j),
                            sub8(vu, vt, v_addm));
      }
    }
  }

  // Final canonicalization pass [0, 2p) -> [0, p) for 30-bit lazy butterflies.
  if constexpr (Lazy30) {
    for (unsigned int i = 0; i < size; i += 8) {
      const __m256i vx =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i),
                          _mm256_min_epu32(vx, _mm256_sub_epi32(vx, vp)));
    }
  }
}

}  // namespace detail

//==============================================================================
// Bulk 31-bit Array Kernels (vpaddd/vpsubd/vpminud + vpmuludq Montgomery)
//==============================================================================

// dest[i] = (src1[i] + src2[i]) mod m for disjoint buffers and m < 2^31.
NTRP_AVX2_ENTRY void addBulkAvx2(uint32_t* __restrict__ dest,
                                 const uint32_t* __restrict__ src1,
                                 const uint32_t* __restrict__ src2,
                                 unsigned int n, uint32_t m) {
  const __m256i vm = _mm256_set1_epi32(static_cast<int>(m));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1 + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src2 + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::add8(va, vb, vm));
  }
  for (; i < n; ++i) {
    dest[i] = detail::addScalar31(src1[i], src2[i], m);
  }
}

// dest[i] = (dest[i] + src[i]) mod m for disjoint buffers and m < 2^31.
NTRP_AVX2_ENTRY void addInPlaceAvx2(uint32_t* __restrict__ dest,
                                    const uint32_t* __restrict__ src,
                                    unsigned int n, uint32_t m) {
  const __m256i vm = _mm256_set1_epi32(static_cast<int>(m));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dest + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::add8(va, vb, vm));
  }
  for (; i < n; ++i) {
    dest[i] = detail::addScalar31(dest[i], src[i], m);
  }
}

// dest[i] = (src1[i] + sv) mod m for disjoint buffers and m < 2^31.
NTRP_AVX2_ENTRY void addScalarAvx2(uint32_t* __restrict__ dest,
                                   const uint32_t* __restrict__ src1,
                                   uint32_t sv, unsigned int n, uint32_t m) {
  const __m256i vm = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i vs = _mm256_set1_epi32(static_cast<int>(sv));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1 + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::add8(va, vs, vm));
  }
  for (; i < n; ++i) {
    dest[i] = detail::addScalar31(src1[i], sv, m);
  }
}

// dest[i] = (src1[i] - src2[i]) mod m for disjoint buffers and m < 2^31.
NTRP_AVX2_ENTRY void subBulkAvx2(uint32_t* __restrict__ dest,
                                 const uint32_t* __restrict__ src1,
                                 const uint32_t* __restrict__ src2,
                                 unsigned int n, uint32_t m) {
  const __m256i vm = _mm256_set1_epi32(static_cast<int>(m));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1 + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src2 + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::sub8(va, vb, vm));
  }
  for (; i < n; ++i) {
    dest[i] = detail::subScalar31(src1[i], src2[i], m);
  }
}

// dest[i] = (dest[i] - src[i]) mod m for disjoint buffers and m < 2^31.
NTRP_AVX2_ENTRY void subInPlaceAvx2(uint32_t* __restrict__ dest,
                                    const uint32_t* __restrict__ src,
                                    unsigned int n, uint32_t m) {
  const __m256i vm = _mm256_set1_epi32(static_cast<int>(m));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dest + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::sub8(va, vb, vm));
  }
  for (; i < n; ++i) {
    dest[i] = detail::subScalar31(dest[i], src[i], m);
  }
}

// dest[i] = (src1[i] - sv) mod m for disjoint buffers and m < 2^31.
NTRP_AVX2_ENTRY void subScalarAvx2(uint32_t* __restrict__ dest,
                                   const uint32_t* __restrict__ src1,
                                   uint32_t sv, unsigned int n, uint32_t m) {
  const __m256i vm = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i vs = _mm256_set1_epi32(static_cast<int>(sv));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1 + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::sub8(va, vs, vm));
  }
  for (; i < n; ++i) {
    dest[i] = detail::subScalar31(src1[i], sv, m);
  }
}

// dest[i] = (src1[i] * src2[i]) mod m for disjoint buffers and odd m < 2^31.
// Lifts src1[i] into Montgomery form via v_r2, then multiplies by standard
// src2[i] so the result lands directly in standard [0, m) form.
NTRP_AVX2_ENTRY void mulBulkAvx2(uint32_t* __restrict__ dest,
                                 const uint32_t* __restrict__ src1,
                                 const uint32_t* __restrict__ src2,
                                 unsigned int n, uint32_t m, uint32_t m_inv,
                                 uint32_t r2) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const __m256i v_r2 = _mm256_set1_epi32(static_cast<int>(r2));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1 + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src2 + i));
    const __m256i va_mont = detail::montMulScalar8(va, v_r2, vp, v_neg_minv);
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::montMul8(va_mont, vb, vp, v_neg_minv));
  }
  for (; i < n; ++i) {
    const uint32_t aMont = detail::montMulScalar31(src1[i], r2, m, neg_m_inv);
    dest[i] = detail::montMulScalar31(aMont, src2[i], m, neg_m_inv);
  }
}

// dest[i] = (dest[i] * src[i]) mod m for disjoint buffers and odd m < 2^31.
NTRP_AVX2_ENTRY void mulInPlaceAvx2(uint32_t* __restrict__ dest,
                                    const uint32_t* __restrict__ src,
                                    unsigned int n, uint32_t m, uint32_t m_inv,
                                    uint32_t r2) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const __m256i v_r2 = _mm256_set1_epi32(static_cast<int>(r2));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dest + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    const __m256i va_mont = detail::montMulScalar8(va, v_r2, vp, v_neg_minv);
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::montMul8(va_mont, vb, vp, v_neg_minv));
  }
  for (; i < n; ++i) {
    const uint32_t aMont = detail::montMulScalar31(dest[i], r2, m, neg_m_inv);
    dest[i] = detail::montMulScalar31(aMont, src[i], m, neg_m_inv);
  }
}

// dest[i] = (src1[i] * sMont * R^{-1}) mod m for pre-scaled sMont = s * R mod m.
NTRP_AVX2_ENTRY void mulScalarAvx2(uint32_t* __restrict__ dest,
                                   const uint32_t* __restrict__ src1,
                                   uint32_t sMont, unsigned int n, uint32_t m,
                                   uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const __m256i v_s = _mm256_set1_epi32(static_cast<int>(sMont));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src1 + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::montMulScalar8(va, v_s, vp, v_neg_minv));
  }
  for (; i < n; ++i) {
    dest[i] = detail::montMulScalar31(src1[i], sMont, m, neg_m_inv);
  }
}

// dest[i] = (dest[i] * sMont * R^{-1}) mod m in place for pre-scaled sMont.
NTRP_AVX2_ENTRY void mulScalarInPlaceAvx2(uint32_t* __restrict__ dest,
                                          uint32_t sMont, unsigned int n,
                                          uint32_t m, uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const __m256i v_s = _mm256_set1_epi32(static_cast<int>(sMont));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dest + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::montMulScalar8(va, v_s, vp, v_neg_minv));
  }
  for (; i < n; ++i) {
    dest[i] = detail::montMulScalar31(dest[i], sMont, m, neg_m_inv);
  }
}

// Raw pointwise Montgomery multiply: dest[i] = dest[i] * src[i] * R^{-1} mod m.
// Used directly by FFT polyProduct where the extra R^{-1} is folded into the
// inverse-FFT scale factor.
NTRP_AVX2_ENTRY void montMulInPlaceAvx2(uint32_t* __restrict__ dest,
                                        const uint32_t* __restrict__ src,
                                        unsigned int n, uint32_t m,
                                        uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  unsigned int i = 0;
  for (; i + 8 <= n; i += 8) {
    const __m256i va =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dest + i));
    const __m256i vb =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i),
                        detail::montMul8(va, vb, vp, v_neg_minv));
  }
  for (; i < n; ++i) {
    dest[i] = detail::montMulScalar31(dest[i], src[i], m, neg_m_inv);
  }
}

//==============================================================================
// AVX2 Radix-2 DIT FFT Butterfly Kernels (31-bit exact & 30-bit lazy [0, 2p))
//==============================================================================

// Dispatches to 30-bit lazy [0, 2p) butterflies when m < 2^30, or 31-bit exact
// [0, p) butterflies when 2^30 <= m < 2^31. Caller must ensure logsize >= 4
// and isOddMod31(m).
inline void butterfliesAvx2(unsigned int logsize,
                            const uint32_t* __restrict__ rootsMont,
                            uint32_t* __restrict__ data, uint32_t m,
                            uint32_t m_inv, uint32_t oneMont) {
  if (m < kMax30BitMod) {
    detail::butterfliesImpl<true>(logsize, rootsMont, data, m, m_inv, oneMont);
  } else {
    detail::butterfliesImpl<false>(logsize, rootsMont, data, m, m_inv, oneMont);
  }
}

// Builds canonical [0, m) Montgomery twiddle powers tw[0..spread-1] where
// tw[j] = (wStep^j) * R mod m, using 8-wide AVX2 vector scaling.
// Caller must ensure spread >= 8 is a multiple of 8 and isOddMod31(m).
NTRP_AVX2_ENTRY void buildTwiddlesAvx2(uint32_t* __restrict__ tw,
                                       unsigned int spread, uint32_t wStep,
                                       uint32_t oneMont, uint32_t m,
                                       uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  tw[0] = oneMont;
  for (unsigned int j = 1; j < 8; ++j) {
    tw[j] = detail::montMulScalar31(tw[j - 1], wStep, m, neg_m_inv);
  }
  if (spread > 8) {
    const uint32_t wStep8 = detail::montMulScalar31(tw[7], wStep, m, neg_m_inv);
    const __m256i v_wStep8 = _mm256_set1_epi32(static_cast<int>(wStep8));
    __m256i cur = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(tw));
    for (unsigned int j = 8; j < spread; j += 8) {
      cur = detail::montMulScalar8(cur, v_wStep8, vp, v_neg_minv);
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(tw + j), cur);
    }
  }
}

// Applies canonical [0, m) 8-wide radix-2 DIT butterflies to a contiguous slice
// [0, len) of (lo, hi) using precomputed Montgomery twiddles tw[0..len-1].
// Used by parallel top-stage FFT combine workers. Caller must ensure len is a
// multiple of 8 and isOddMod31(m).
NTRP_AVX2_ENTRY void butterflyStageRangeAvx2(uint32_t* __restrict__ lo,
                                             uint32_t* __restrict__ hi,
                                             const uint32_t* __restrict__ tw,
                                             unsigned int len, uint32_t m,
                                             uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  for (unsigned int j = 0; j < len; j += 8) {
    const __m256i vu =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(lo + j));
    const __m256i vv =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(hi + j));
    const __m256i vw =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(tw + j));
    const __m256i vt = detail::montMul8(vv, vw, vp, v_neg_minv);
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(lo + j),
                        detail::add8(vu, vt, vp));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(hi + j),
                        detail::sub8(vu, vt, vp));
  }
}

//==============================================================================
// AVX2 Vandermonde QuadSolver Kernels (31-bit / 30-bit primes)
//==============================================================================

// Vectorized polynomial multiplication step for QuadSolver constructor:
// updates monic polynomial (x^i + sum_{k=0}^{i-1} rp[k]*x^k) by multiplying
// by (x + negE), where coeffMont = negE * R mod m.
NTRP_AVX2_ENTRY void quadSetupStepAvx2(uint32_t* __restrict__ rp,
                                       unsigned int i, uint32_t negE,
                                       uint32_t coeffMont, uint32_t m,
                                       uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  if (i == 0) {
    rp[0] = negE;
    return;
  }
  // Leading non-monic term: coeff of x^i is negE + rp[i - 1].
  rp[i] = detail::addScalar31(negE, rp[i - 1], m);

  // Sweep downwards in 8-element chunks so rp[k..k+7] is never read again:
  //   new_rp[k] = old_rp[k] * coeff + old_rp[k - 1].
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const __m256i v_c = _mm256_set1_epi32(static_cast<int>(coeffMont));
  unsigned int k = i;
  while (k >= 9) {
    k -= 8;
    const __m256i v_cur =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(rp + k));
    const __m256i v_prev =
        _mm256_loadu_si256(reinterpret_cast<const __m256i*>(rp + k - 1));
    const __m256i v_prod = detail::montMulScalar8(v_cur, v_c, vp, v_neg_minv);
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(rp + k),
                        detail::add8(v_prod, v_prev, vp));
  }
  // Scalar tail for indices [1 .. k - 1] downward.
  for (unsigned int idx = k - 1; idx > 0; --idx) {
    const uint32_t prod =
        detail::montMulScalar31(rp[idx], coeffMont, m, neg_m_inv);
    rp[idx] = detail::addScalar31(prod, rp[idx - 1], m);
  }
  // Constant term: new_rp[0] = old_rp[0] * coeff.
  rp[0] = detail::montMulScalar31(rp[0], coeffMont, m, neg_m_inv);
}

// 8-wide Horner evaluation of coeffs[0..nCoeffs-1] at nPoints pre-scaled
// evaluation points entriesMont[0..nPoints-1] (in Montgomery form).
// Splitting nCoeffs and nPoints allows QuadSolver::evaluate to partition
// evaluation points across worker threads while sharing read-only coeffs[].
NTRP_AVX2_ENTRY void quadEvaluateAvx2(unsigned int nCoeffs,
                                      unsigned int nPoints,
                                      const uint32_t* __restrict__ coeffs,
                                      const uint32_t* __restrict__ entriesMont,
                                      uint32_t* __restrict__ res, uint32_t m,
                                      uint32_t m_inv) {
  if (nCoeffs == 0 || nPoints == 0) {
    return;
  }
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const uint32_t lastCoeff = coeffs[nCoeffs - 1];
  for (unsigned int j = 0; j < nPoints; ++j) {
    res[j] = lastCoeff;
  }

  // Process 8 evaluation points simultaneously per Horner step.
  for (unsigned int i = nCoeffs - 1; i > 0; --i) {
    const uint32_t c = coeffs[i - 1];
    const __m256i vc = _mm256_set1_epi32(static_cast<int>(c));
    unsigned int j = 0;
    for (; j + 8 <= nPoints; j += 8) {
      const __m256i vr =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(res + j));
      const __m256i ve =
          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(entriesMont + j));
      const __m256i vprod = detail::montMul8(vr, ve, vp, v_neg_minv);
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(res + j),
                          detail::add8(vprod, vc, vp));
    }
    for (; j < nPoints; ++j) {
      const uint32_t prod =
          detail::montMulScalar31(res[j], entriesMont[j], m, neg_m_inv);
      res[j] = detail::addScalar31(prod, c, m);
    }
  }
}

// Solves 8 transpose Vandermonde rows [rowStart .. rowStart + 7] in lockstep
// using AVX2 registers, outputting raw numerators into accOut[0..7] and
// denominators Q_i(e_i) into divOut[0..7].
NTRP_AVX2_ENTRY void quadSolveTranspose8RowsAvx2(
    unsigned int size, const uint32_t* __restrict__ entriesMont8,
    const uint32_t* __restrict__ rp, const uint32_t* __restrict__ valuesMont,
    uint32_t lastVal, uint32_t* __restrict__ accOut,
    uint32_t* __restrict__ divOut, uint32_t m, uint32_t m_inv) {
  const uint32_t neg_m_inv = static_cast<uint32_t>(0) - m_inv;
  const __m256i vp = _mm256_set1_epi32(static_cast<int>(m));
  const __m256i v_neg_minv = _mm256_set1_epi32(static_cast<int>(neg_m_inv));
  const __m256i v_eMont =
      _mm256_loadu_si256(reinterpret_cast<const __m256i*>(entriesMont8));

  __m256i v_coeff = _mm256_set1_epi32(1);
  __m256i v_div = _mm256_set1_epi32(1);
  __m256i v_acc = _mm256_set1_epi32(static_cast<int>(lastVal));

  // Shared broadcast of rp[j] and valuesMont[j-1] across all 8 rows.
  for (unsigned int j = size - 1; j > 0; --j) {
    const __m256i v_rp = _mm256_set1_epi32(static_cast<int>(rp[j]));
    const __m256i v_val = _mm256_set1_epi32(static_cast<int>(valuesMont[j - 1]));
    v_coeff = detail::add8(detail::montMul8(v_coeff, v_eMont, vp, v_neg_minv),
                           v_rp, vp);
    v_div = detail::add8(detail::montMul8(v_div, v_eMont, vp, v_neg_minv),
                         v_coeff, vp);
    const __m256i v_term =
        detail::montMulScalar8(v_coeff, v_val, vp, v_neg_minv);
    v_acc = detail::add8(v_acc, v_term, vp);
  }

  _mm256_storeu_si256(reinterpret_cast<__m256i*>(accOut), v_acc);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(divOut), v_div);
}

#endif  // NTRP_HAS_AVX2_DISPATCH

}  // namespace math::avx2

#endif  // NTRP_MATH_UTIL_AVX2_MOD32_H
