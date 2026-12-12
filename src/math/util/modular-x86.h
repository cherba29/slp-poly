#ifndef NTRP_MATH_MODULAR_X86_H
#define NTRP_MATH_MODULAR_X86_H

/**
 * @file: modular-x86.h modulo arithmetic.
 */

#include "math/Base.h"
#include "math/util/avx2-mod32.h"
#include "util/SmartAssert.h"

#include <algorithm>
#include <boost/scoped_array.hpp>
#include <cstdint>
#include <type_traits>

namespace math {

template <typename UIntType>
struct UIntTypeInfo;

template <>
struct UIntTypeInfo<uint32_t> {
  typedef int32_t signed_type;
  typedef int64_t signed_type2x;
  typedef uint32_t unsigned_type;
  typedef uint64_t unsigned_type2x;
};

template <>
struct UIntTypeInfo<uint64_t> {
  typedef int64_t signed_type;
  typedef uint64_t unsigned_type;
#ifdef __LP64__
  typedef int128_t signed_type2x;
  typedef uint128_t unsigned_type2x;
#endif
};

template <typename UIntType>
struct FastMod;

template <>
struct FastMod<uint32_t> {
  uint32_t m;
  uint64_t mu;

  constexpr FastMod() : m(0), mu(0) {}
  constexpr FastMod(uint32_t mod, uint64_t inv) : m(mod), mu(inv) {}

  static constexpr FastMod fromModulus(uint32_t mod) {
    return FastMod(mod, (mod >= 2u) ? ((~static_cast<uint64_t>(0)) / mod) : 0u);
  }

  __forceinline uint32_t mul(uint32_t a, uint32_t b) const {
    const uint64_t p = static_cast<uint64_t>(a) * b;
#ifdef __LP64__
    const uint64_t q =
        static_cast<uint64_t>((static_cast<uint128_t>(p) * mu) >> 64);
    const uint64_t r = p - q * m;
    const uint64_t r2 = r - m;
    return static_cast<uint32_t>((r >= m) ? r2 : r);
#else
    return static_cast<uint32_t>(p % m);
#endif
  }
};

#ifdef __LP64__
template <>
struct FastMod<uint64_t> {
  uint64_t d;          // Normalized modulus: m << shift (MSB == 1)
  uint64_t v;          // Reciprocal: floor((2^128 - 1) / d) - 2^64
  unsigned int shift;  // clz(m), in [0, 62]

  constexpr FastMod() : d(0), v(0), shift(0) {}
  constexpr FastMod(uint64_t normD, uint64_t recip, unsigned int sh)
      : d(normD), v(recip), shift(sh) {}

  static constexpr FastMod fromModulus(uint64_t mod) {
    if (mod < 2u) {
      return FastMod();
    }
    const unsigned int sh = static_cast<unsigned int>(__builtin_clzll(mod));
    const uint64_t normD = mod << sh;
    const uint128_t num =
        (~static_cast<uint128_t>(0)) - (static_cast<uint128_t>(normD) << 64);
    const uint64_t recip = static_cast<uint64_t>(num / normD);
    return FastMod(normD, recip, sh);
  }

  /**
   * @brief Branchless Möller-Granlund (2011) Algorithm 4 remainder of
   *        (u1 * 2^64 + u0) mod d, given u1 < d and 2^63 <= d < 2^64.
   */
  static __forceinline uint64_t reduceNormalized(uint64_t u1, uint64_t u0,
                                                 uint64_t normD,
                                                 uint64_t recip) {
    const uint128_t u = (static_cast<uint128_t>(u1) << 64) | u0;
    const uint128_t q = static_cast<uint128_t>(u1) * recip + u;
    const uint64_t q1 = static_cast<uint64_t>(q >> 64) + 1;
    const uint64_t q0 = static_cast<uint64_t>(q);
    uint64_t r = u0 - q1 * normD;
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
    uint64_t tmp;
    __asm__("leaq (%[r], %[d]), %[tmp]\n\t"
            "cmpq %[q0], %[r]\n\t"
            "cmovaq %[tmp], %[r]\n\t"
            "movq %[r], %[tmp]\n\t"
            "subq %[d], %[tmp]\n\t"
            "cmovaeq %[tmp], %[r]"
            : [r] "+&r"(r), [tmp] "=&r"(tmp)
            : [d] "r"(normD), [q0] "r"(q0)
            : "cc");
#else
    if (r > q0) r += normD;
    if (r >= normD) r -= normD;
#endif
    return r;
  }

  __forceinline uint64_t mul(uint64_t a, uint64_t b) const {
    const unsigned int s = shift & 63u;
    const uint128_t prod = (static_cast<uint128_t>(a) * b) << s;
    const uint64_t u1 = static_cast<uint64_t>(prod >> 64);
    const uint64_t u0 = static_cast<uint64_t>(prod);
    return reduceNormalized(u1, u0, d, v) >> s;
  }
};
#endif  // __LP64__

/**
 * @brief Branchless modular addition for normalized inputs 0 <= l, r < m.
 */
__forceinline uint32_t addNorm(uint32_t l, uint32_t r, uint32_t m) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
  uint32_t res = l;
  uint32_t tmp;
  __asm__("leal (%[r], %[b]), %[tmp]\n\t"
          "subl %[m], %[r]\n\t"
          "addl %[b], %[r]\n\t"
          "cmovncl %[tmp], %[r]"
          : [r] "+&r"(res), [tmp] "=&r"(tmp)
          : [b] "r"(r), [m] "r"(m)
          : "cc");
  return res;
#else
  const uint64_t s = static_cast<uint64_t>(l) + r;
  const uint64_t d = s - m;
  return static_cast<uint32_t>((s >= m) ? d : s);
#endif
}

__forceinline uint64_t addNorm(uint64_t l, uint64_t r, uint64_t m) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
  uint64_t res = l;
  uint64_t tmp;
  __asm__("leaq (%[r], %[b]), %[tmp]\n\t"
          "subq %[m], %[r]\n\t"
          "addq %[b], %[r]\n\t"
          "cmovncq %[tmp], %[r]"
          : [r] "+&r"(res), [tmp] "=&r"(tmp)
          : [b] "r"(r), [m] "r"(m)
          : "cc");
  return res;
#else
  const uint64_t s = (l - m) + r;
  return (s < r) ? s : (s + m);
#endif
}

/**
 * @brief Branchless modular subtraction for normalized inputs 0 <= l, r < m.
 */
__forceinline uint32_t subNorm(uint32_t l, uint32_t r, uint32_t m) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
  uint32_t res = l;
  uint32_t tmp;
  __asm__("subl %[b], %[r]\n\t"
          "leal (%[r], %[m]), %[tmp]\n\t"
          "cmovcl %[tmp], %[r]"
          : [r] "+&r"(res), [tmp] "=&r"(tmp)
          : [b] "r"(r), [m] "r"(m)
          : "cc");
  return res;
#else
  const uint32_t d = l - r;
  return (l < r) ? (d + m) : d;
#endif
}

__forceinline uint64_t subNorm(uint64_t l, uint64_t r, uint64_t m) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
  uint64_t res = l;
  uint64_t tmp;
  __asm__("subq %[b], %[r]\n\t"
          "leaq (%[r], %[m]), %[tmp]\n\t"
          "cmovcq %[tmp], %[r]"
          : [r] "+&r"(res), [tmp] "=&r"(tmp)
          : [b] "r"(r), [m] "r"(m)
          : "cc");
  return res;
#else
  const uint64_t d = l - r;
  return (l < r) ? (d + m) : d;
#endif
}

#ifdef __LP64__
/**
 * @brief Specialized multiplication-free arithmetic for the 64-bit Goldilocks
 *        prime p = 2^64 - 2^32 + 1 = 0xFFFFFFFF00000001 (Fourier order 32).
 *
 * Exploits the identities:
 *   eps  = 2^32 - 1 = 0xFFFFFFFF
 *   p    = 2^64 - eps
 *   2^64 == eps (mod p)
 *   2^96 == -1  (mod p)
 *
 * Any 128-bit integer x = lo + 2^64 * hi_lo + 2^96 * hi_hi reduces modulo p as:
 *   x == (lo - hi_hi) + hi_lo * eps (mod p)
 * where hi_lo * eps = (hi_lo << 32) - hi_lo uses zero hardware multiplications
 * and zero divisions, with fully branchless borrow/carry/canonicalization.
 */
struct GoldilocksMod {
  static constexpr uint64_t P = UINT64_C(0xFFFFFFFF00000001);
  static constexpr uint64_t EPSILON = UINT64_C(0x00000000FFFFFFFF);
  static constexpr uint64_t POS = (P - 1) >> 1;

  // Multiplication-free, branchless reduction of any 128-bit unsigned integer
  // (hi * 2^64 + lo) into canonical [0, P).
  // Binds lo/hi directly to rax/rdx (matching mulq output) and reuses rdx once
  // hi_hi is consumed, using only 4 registers total to avoid spills in hot loops.
  static __forceinline uint64_t reduce128(uint64_t lo, uint64_t hi) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
    const uint64_t eps = EPSILON;
    uint64_t r = lo;
    uint64_t h = hi;
    uint64_t tmp;
    __asm__(
        // Split hi (rdx) into 32-bit halves: tmp = hi_lo (bits 64..95),
        // h = hi_hi (bits 96..127).
        "movl %k[h], %k[tmp]\n\t"
        "shrq $32, %[h]\n\t"
        // Step 1: r = lo - hi_hi - (lo < hi_hi ? EPSILON : 0).
        // Because hi_hi <= EPSILON, borrow implies lo - hi_hi >= 2^64 - EPSILON = P,
        // so subtracting EPSILON never underflows 64 bits.
        "subq %[h], %[r]\n\t"
        "sbbq %[h], %[h]\n\t"
        "andq %[eps], %[h]\n\t"
        "subq %[h], %[r]\n\t"
        // Step 2: h = hi_lo * (2^32 - 1) = (hi_lo << 32) - hi_lo (0 muls).
        // Bounded by (2^32 - 1)^2 = P - EPSILON < P (no overflow).
        "movq %[tmp], %[h]\n\t"
        "shlq $32, %[h]\n\t"
        "subq %[tmp], %[h]\n\t"
        // Step 3: r = r + h + (carry ? EPSILON : 0).
        // When carry == 1, wrapped r <= 2^64 - 2^33 so r + EPSILON <= P - 2.
        "addq %[h], %[r]\n\t"
        "leaq (%[r], %[eps]), %[tmp]\n\t"
        "cmovcq %[tmp], %[r]\n\t"
        // Step 4: Canonicalize [0, 2^64) -> [0, P).
        // r >= P iff r + EPSILON overflows 2^64, yielding r + EPSILON == r - P.
        "movq %[r], %[tmp]\n\t"
        "addq %[eps], %[tmp]\n\t"
        "cmovcq %[tmp], %[r]"
        : [r] "+&a"(r), [h] "+&d"(h), [tmp] "=&r"(tmp)
        : [eps] "r"(eps)
        : "cc");
    return r;
#else
    const uint64_t hi_lo = static_cast<uint32_t>(hi);
    const uint64_t hi_hi = hi >> 32;
    uint64_t t1 = lo - hi_hi;
    if (lo < hi_hi) {
      t1 -= EPSILON;
    }
    const uint64_t t2 = (hi_lo << 32) - hi_lo;
    uint64_t res = t1 + t2;
    if (res < t1) {
      res += EPSILON;
    }
    if (res >= P) {
      res -= P;
    }
    return res;
#endif
  }

  static __forceinline uint64_t reduce128(uint128_t x) {
    return reduce128(static_cast<uint64_t>(x), static_cast<uint64_t>(x >> 64));
  }

  // Computes (a * b) mod P with 1 hardware 64x64->128 multiply + 0 extra muls.
  static __forceinline uint64_t mul(uint64_t a, uint64_t b) {
    return reduce128(static_cast<uint128_t>(a) * b);
  }

  // Computes (a * a) mod P.
  static __forceinline uint64_t sqr(uint64_t a) { return mul(a, a); }

  // Branchless (a + b) mod P for normalized 0 <= a, b < P.
  static __forceinline uint64_t add(uint64_t a, uint64_t b) {
    return addNorm(a, b, P);
  }

  // Branchless (a - b) mod P for normalized 0 <= a, b < P.
  static __forceinline uint64_t sub(uint64_t a, uint64_t b) {
    return subNorm(a, b, P);
  }

  // Branchless, division-free multiplicative inverse a^(P - 2) mod P for a != 0.
  // Uses a 64-square, 9-multiply addition chain for
  // P - 2 = 0xFFFFFFFEFFFFFFFF = (2^31 - 1) * 2^33 + (2^32 - 1).
  static __forceinline uint64_t inv(uint64_t a) {
    auto sqrN = [](uint64_t x, unsigned int n) __attribute__((always_inline)) {
      for (unsigned int i = 0; i < n; ++i) {
        x = mul(x, x);
      }
      return x;
    };
    const uint64_t x2 = mul(mul(a, a), a);         // a^(2^2 - 1)
    const uint64_t x3 = mul(mul(x2, x2), a);       // a^(2^3 - 1)
    const uint64_t x6 = mul(sqrN(x3, 3), x3);      // a^(2^6 - 1)
    const uint64_t x12 = mul(sqrN(x6, 6), x6);     // a^(2^12 - 1)
    const uint64_t x24 = mul(sqrN(x12, 12), x12);  // a^(2^24 - 1)
    const uint64_t x30 = mul(sqrN(x24, 6), x6);    // a^(2^30 - 1)
    const uint64_t x31 = mul(mul(x30, x30), a);    // a^(2^31 - 1)
    const uint64_t x32 = mul(mul(x31, x31), a);    // a^(2^32 - 1)
    const uint64_t hi = sqrN(x31, 33);             // a^((2^31 - 1) * 2^33)
    return mul(hi, x32);                           // a^(P - 2)
  }

  // O(1) inverse of 2^logsize mod P for any 0 <= logsize <= 32.
  // Because 2^32 | (P - 1), q = (P - 1) >> logsize is exact and
  // 2^logsize * (P - q) = (2^logsize - 1) * P + 1 == 1 (mod P).
  static constexpr uint64_t invPow2(unsigned int logsize) {
    return (logsize == 0u) ? UINT64_C(1) : (P - ((P - 1) >> logsize));
  }
};
#endif  // __LP64__

template <typename UIntType, UIntType MOD>
__forceinline UIntType mulConst(UIntType a, UIntType b) {
#ifdef __LP64__
  if constexpr (sizeof(UIntType) == 8 && MOD == GoldilocksMod::P) {
    return GoldilocksMod::mul(a, b);
  }
#endif
  constexpr FastMod<UIntType> fm = FastMod<UIntType>::fromModulus(MOD);
#ifdef __LP64__
  if constexpr (sizeof(UIntType) == 8) {
    uint128_t prod = static_cast<uint128_t>(a) * b;
    if constexpr (fm.shift != 0u) {
      prod <<= fm.shift;
    }
    const uint64_t u1 = static_cast<uint64_t>(prod >> 64);
    const uint64_t u0 = static_cast<uint64_t>(prod);
    const uint64_t r = FastMod<uint64_t>::reduceNormalized(u1, u0, fm.d, fm.v);
    if constexpr (fm.shift != 0u) {
      return r >> fm.shift;
    }
    return r;
  } else {
    return fm.mul(a, b);
  }
#else
  return fm.mul(a, b);
#endif
}

template <typename UIntType>
struct ModOp {
  /**
   * @brief Assuming l < m and r < m
   */
  static __forceinline UIntType add(UIntType l, UIntType r, UIntType m) {
    return addNorm(l, r, m);
  }

  /**
   * @brief Branchless subtraction assuming normalized 0 <= l < m and 0 <= r < m
   */
  static __forceinline UIntType sub_norm(UIntType l, UIntType r, UIntType m) {
    return subNorm(l, r, m);
  }

  /**
   * @brief Subtraction supporting unreduced inputs (l or r may exceed m)
   */
  static __forceinline UIntType sub(UIntType l, UIntType r, UIntType m) {
    if (l >= r) {
      return l - r;
    }
    UIntType diff = (r - l);
    if (diff <= m) return m - diff;
    return m - (diff % m);
  }

  /**
   * @brief Unsigned Extended Euclidean inverse modulo m (0 < a < m, gcd(a,m)=1)
   *        Avoids signed overflow UB when m > 2^(W-1).
   */
  static __forceinline UIntType inv_unsigned(UIntType a, UIntType m) {
    UIntType c = m;
    UIntType d = a;
    UIntType c2 = 0;
    UIntType d2 = 1;
    bool odd = false;
    while (d) {
      const UIntType q = c / d;
      const UIntType r = c % d;
      const UIntType r2 = c2 + q * d2;  // Always in [0, m]
      c = d;
      c2 = d2;
      d = r;
      d2 = r2;
      odd = !odd;
    }
    return odd ? c2 : (m - c2);
  }

  static __forceinline bool eq(UIntType l, UIntType r, UIntType m) {
    return (l % m == r % m);
  }

  /**
   * @brief Compute l*r mod m
   */
  static __forceinline UIntType mul(UIntType l, UIntType r, UIntType m) {
    return (static_cast<typename UIntTypeInfo<UIntType>::unsigned_type2x>(l) *
            r) %
           m;
  }

  static __forceinline UIntType mul_add(UIntType l, UIntType r, UIntType a,
                                        UIntType m) {
    typename UIntTypeInfo<UIntType>::unsigned_type2x q = l;
    q *= r;
    q += a;
    return q % m;
  }

  /**
   * @brief Compute ( (l-r)*a ) % m
   */
  static __forceinline UIntType sub_mul(UIntType l, UIntType r, UIntType a,
                                        UIntType m) {
    typename UIntTypeInfo<UIntType>::unsigned_type2x q = sub(l, r, m);
    q *= a;
    return q % m;
  }

  /**
   * @brief Inverse modulo a prime
   * Extended Euclidean GCD algorithm to find inverse of a in Z/mZ
   */
  static __forceinline UIntType inv(UIntType a, UIntType m) {
    ASSERT1(a != 0)(a)(m).msg("Can't invert a mod m");

    UIntType ui = 0;
    UIntType ur = m;
    UIntType vi = 1;
    UIntType vr = a;
    UIntType ti;
    UIntType tr;
    UIntType q;
    while (vr) {
      q = ModOp::mul(ur / vr, vi, m);
      if ((ti = ui) >= q)
        ti -= q;
      else
        ti += m - q;
      tr = ur % vr;
      ui = vi;
      ur = vr;
      vi = ti;
      vr = tr;
    }

    ASSERT0(ur == 1)(a)(m).msg("No inverse exists for a mod m");

    return ui;
  }

  /**
   * @brief Find left^right mod m
   */
  static __forceinline UIntType pow(UIntType left, UIntType right, UIntType m) {
    UIntType base = left;
    UIntType n = right;
    UIntType result = 1;
    while (1) {
      if (n & 1) {
        result = ModOp::mul(result, base, m);
      }
      n >>= 1;
      if (n == 0) {
        return result;
      }
      base = ModOp::mul(base, base, m);
    }
    return result;
  }
  /**
   * Compute a^(2^p)
   */
  static __forceinline UIntType pow2p(UIntType a, long p, UIntType m) {
    while (p--) {
      a = ModOp::mul(a, a, m);
    }
    return a;
  }

  /**
   * @brief Square root modulo a prime
   * Shanks-Tonelli algorithm to find square root of a mod m
   */
  static __forceinline UIntType sqrt2(UIntType a, UIntType mod) {
    // Euler's criterion: root exists iff a^((mod-1)/2) % mod == 1
    const UIntType POS = (mod - 1) >> 1;
    if (ModOp::pow(a, POS, mod) != 1) return 0;

    // Find n > 0, q odd, such that 2^n * q + 1 == mod
    UIntType q = mod - 1;
    unsigned int n = 0;
    while ((q & 1) == 0) {
      ++n;
      q >>= 1;
    }

    // Find u such that u^((mod-1)/2) % mod != 1
    // about half satisfy such a condition
    UIntType u = 2;
    while (ModOp::pow(u, POS, mod) == 1) ++u;

    // Initialize g, x, b, r
    UIntType g = ModOp::pow(u, q, mod);            // g = u^q
    UIntType t = ModOp::pow(a, (q - 1) / 2, mod);  // t == val^(q-1)/2
    UIntType x = ModOp::mul(t, a, mod);            // x == a^(q+1)/2
    UIntType b = ModOp::mul(t, x, mod);            // b == a^q;
    int r = n, m;

    while (b != 1) {
      // Find m such that b^2^m % mod == 1
      t = b;
      for (m = 0; t != 1; ++m) {
        t = ModOp::mul(t, t, mod);  // t *= t
      }
      t = g;
      for (--r; r > m; --r) {
        t = ModOp::mul(t, t, mod);  // t *= t
      }
      // r == m, t == g^2^(r-m-1)
      x = ModOp::mul(x, t, mod);  // x *= t
      g = ModOp::mul(t, t, mod);  // g = t^2
      b = ModOp::mul(b, g, mod);  // b *= g
    }
    if (x > POS) x = mod - x;  // return positive value
    return x;
  }

  /**
   * @brief Square root modulo a prime
   * Shanks-Tonelli algorithm to find square root of a mod m
   * @param a - an element to compute square root of
   * @param m - prime number
   * @return x such that x^2=a mod m or 0 if no square root exists
   */

  static __forceinline UIntType sqrt(UIntType a, UIntType mod) {
    // Euler's criterion: root exists iff a^((mod-1)/2) % mod == 1
    const UIntType POS = (mod - 1) >> 1;
    if (ModOp::pow(a, POS, mod) != 1) return 0;

    // Find e > 0, q odd, such that 2^e * q + 1 == mod
    UIntType q = mod - 1;
    unsigned int e = 0;
    while ((q & 1) == 0) {
      ++e;
      q >>= 1;
    }

    // Find generator z
    // Find n such that n^((mod-1)/2) % mod != 1
    // about half satisfy such a condition
    UIntType n = 2;
    while (ModOp::pow(n, POS, mod) == 1) ++n;
    UIntType z = ModOp::pow(n, q, mod);

    UIntType y = z;
    unsigned int r = e;
    unsigned int m;
    UIntType x = ModOp::pow(a, (q - 1) / 2, mod);
    UIntType b = ModOp::mul(a, x, mod);
    b = ModOp::mul(b, x, mod);  // b = a^(q-1)
    x = ModOp::mul(a, x, mod);  // x = a^(q+1)/2
    while (b != 1) {
      UIntType t = b;
      for (m = 0; (m <= r) && (t != 1); ++m) {
        t = ModOp::mul(t, t, mod);  // t *= t
      }
      ASSERT1(m < r)
      (m)(r)(b)(t)(e)(q)(n)(y)(a)(mod).msg(
          "this condition should not occur if there exist a root for a");
      t = ModOp::pow2p(y, r - m - 1, mod);
      y = ModOp::mul(t, t, mod);
      r = m;
      x = ModOp::mul(x, t, mod);
      b = ModOp::mul(b, y, mod);
    }
    if (x > POS) x = mod - x;  // return positive value
    return x;
  }
};  // struct ModOp

//============================================================================
template <typename UIntType>
class MultiMod {
  UIntType* mods_;
  UIntType* radneg_;
  UIntType* mixmuls_;
  size_t n_;
  void setPrimes(const UIntType* mods, size_t n) {
    std::copy(mods, mods + n, mods_);

    // Sort _primes in increasing order
    std::sort(mods_, mods_ + n);

    // Check if there are not duplicates
    const UIntType* prm;
    ASSERT1((prm = std::adjacent_find(mods_, mods_ + n)) == mods_ + n)
    (prm - mods_)(n).warn("Duplicate primes were passed in");

    mixedMults(mixmuls_, mods_, n_);
    radneg_[0] = mods_[0];
    for (UIntType i = 1; i < n_; ++i) {
      radneg_[i] = mods_[i] - 1;
      // ModOp<UIntType>::mul(
      // ModOp<UIntType>::sub(mods_[i], mods_[i-1], mods_[i]),
      // mixmuls_[i],mods_[i]
      //);
    }
  }

 public:
  MultiMod() : mods_(NULL), radneg_(NULL), mixmuls_(NULL), n_(0) {}
  MultiMod(const UIntType* mods, size_t n)
      : mods_(new UIntType[3 * n]),
        radneg_(mods_ + 2 * n),
        mixmuls_(mods_ + n),
        n_(n) {
    setPrimes(mods, n);
  }

  void init(const UIntType* mods, size_t n) {
    mods_ = new UIntType[3 * n];
    mixmuls_ = mods_ + n;
    n_ = n;
    radneg_ = mods_ + 2 * n;
    setPrimes(mods, n);
  }
  void reset() {
    delete[] mods_;
    mods_ = NULL;
    mixmuls_ = NULL;
    n_ = 0;
  }
  UIntType operator[](int i) const { return mods_[i]; }
  size_t getSize() const { return n_; }

  /**
   * @brief Compute mixed radix representations of crts value using Garners
   * algorithm. Complexity of this algorithm is O(n^2) where n is number of
   * moduli. if crts_i = X mod m_i, then X = rads_0 +
   * rads_1*m_0+rads_2*m_0*m_1+...+rads_n*m_0...m_{n-1} This algorithm uses
   * precomputed mixedmultipliers see setPrimes().
   *
   * @param rads - (output) mixed radix represention of length n (constructor
   * param)
   * @param crts - (input) number in modulo represention of length n
   */
  void crtToMixedRadix(UIntType* rads, const UIntType* crts) const {
    rads[0] = crts[0];
    for (int k = 1; k < static_cast<int>(n_); ++k) {
      UIntType tmp = rads[k - 1];
      for (int j = k - 2; j >= 0; --j) {
        // temp = (temp*mods[j] + rads[j]) % mods[k]
        tmp = ModOp<UIntType>::mul_add(tmp, mods_[j], rads[j], mods_[k]);
      }
      // rads[k] = ( (crts[k] - tmp) * mixmuls_[k] ) % mods[k]
      rads[k] = ModOp<UIntType>::sub_mul(crts[k], tmp, mixmuls_[k], mods_[k]);
    }
  }

  /**
   * @brief Given a number in mixed radix representation divide it by
   * unsigned integer and return corresponding remainder. Note that
   * resulting rads might will be in strict mixed radix representation
   * in the sence that rads[i] < mods_[i].
   * @param rads - (input/output) mixed radix representation
   * @param div - divider
   * @return - remainder
   */
  UIntType divModRadix(UIntType* rads, bool* isZero, UIntType div) const {
    typename UIntTypeInfo<UIntType>::unsigned_type2x quo = 0;
    *isZero = true;
    for (unsigned int i = n_ - 1; i > 0; i--) {
      quo += rads[i];
      rads[i] = static_cast<UIntType>(quo / div);
      *isZero = (*isZero && (rads[i] == 0));
      quo %= div;
      quo *= mods_[i - 1];
    }
    quo += rads[0];
    rads[0] = static_cast<UIntType>(quo / div);
    return quo % div;
  }

  void mixedRadixNegate(UIntType* orads, const UIntType* irads) {
    for (unsigned int i = 0; i < n_; ++i) {
      orads[i] = ModOp<UIntType>::sub(radneg_[i], irads[i], mods_[i]);
    }
  }
  bool mixedRadixIsNegative(const UIntType* rads) {
    for (int i = n_ - 1; i >= 0; --i) {
      UIntType half = mods_[i] >> 1;
      if (rads[i] > half) return true;
      if (rads[i] < half) return false;
    }
    return false;  // Exact middle is positive
  }

  int mixedRadixToString(char* buf, int max_buf_size, const UIntType* rads,
                         unsigned int base) {
    unsigned int highRad = n_;
    // TODO: fix base parameter.
    const UIntType radix = 10;
    typename UIntTypeInfo<UIntType>::unsigned_type2x quo;

    boost::scoped_array<UIntType> nrads(new UIntType[highRad]);
    bool negated = mixedRadixIsNegative(rads);
    if (negated) {
      mixedRadixNegate(nrads.get(), rads);
    } else {
      std::copy(rads, rads + highRad, nrads.get());
    }
    int pos = 0;
    max_buf_size -= 2;
    while (highRad > 0 && pos < max_buf_size) {
      quo = 0;
      for (unsigned int i = highRad - 1; i > 0; i--) {
        quo += nrads[i];
        nrads[i] = static_cast<UIntType>(quo / radix);
        quo %= radix;
        quo *= mods_[i - 1];
      }
      quo += nrads[0];
      nrads[0] = static_cast<UIntType>(quo / radix);

      buf[pos++] = '0' + quo % radix;
      while ((highRad > 0) && (nrads[highRad - 1] == 0)) highRad--;
    }

    if (pos >= max_buf_size) {  // there was not enough space
      buf[0] = 0;
      return 0;
    }

    // Do not negate 0
    if (negated) {
      buf[pos++] = '-';
    }
    buf[pos] = '\0';
    std::reverse(buf, buf + pos);

    return pos;
  }
  /**
   * @brief Garner's algorithm to compute multipliers for mixed radix
   * conversion. When converting a number in modulo form to mixed radix
   * representation (prod_i=0^{k-1} m_i)^{-1} mod m_k need to be computed. They
   * need to be computed only once, hence are provided here as separate
   * function.
   * @param mixmuls - (output) mixed multiplier for 0,...,n-1
   * @param mods - (input) array of relatively co-prime integers of size n
   * @param n - (input) size of the mixmuls and mods arrays
   * @see crtToMixedRadix
   */
  static void mixedMults(UIntType* mixmuls, const UIntType* mods, size_t n) {
    mixmuls[0] = 1;
    for (size_t k = 1; k < n; ++k) {
      UIntType prod = mods[0] % mods[k];
      for (size_t i = 1; i < k; ++i) {
        prod = ModOp<UIntType>::mul(prod, mods[i], mods[k]);
      }
      mixmuls[k] = ModOp<UIntType>::inv(prod, mods[k]);
    }
    /*

        UIntType prod = 1;
        for (size_t i = 1; i < n; ++i) {
          for (size_t j = i; j > 0; --j) {
            prod = ModOp<UIntType>::mul(
              prod,
              ModOp<UIntType>::inv(mods[j-1], mods[i]),
              mods[i]);
          }
          mixmuls[i-1] = prod;
        }
    */
  }

  ~MultiMod() {
    delete[] mods_;  // deletes both, mods and mixmuls
  }
};

/**
 * @brief Montgomery multiplication context for odd moduli 3 <= m < 2^W.
 *
 * Uses the subtraction-based REDC variant with positive inverse
 * m_inv = +m^{-1} mod 2^W:
 *   T = a * b = T_hi * 2^W + T_lo
 *   u = (T_lo * m_inv) mod 2^W
 *   um_hi = (u * m) >> W
 *   result = subNorm(T_hi, um_hi, m)
 *
 * Because 0 <= T_hi < m and 0 <= um_hi < m, this is exact and branchless for
 * EVERY odd modulus up to 2^W - 1 (no m < 2^{W-1} restriction, no carry-out).
 */
template <typename UIntType>
struct MontMod;

template <>
struct MontMod<uint32_t> {
  uint32_t m;      // Odd modulus (0 marks an invalid/unsupported modulus)
  uint32_t m_inv;  // Positive modular inverse: +m^{-1} mod 2^32
  uint32_t r2;     // R^2 mod m = 2^64 mod m, used by toMont(x) = montMul(x, r2)
  uint32_t one;    // Montgomery representation of 1: R mod m = 2^32 mod m

  constexpr MontMod() : m(0), m_inv(0), r2(0), one(0) {}
  constexpr MontMod(uint32_t mod, uint32_t inv, uint32_t r2v, uint32_t onev)
      : m(mod), m_inv(inv), r2(r2v), one(onev) {}

  // Returns true iff this context was initialized with a valid odd modulus >= 3.
  constexpr bool isValid() const { return m != 0; }

  // Precomputes Montgomery constants for an odd 32-bit modulus (constexpr for
  // compile-time primes in Field_uint). Returns an invalid context for even m.
  static constexpr MontMod fromModulus(uint32_t mod) {
    if (mod < 3u || (mod & 1u) == 0u) {
      return MontMod();
    }
    // Newton-Raphson / Hensel lifting: doubles accurate bits per iteration
    // (1 -> 2 -> 4 -> 8 -> 16 -> 32 bits) to find inv with mod * inv == 1 (mod 2^32).
    uint32_t inv = 1u;
    for (int i = 0; i < 5; ++i) {
      inv *= static_cast<uint32_t>(2u) - mod * inv;
    }
    const uint32_t onev =
        static_cast<uint32_t>((static_cast<uint64_t>(1) << 32) % mod);
    const uint32_t r2v =
        static_cast<uint32_t>((static_cast<uint64_t>(onev) * onev) % mod);
    return MontMod(mod, inv, r2v, onev);
  }

  // Returns 2^{-1} mod m = (m + 1) / 2 without overflow (valid for any odd m).
  static constexpr uint32_t inv2(uint32_t mod) { return (mod >> 1) + 1u; }

  // Computes Montgomery product a * b * 2^{-32} mod m in [0, m).
  // Takes mod and inv by value so hot loops can keep them hoisted in registers.
  static __forceinline uint32_t mul(uint32_t a, uint32_t b, uint32_t mod,
                                    uint32_t inv) {
    const uint64_t prod = static_cast<uint64_t>(a) * b;  // Full 64-bit product T
    const uint32_t t_lo = static_cast<uint32_t>(prod);   // Low 32 bits of T
    const uint32_t t_hi = static_cast<uint32_t>(prod >> 32);  // High 32 bits (< m)
    // Choose u so (u * mod) has the exact same low 32 bits as T.
    const uint32_t u = t_lo * inv;
    // High 32 bits of u * mod (< m); low 32 bits cancel t_lo exactly.
    const uint32_t um_hi =
        static_cast<uint32_t>((static_cast<uint64_t>(u) * mod) >> 32);
    // (T - u * mod) / 2^32 == t_hi - um_hi; branchless wrap into [0, m).
    return subNorm(t_hi, um_hi, mod);
  }

  // Convenience overload using this instance's modulus and inverse.
  __forceinline uint32_t mul(uint32_t a, uint32_t b) const {
    return mul(a, b, m, m_inv);
  }

  // Converts standard residue x in [0, m) into Montgomery form (x * 2^32 mod m).
  __forceinline uint32_t toMont(uint32_t x) const {
    return mul(x, r2, m, m_inv);
  }

  // Converts Montgomery residue x = (v * 2^32 mod m) back to standard form v.
  // Equivalent to mul(x, 1, mod, inv), where t_hi == 0 and t_lo == x.
  static __forceinline uint32_t fromMont(uint32_t x, uint32_t mod,
                                         uint32_t inv) {
    const uint32_t u = x * inv;
    const uint32_t um_hi =
        static_cast<uint32_t>((static_cast<uint64_t>(u) * mod) >> 32);
    return subNorm(static_cast<uint32_t>(0), um_hi, mod);
  }

  // Convenience overload using this instance's modulus and inverse.
  __forceinline uint32_t fromMont(uint32_t x) const {
    return fromMont(x, m, m_inv);
  }
};

#ifdef __LP64__
template <>
struct MontMod<uint64_t> {
  uint64_t m;      // Odd modulus (0 marks an invalid/unsupported modulus)
  uint64_t m_inv;  // Positive modular inverse: +m^{-1} mod 2^64
  uint64_t r2;     // R^2 mod m = 2^128 mod m, used by toMont(x) = montMul(x, r2)
  uint64_t one;    // Montgomery representation of 1: R mod m = 2^64 mod m

  constexpr MontMod() : m(0), m_inv(0), r2(0), one(0) {}
  constexpr MontMod(uint64_t mod, uint64_t inv, uint64_t r2v, uint64_t onev)
      : m(mod), m_inv(inv), r2(r2v), one(onev) {}

  // Returns true iff this context was initialized with a valid odd modulus >= 3.
  constexpr bool isValid() const { return m != 0; }

  // Precomputes Montgomery constants for an odd 64-bit modulus (constexpr for
  // compile-time primes in Field_uint). Returns an invalid context for even m.
  static constexpr MontMod fromModulus(uint64_t mod) {
    if (mod < 3u || (mod & 1u) == 0u) {
      return MontMod();
    }
    // 6 Newton-Raphson iterations lift mod * inv == 1 from 1 bit to 64 bits.
    uint64_t inv = 1u;
    for (int i = 0; i < 6; ++i) {
      inv *= static_cast<uint64_t>(2u) - mod * inv;
    }
    // Compute 2^64 mod m without 128-bit division: 2^64 - m == -m (mod 2^64).
    const uint64_t onev = (static_cast<uint64_t>(0) - mod) % mod;
    const uint64_t r2v =
        static_cast<uint64_t>((static_cast<uint128_t>(onev) * onev) % mod);
    return MontMod(mod, inv, r2v, onev);
  }

  // Returns 2^{-1} mod m = (m + 1) / 2 without overflow (valid for any odd m).
  static constexpr uint64_t inv2(uint64_t mod) { return (mod >> 1) + 1u; }

  // Computes Montgomery product a * b * 2^{-64} mod m in [0, m) using 6 x86-64
  // instructions (mulq, imulq, mulq, subq, leaq, cmovcq) and zero branches.
  static __forceinline uint64_t mul(uint64_t a, uint64_t b, uint64_t mod,
                                    uint64_t inv) {
    const uint128_t prod = static_cast<uint128_t>(a) * b;  // Full 128-bit T
    const uint64_t t_lo = static_cast<uint64_t>(prod);     // Low 64 bits of T
    const uint64_t t_hi = static_cast<uint64_t>(prod >> 64);  // High 64 bits (< m)
    // Choose u so (u * mod) matches t_lo in the low 64 bits.
    const uint64_t u = t_lo * inv;
    // High 64 bits of u * mod (< m); low 64 bits cancel t_lo exactly.
    const uint64_t um_hi =
        static_cast<uint64_t>((static_cast<uint128_t>(u) * mod) >> 64);
    // (T - u * mod) / 2^64 == t_hi - um_hi; branchless wrap into [0, m).
    return subNorm(t_hi, um_hi, mod);
  }

  // Convenience overload using this instance's modulus and inverse.
  __forceinline uint64_t mul(uint64_t a, uint64_t b) const {
    return mul(a, b, m, m_inv);
  }

  // Converts standard residue x in [0, m) into Montgomery form (x * 2^64 mod m).
  __forceinline uint64_t toMont(uint64_t x) const {
    return mul(x, r2, m, m_inv);
  }

  // Converts Montgomery residue x = (v * 2^64 mod m) back to standard form v.
  // Equivalent to mul(x, 1, mod, inv), where t_hi == 0 and t_lo == x.
  static __forceinline uint64_t fromMont(uint64_t x, uint64_t mod,
                                         uint64_t inv) {
    const uint64_t u = x * inv;
    const uint64_t um_hi =
        static_cast<uint64_t>((static_cast<uint128_t>(u) * mod) >> 64);
    return subNorm(static_cast<uint64_t>(0), um_hi, mod);
  }

  // Convenience overload using this instance's modulus and inverse.
  __forceinline uint64_t fromMont(uint64_t x) const {
    return fromMont(x, m, m_inv);
  }
};
#endif  // __LP64__

/**
 * @brief Shoup's precomputed modular multiplication for a fixed multiplier w
 *        modulo m (0 <= w < m < 2^W). Exact and branchless for all m < 2^W.
 */
template <typename UIntType>
struct ShoupMul;

template <>
struct ShoupMul<uint32_t> {
  uint32_t w;      // Fixed scalar multiplier in [0, m)
  uint32_t w_pre;  // Precomputed scaled reciprocal: floor(w * 2^32 / m)
  uint32_t m;      // Modulus

  constexpr ShoupMul() : w(0), w_pre(0), m(0) {}
  constexpr ShoupMul(uint32_t wv, uint32_t wp, uint32_t mod)
      : w(wv), w_pre(wp), m(mod) {}

  // Precomputes Shoup's reciprocal floor((scalar * 2^32) / mod) once for reuse.
  static __forceinline ShoupMul fromScalar(uint32_t scalar, uint32_t mod) {
    const uint32_t wp =
        static_cast<uint32_t>((static_cast<uint64_t>(scalar) << 32) / mod);
    return ShoupMul(scalar, wp, mod);
  }

  // Computes (x * w) mod m using Shoup's quotient estimate q in {true_q - 1, true_q}.
  // Computing r in 64-bit avoids overflow even when m > 2^31 (where r < 2m < 2^33).
  __forceinline uint32_t mul(uint32_t x) const {
    const uint32_t q =
        static_cast<uint32_t>((static_cast<uint64_t>(x) * w_pre) >> 32);
    const uint64_t r =
        static_cast<uint64_t>(x) * w - static_cast<uint64_t>(q) * m;
    return static_cast<uint32_t>((r >= m) ? (r - m) : r);
  }
};

#ifdef __LP64__
template <>
struct ShoupMul<uint64_t> {
  uint64_t w;      // Fixed scalar multiplier in [0, m)
  uint64_t w_pre;  // Precomputed scaled reciprocal: floor(w * 2^64 / m)
  uint64_t m;      // Modulus

  constexpr ShoupMul() : w(0), w_pre(0), m(0) {}
  constexpr ShoupMul(uint64_t wv, uint64_t wp, uint64_t mod)
      : w(wv), w_pre(wp), m(mod) {}

  // Precomputes floor((scalar * 2^64) / mod) via a single hardware divq on
  // x86-64 (safe because scalar < mod guarantees quotient < 2^64).
  static __forceinline ShoupMul fromScalar(uint64_t scalar, uint64_t mod) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
    uint64_t q, rem;
    // Divide (rdx:rax) = (scalar * 2^64 + 0) by mod; quotient returned in rax.
    __asm__("divq %[m]"
            : "=a"(q), "=d"(rem)
            : "a"(static_cast<uint64_t>(0)), "d"(scalar), [m] "r"(mod));
    return ShoupMul(scalar, q, mod);
#else
    const uint64_t wp =
        static_cast<uint64_t>((static_cast<uint128_t>(scalar) << 64) / mod);
    return ShoupMul(scalar, wp, mod);
#endif
  }

  // Computes (x * w) mod m for any 64-bit modulus m < 2^64.
  // Because m may exceed 2^63, t = x*w - q*m lies in [0, 2m) and can reach
  // [2^64, 2m), so we keep the 128-bit difference and test t >= m via borrow.
  __forceinline uint64_t mul(uint64_t x) const {
    const uint64_t q =
        static_cast<uint64_t>((static_cast<uint128_t>(x) * w_pre) >> 64);
    const uint128_t t = static_cast<uint128_t>(x) * w -
                        static_cast<uint128_t>(q) * m;  // Exact in [0, 2m)
    const uint64_t t_lo = static_cast<uint64_t>(t);
    const uint64_t t_hi = static_cast<uint64_t>(t >> 64);  // 0 or 1
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
    uint64_t diff = t_lo;
    uint64_t hi = t_hi;
    uint64_t res = t_lo;
    // 128-bit subtract (hi:diff) -= m; CF == 0 iff t >= m, selecting diff = t - m.
    __asm__("subq %[m], %[diff]\n\t"
            "sbbq $0, %[hi]\n\t"
            "cmovncq %[diff], %[res]"
            : [diff] "+&r"(diff), [hi] "+&r"(hi), [res] "+&r"(res)
            : [m] "r"(m)
            : "cc");
    return res;
#else
    return (t >= m) ? static_cast<uint64_t>(t - m) : t_lo;
#endif
  }
};
#endif  // __LP64__

/**
 * @brief Trait detecting single-prime field types that expose raw values and
 *        a Montgomery / FastMod context for hoisted bulk & FFT/Vandermonde
 *        kernels (Field<uint32_t>, Field<uint64_t>, Field_uint<U, MOD>).
 */
template <typename F, typename = void>
struct has_mont_kernel : std::false_type {};

template <typename F>
struct has_mont_kernel<F, std::void_t<decltype(F::kHasMontKernel)>>
    : std::integral_constant<bool, F::kHasMontKernel> {};

/**
 * @brief Trait detecting the specialized 64-bit Goldilocks field
 *        (p = 2^64 - 2^32 + 1) whose multiplication-free reduction outperforms
 *        generic 3-multiply Montgomery REDC in BulkOps, FFT, and Vandermonde.
 */
template <typename F, typename = void>
struct is_goldilocks_field : std::false_type {};

template <typename F>
struct is_goldilocks_field<F, std::void_t<decltype(F::kIsGoldilocks)>>
    : std::integral_constant<bool, F::kIsGoldilocks> {};

namespace detail {

// Returns true iff [a, a + n) and [b, b + n) do not overlap in memory,
// allowing safe dispatch into __restrict__-qualified kernels without UB.
template <typename T>
__forceinline bool rangesDisjoint(const T* a, const T* b, unsigned int n) {
  const std::uintptr_t pa = reinterpret_cast<std::uintptr_t>(a);
  const std::uintptr_t pb = reinterpret_cast<std::uintptr_t>(b);
  const std::uintptr_t bytes = static_cast<std::uintptr_t>(n) * sizeof(T);
  return (pa + bytes <= pb) || (pb + bytes <= pa);
}

// __restrict__ kernel: dest[i] = src1[i] + src2[i] (mod m) with hoisted m.
// Dispatches to 8-wide AVX2 vpaddd/vpsubd/vpminud for 31-bit 32-bit primes.
template <typename F>
__forceinline void addBulkRestrict(F* __restrict__ dest,
                                   const F* __restrict__ src1,
                                   const F* __restrict__ src2, unsigned int n) {
  using U = typename F::ubase_type;
  const U m = F::getModulus();  // Hoist modulus into a register outside the loop
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (n >= 8 && avx2::isMod31(m) && avx2::avx2Supported()) {
      avx2::addBulkAvx2(reinterpret_cast<uint32_t*>(dest),
                        reinterpret_cast<const uint32_t*>(src1),
                        reinterpret_cast<const uint32_t*>(src2), n, m);
      return;
    }
  }
#endif
  for (unsigned int i = 0; i < n; ++i) {
    dest[i].setRawVal(addNorm(src1[i].rawVal(), src2[i].rawVal(), m));
  }
}

// __restrict__ kernel: dest[i] += src[i] (mod m) for disjoint dest and src.
template <typename F>
__forceinline void addInPlaceRestrict(F* __restrict__ dest,
                                      const F* __restrict__ src,
                                      unsigned int n) {
  using U = typename F::ubase_type;
  const U m = F::getModulus();
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (n >= 8 && avx2::isMod31(m) && avx2::avx2Supported()) {
      avx2::addInPlaceAvx2(reinterpret_cast<uint32_t*>(dest),
                           reinterpret_cast<const uint32_t*>(src), n, m);
      return;
    }
  }
#endif
  for (unsigned int i = 0; i < n; ++i) {
    dest[i].setRawVal(addNorm(dest[i].rawVal(), src[i].rawVal(), m));
  }
}

// __restrict__ kernel: dest[i] = src1[i] + sv (mod m) for disjoint dest/src1.
template <typename F>
__forceinline void addScalarRestrict(F* __restrict__ dest,
                                     const F* __restrict__ src1,
                                     typename F::ubase_type sv,
                                     unsigned int n) {
  using U = typename F::ubase_type;
  const U m = F::getModulus();
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (n >= 8 && avx2::isMod31(m) && avx2::avx2Supported()) {
      avx2::addScalarAvx2(reinterpret_cast<uint32_t*>(dest),
                          reinterpret_cast<const uint32_t*>(src1), sv, n, m);
      return;
    }
  }
#endif
  for (unsigned int i = 0; i < n; ++i) {
    dest[i].setRawVal(addNorm(src1[i].rawVal(), sv, m));
  }
}

// __restrict__ kernel: dest[i] = src1[i] - src2[i] (mod m) with hoisted m.
// Dispatches to 8-wide AVX2 vpsubd/vpaddd/vpminud for 31-bit 32-bit primes.
template <typename F>
__forceinline void subBulkRestrict(F* __restrict__ dest,
                                   const F* __restrict__ src1,
                                   const F* __restrict__ src2, unsigned int n) {
  using U = typename F::ubase_type;
  const U m = F::getModulus();
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (n >= 8 && avx2::isMod31(m) && avx2::avx2Supported()) {
      avx2::subBulkAvx2(reinterpret_cast<uint32_t*>(dest),
                        reinterpret_cast<const uint32_t*>(src1),
                        reinterpret_cast<const uint32_t*>(src2), n, m);
      return;
    }
  }
#endif
  for (unsigned int i = 0; i < n; ++i) {
    dest[i].setRawVal(subNorm(src1[i].rawVal(), src2[i].rawVal(), m));
  }
}

// __restrict__ kernel: dest[i] -= src[i] (mod m) for disjoint dest and src.
template <typename F>
__forceinline void subInPlaceRestrict(F* __restrict__ dest,
                                      const F* __restrict__ src,
                                      unsigned int n) {
  using U = typename F::ubase_type;
  const U m = F::getModulus();
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (n >= 8 && avx2::isMod31(m) && avx2::avx2Supported()) {
      avx2::subInPlaceAvx2(reinterpret_cast<uint32_t*>(dest),
                           reinterpret_cast<const uint32_t*>(src), n, m);
      return;
    }
  }
#endif
  for (unsigned int i = 0; i < n; ++i) {
    dest[i].setRawVal(subNorm(dest[i].rawVal(), src[i].rawVal(), m));
  }
}

// __restrict__ kernel: dest[i] = src1[i] - sv (mod m) for disjoint dest/src1.
template <typename F>
__forceinline void subScalarRestrict(F* __restrict__ dest,
                                     const F* __restrict__ src1,
                                     typename F::ubase_type sv,
                                     unsigned int n) {
  using U = typename F::ubase_type;
  const U m = F::getModulus();
#if NTRP_HAS_AVX2_DISPATCH
  if constexpr (std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t)) {
    if (n >= 8 && avx2::isMod31(m) && avx2::avx2Supported()) {
      avx2::subScalarAvx2(reinterpret_cast<uint32_t*>(dest),
                          reinterpret_cast<const uint32_t*>(src1), sv, n, m);
      return;
    }
  }
#endif
  for (unsigned int i = 0; i < n; ++i) {
    dest[i].setRawVal(subNorm(src1[i].rawVal(), sv, m));
  }
}

// __restrict__ kernel: dest[i] = src1[i] * src2[i] (mod m).
// Uses Goldilocks 1-multiply reduction, 8-wide AVX2 vpmuludq Montgomery for
// odd 31-bit primes, or hoisted scalar FastMod otherwise.
template <typename F>
__forceinline void mulBulkRestrict(F* __restrict__ dest,
                                   const F* __restrict__ src1,
                                   const F* __restrict__ src2, unsigned int n) {
#ifdef __LP64__
  if constexpr (is_goldilocks_field<F>::value) {
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(GoldilocksMod::mul(src1[i].rawVal(), src2[i].rawVal()));
    }
    return;
  } else
#endif
  {
#if NTRP_HAS_AVX2_DISPATCH
    using U = typename F::ubase_type;
    if constexpr (std::is_same_v<U, uint32_t> &&
                  sizeof(F) == sizeof(uint32_t)) {
      const auto mont = F::getMontMod();
      if (n >= 8 && avx2::isOddMod31(mont.m) && avx2::avx2Supported()) {
        avx2::mulBulkAvx2(reinterpret_cast<uint32_t*>(dest),
                          reinterpret_cast<const uint32_t*>(src1),
                          reinterpret_cast<const uint32_t*>(src2), n, mont.m,
                          mont.m_inv, mont.r2);
        return;
      }
    }
#endif
    const auto fm = F::getFastMod();  // Hoist Barrett/M-G constants into registers
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(fm.mul(src1[i].rawVal(), src2[i].rawVal()));
    }
  }
}

// __restrict__ kernel: dest[i] *= src[i] (mod m) for disjoint dest and src.
template <typename F>
__forceinline void mulInPlaceRestrict(F* __restrict__ dest,
                                      const F* __restrict__ src,
                                      unsigned int n) {
#ifdef __LP64__
  if constexpr (is_goldilocks_field<F>::value) {
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(GoldilocksMod::mul(dest[i].rawVal(), src[i].rawVal()));
    }
    return;
  } else
#endif
  {
#if NTRP_HAS_AVX2_DISPATCH
    using U = typename F::ubase_type;
    if constexpr (std::is_same_v<U, uint32_t> &&
                  sizeof(F) == sizeof(uint32_t)) {
      const auto mont = F::getMontMod();
      if (n >= 8 && avx2::isOddMod31(mont.m) && avx2::avx2Supported()) {
        avx2::mulInPlaceAvx2(reinterpret_cast<uint32_t*>(dest),
                             reinterpret_cast<const uint32_t*>(src), n, mont.m,
                             mont.m_inv, mont.r2);
        return;
      }
    }
#endif
    const auto fm = F::getFastMod();
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(fm.mul(dest[i].rawVal(), src[i].rawVal()));
    }
  }
}

// __restrict__ kernel: dest[i] = src1[i] * sv (mod m).
// Uses Goldilocks 1-multiply reduction, 8-wide AVX2 vpmuludq Montgomery for
// odd 31-bit primes, or hoisted scalar Montgomery REDC otherwise.
template <typename F>
__forceinline void mulScalarRestrict(F* __restrict__ dest,
                                     const F* __restrict__ src1,
                                     typename F::ubase_type sv,
                                     unsigned int n) {
#ifdef __LP64__
  if constexpr (is_goldilocks_field<F>::value) {
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(GoldilocksMod::mul(src1[i].rawVal(), sv));
    }
    return;
  } else
#endif
  {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U sMont = mont.toMont(sv);  // Pre-scale scalar by R once
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (n >= 8 && avx2::isOddMod31(m) && avx2::avx2Supported()) {
          avx2::mulScalarAvx2(reinterpret_cast<uint32_t*>(dest),
                              reinterpret_cast<const uint32_t*>(src1), sMont, n,
                              m, m_inv);
          return;
        }
      }
#endif
      for (unsigned int i = 0; i < n; ++i) {
        // (src1[i] * (sv * R)) * R^{-1} == src1[i] * sv (mod m)
        dest[i].setRawVal(MontMod<U>::mul(src1[i].rawVal(), sMont, m, m_inv));
      }
      return;
    }
    const auto fm = F::getFastMod();
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(fm.mul(src1[i].rawVal(), sv));
    }
  }
}

// __restrict__ kernel: dest[i] *= sv (mod m) in place.
template <typename F>
__forceinline void mulScalarInPlaceRestrict(F* __restrict__ dest,
                                            typename F::ubase_type sv,
                                            unsigned int n) {
#ifdef __LP64__
  if constexpr (is_goldilocks_field<F>::value) {
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(GoldilocksMod::mul(dest[i].rawVal(), sv));
    }
    return;
  } else
#endif
  {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U sMont = mont.toMont(sv);
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (n >= 8 && avx2::isOddMod31(m) && avx2::avx2Supported()) {
          avx2::mulScalarInPlaceAvx2(reinterpret_cast<uint32_t*>(dest), sMont,
                                     n, m, m_inv);
          return;
        }
      }
#endif
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(MontMod<U>::mul(dest[i].rawVal(), sMont, m, m_inv));
      }
      return;
    }
    const auto fm = F::getFastMod();
    for (unsigned int i = 0; i < n; ++i) {
      dest[i].setRawVal(fm.mul(dest[i].rawVal(), sv));
    }
  }
}

}  // namespace detail

/**
 * @brief Hoisted, __restrict__-annotated bulk array kernels for field types.
 *
 * Dispatches to:
 *  - Specialized 1-multiply Goldilocks kernels for GoldilocksField.
 *  - 8-wide AVX2 vpaddd/vpsubd/vpminud + vpmuludq Montgomery kernels for
 *    31-bit/30-bit 32-bit primes (Field<uint32_t>, Field_uint<uint32_t, MOD>).
 *  - Hoisted __restrict__ scalar FastMod/Montgomery kernels for full-width
 *    32-bit and 64-bit single-prime fields.
 *  - Standard field operators for composite fields (Field_uint2x, CRT, CRT2).
 */
template <typename F>
struct BulkOps {
  static constexpr bool kUseFastRawKernel =
      has_mont_kernel<F>::value || is_goldilocks_field<F>::value;

  // Elementwise addition: dest[i] = src1[i] + src2[i] for i in [0, n).
  static __forceinline void add(F* dest, const F* src1, const F* src2,
                                unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      if (detail::rangesDisjoint(dest, src1, n) &&
          detail::rangesDisjoint(dest, src2, n)) {
        detail::addBulkRestrict(dest, src1, src2, n);
        return;
      }
      const auto m = F::getModulus();
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(addNorm(src1[i].rawVal(), src2[i].rawVal(), m));
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] = src1[i] + src2[i];
    }
  }

  // Vector + scalar addition: dest[i] = src1[i] + scalar for i in [0, n).
  static __forceinline void addScalar(F* dest, const F* src1, const F& scalar,
                                      unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      const auto sv = scalar.rawVal();
      if (detail::rangesDisjoint(dest, src1, n)) {
        detail::addScalarRestrict(dest, src1, sv, n);
        return;
      }
      const auto m = F::getModulus();
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(addNorm(src1[i].rawVal(), sv, m));
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] = src1[i] + scalar;
    }
  }

  // In-place vector addition: dest[i] += src[i] for i in [0, n).
  static __forceinline void addInPlace(F* dest, const F* src, unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      if (detail::rangesDisjoint(dest, src, n)) {
        detail::addInPlaceRestrict(dest, src, n);
        return;
      }
      const auto m = F::getModulus();
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(addNorm(dest[i].rawVal(), src[i].rawVal(), m));
      }
    } else {
      // Copy element first when dest == src because Field_uint2x::operator+=
      // mutates *this before reading right and fails on self-aliasing.
      if (dest == src) {
        for (unsigned int i = 0; i < n; ++i) {
          const F tmp = src[i];
          dest[i] += tmp;
        }
      } else {
        for (unsigned int i = 0; i < n; ++i) dest[i] += src[i];
      }
    }
  }

  // Elementwise subtraction: dest[i] = src1[i] - src2[i] for i in [0, n).
  static __forceinline void sub(F* dest, const F* src1, const F* src2,
                                unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      if (detail::rangesDisjoint(dest, src1, n) &&
          detail::rangesDisjoint(dest, src2, n)) {
        detail::subBulkRestrict(dest, src1, src2, n);
        return;
      }
      const auto m = F::getModulus();
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(subNorm(src1[i].rawVal(), src2[i].rawVal(), m));
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] = src1[i] - src2[i];
    }
  }

  // Vector - scalar subtraction: dest[i] = src1[i] - scalar for i in [0, n).
  static __forceinline void subScalar(F* dest, const F* src1, const F& scalar,
                                      unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      const auto sv = scalar.rawVal();
      if (detail::rangesDisjoint(dest, src1, n)) {
        detail::subScalarRestrict(dest, src1, sv, n);
        return;
      }
      const auto m = F::getModulus();
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(subNorm(src1[i].rawVal(), sv, m));
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] = src1[i] - scalar;
    }
  }

  // In-place vector subtraction: dest[i] -= src[i] for i in [0, n).
  static __forceinline void subInPlace(F* dest, const F* src, unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      if (detail::rangesDisjoint(dest, src, n)) {
        detail::subInPlaceRestrict(dest, src, n);
        return;
      }
      const auto m = F::getModulus();
      for (unsigned int i = 0; i < n; ++i) {
        dest[i].setRawVal(subNorm(dest[i].rawVal(), src[i].rawVal(), m));
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] -= src[i];
    }
  }

  // Elementwise multiplication: dest[i] = src1[i] * src2[i] for i in [0, n).
  static __forceinline void mul(F* dest, const F* src1, const F* src2,
                                unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      if (detail::rangesDisjoint(dest, src1, n) &&
          detail::rangesDisjoint(dest, src2, n)) {
        detail::mulBulkRestrict(dest, src1, src2, n);
        return;
      }
#ifdef __LP64__
      if constexpr (is_goldilocks_field<F>::value) {
        for (unsigned int i = 0; i < n; ++i) {
          dest[i].setRawVal(
              GoldilocksMod::mul(src1[i].rawVal(), src2[i].rawVal()));
        }
        return;
      } else
#endif
      {
        const auto fm = F::getFastMod();
        for (unsigned int i = 0; i < n; ++i) {
          dest[i].setRawVal(fm.mul(src1[i].rawVal(), src2[i].rawVal()));
        }
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] = src1[i] * src2[i];
    }
  }

  // Vector * scalar multiplication: dest[i] = src1[i] * scalar for i in [0, n).
  static __forceinline void mulScalar(F* dest, const F* src1, const F& scalar,
                                      unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      const auto sv = scalar.rawVal();
      if (detail::rangesDisjoint(dest, src1, n)) {
        detail::mulScalarRestrict(dest, src1, sv, n);
        return;
      }
#ifdef __LP64__
      if constexpr (is_goldilocks_field<F>::value) {
        for (unsigned int i = 0; i < n; ++i) {
          dest[i].setRawVal(GoldilocksMod::mul(src1[i].rawVal(), sv));
        }
        return;
      } else
#endif
      {
        const auto mont = F::getMontMod();
        if (mont.isValid()) {
          using U = typename F::ubase_type;
          const U m = mont.m;
          const U m_inv = mont.m_inv;
          const U sMont = mont.toMont(sv);
          for (unsigned int i = 0; i < n; ++i) {
            dest[i].setRawVal(
                MontMod<U>::mul(src1[i].rawVal(), sMont, m, m_inv));
          }
          return;
        }
        const auto fm = F::getFastMod();
        for (unsigned int i = 0; i < n; ++i) {
          dest[i].setRawVal(fm.mul(src1[i].rawVal(), sv));
        }
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] = src1[i] * scalar;
    }
  }

  // In-place vector multiplication: dest[i] *= src[i] for i in [0, n).
  static __forceinline void mulInPlace(F* dest, const F* src, unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      if (detail::rangesDisjoint(dest, src, n)) {
        detail::mulInPlaceRestrict(dest, src, n);
        return;
      }
#ifdef __LP64__
      if constexpr (is_goldilocks_field<F>::value) {
        for (unsigned int i = 0; i < n; ++i) {
          dest[i].setRawVal(
              GoldilocksMod::mul(dest[i].rawVal(), src[i].rawVal()));
        }
        return;
      } else
#endif
      {
        const auto fm = F::getFastMod();
        for (unsigned int i = 0; i < n; ++i) {
          dest[i].setRawVal(fm.mul(dest[i].rawVal(), src[i].rawVal()));
        }
      }
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] *= src[i];
    }
  }

  // In-place vector scaling: dest[i] *= scalar for i in [0, n).
  static __forceinline void mulScalarInPlace(F* dest, const F& scalar,
                                             unsigned int n) {
    if constexpr (kUseFastRawKernel) {
      detail::mulScalarInPlaceRestrict(dest, scalar.rawVal(), n);
    } else {
      for (unsigned int i = 0; i < n; ++i) dest[i] *= scalar;
    }
  }
};

/**
 * @brief Batch in-place inversion using Montgomery's trick:
 *        replaces elems[0..n-1] with elems[i]^{-1} using 1 field inversion
 *        and O(n) multiplications. Caller must ensure all elements have an
 *        inverse.
 */
template <typename F>
void batchInvert(F* elems, unsigned int n) {
  if (n == 0) {
    return;
  }
  if (n == 1) {
    elems[0].invert();
    return;
  }

#ifdef __LP64__
  // Goldilocks fast path: 1-multiply GoldilocksMod::mul directly in standard
  // form + branchless addition-chain GoldilocksMod::inv (zero Montgomery conv).
  if constexpr (is_goldilocks_field<F>::value) {
    constexpr unsigned int kStackCap = 256;
    uint64_t stackPref[kStackCap];
    boost::scoped_array<uint64_t> heapPref;
    uint64_t* __restrict__ pref = stackPref;
    if (n > kStackCap) {
      heapPref.reset(new uint64_t[n]);
      pref = heapPref.get();
    }
    pref[0] = elems[0].rawVal();
    for (unsigned int i = 1; i < n; ++i) {
      pref[i] = GoldilocksMod::mul(pref[i - 1], elems[i].rawVal());
    }
    uint64_t invProd = ModOp<uint64_t>::inv_unsigned(pref[n - 1], GoldilocksMod::P);
    for (unsigned int i = n - 1; i > 0; --i) {
      const uint64_t orig = elems[i].rawVal();
      elems[i].setRawVal(GoldilocksMod::mul(invProd, pref[i - 1]));
      invProd = GoldilocksMod::mul(invProd, orig);
    }
    elems[0].setRawVal(invProd);
    return;
  }
#endif

  if constexpr (has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      // Avoid heap allocation for common small/medium batch sizes.
      constexpr unsigned int kStackCap = 256;
      U stackPref[kStackCap];
      boost::scoped_array<U> heapPref;
      U* __restrict__ pref = stackPref;
      if (n > kStackCap) {
        heapPref.reset(new U[n]);
        pref = heapPref.get();
      }

      // Forward sweep: overwrite elems[i] temporarily with E_i = e_i * R mod m,
      // and build Montgomery prefix products pref[i] = (e_0 * ... * e_i) * R.
      U e0 = MontMod<U>::mul(elems[0].rawVal(), r2, m, m_inv);
      elems[0].setRawVal(e0);
      pref[0] = e0;
      for (unsigned int i = 1; i < n; ++i) {
        const U ei = MontMod<U>::mul(elems[i].rawVal(), r2, m, m_inv);
        elems[i].setRawVal(ei);
        pref[i] = MontMod<U>::mul(pref[i - 1], ei, m, m_inv);
      }

      // Single field inversion on the total product (converted back to standard form).
      // Keeping invProd in standard form avoids a final fromMont pass below.
      const U totalStd = MontMod<U>::fromMont(pref[n - 1], m, m_inv);
      U invProd = ModOp<U>::inv_unsigned(totalStd, m);

      // Backward sweep: at step i, invProd == (e_0 * ... * e_i)^{-1} (standard).
      // Multiplying by Montgomery-form pref[i-1] or E_i cancels R and yields
      // standard-form e_i^{-1} and updated invProd == (e_0 * ... * e_{i-1})^{-1}.
      for (unsigned int i = n - 1; i > 0; --i) {
        const U ei = elems[i].rawVal();
        elems[i].setRawVal(MontMod<U>::mul(invProd, pref[i - 1], m, m_inv));
        invProd = MontMod<U>::mul(invProd, ei, m, m_inv);
      }
      elems[0].setRawVal(invProd);
      return;
    }
  }

  // Generic Montgomery's trick for non-Montgomery fields (Field_uint2x, CRT, CRT2).
  boost::scoped_array<F> pref(new F[n]);
  pref[0] = elems[0];
  for (unsigned int i = 1; i < n; ++i) {
    pref[i] = pref[i - 1] * elems[i];
  }
  F invProd = pref[n - 1].getInverse();
  for (unsigned int i = n - 1; i > 0; --i) {
    F orig = elems[i];
    elems[i] = invProd * pref[i - 1];
    invProd *= orig;
  }
  elems[0] = invProd;
}

/**
 * @brief Batch in-place elementwise division dest[i] /= divs[i] for i=0..n-1
 *        using Montgomery's trick (1 field inversion + O(n) multiplications).
 *        Caller must ensure all divs[i].hasInverse() and dest != divs.
 */
template <typename F>
void batchDivideInPlace(F* __restrict__ dest, const F* __restrict__ divs,
                        unsigned int n) {
  if (n == 0) {
    return;
  }
  if (n == 1) {
    dest[0] /= divs[0];
    return;
  }

#ifdef __LP64__
  if constexpr (is_goldilocks_field<F>::value) {
    constexpr unsigned int kStackCap = 256;
    uint64_t stackPref[kStackCap];
    boost::scoped_array<uint64_t> heapPref;
    uint64_t* __restrict__ pref = stackPref;
    if (n > kStackCap) {
      heapPref.reset(new uint64_t[n]);
      pref = heapPref.get();
    }
    pref[0] = divs[0].rawVal();
    for (unsigned int i = 1; i < n; ++i) {
      pref[i] = GoldilocksMod::mul(pref[i - 1], divs[i].rawVal());
    }
    uint64_t invProd = ModOp<uint64_t>::inv_unsigned(pref[n - 1], GoldilocksMod::P);
    for (unsigned int i = n - 1; i > 0; --i) {
      const uint64_t invI = GoldilocksMod::mul(invProd, pref[i - 1]);
      dest[i].setRawVal(GoldilocksMod::mul(dest[i].rawVal(), invI));
      invProd = GoldilocksMod::mul(invProd, divs[i].rawVal());
    }
    dest[0].setRawVal(GoldilocksMod::mul(dest[0].rawVal(), invProd));
    return;
  }
#endif

  if constexpr (has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      // Single scratch buffer partitioned into pref[0..n-1] and eMont[0..n-1].
      constexpr unsigned int kStackCap = 256;
      U stackBuf[kStackCap * 2];
      boost::scoped_array<U> heapBuf;
      U* buf = stackBuf;
      if (n > kStackCap) {
        heapBuf.reset(new U[n * 2]);
        buf = heapBuf.get();
      }
      U* __restrict__ pref = buf;
      U* __restrict__ eMont = buf + n;

      // Forward sweep: convert divisors to Montgomery form and compute prefixes.
      eMont[0] = MontMod<U>::mul(divs[0].rawVal(), r2, m, m_inv);
      pref[0] = eMont[0];
      for (unsigned int i = 1; i < n; ++i) {
        const U ei = MontMod<U>::mul(divs[i].rawVal(), r2, m, m_inv);
        eMont[i] = ei;
        pref[i] = MontMod<U>::mul(pref[i - 1], ei, m, m_inv);
      }

      // Single inversion, lifted into Montgomery form so invIMont = divs[i]^{-1} * R
      // and montMul(dest[i], invIMont) yields standard-form dest[i] / divs[i] directly.
      const U totalStd = MontMod<U>::fromMont(pref[n - 1], m, m_inv);
      U invProdMont =
          MontMod<U>::mul(ModOp<U>::inv_unsigned(totalStd, m), r2, m, m_inv);

      // Backward sweep: recover each divs[i]^{-1} * R and scale dest[i] in place.
      for (unsigned int i = n - 1; i > 0; --i) {
        const U invIMont = MontMod<U>::mul(invProdMont, pref[i - 1], m, m_inv);
        dest[i].setRawVal(MontMod<U>::mul(dest[i].rawVal(), invIMont, m, m_inv));
        invProdMont = MontMod<U>::mul(invProdMont, eMont[i], m, m_inv);
      }
      dest[0].setRawVal(
          MontMod<U>::mul(dest[0].rawVal(), invProdMont, m, m_inv));
      return;
    }
  }

  // Generic Montgomery's trick for non-Montgomery fields (Field_uint2x, CRT, CRT2).
  boost::scoped_array<F> pref(new F[n]);
  pref[0] = divs[0];
  for (unsigned int i = 1; i < n; ++i) {
    pref[i] = pref[i - 1] * divs[i];
  }
  F invProd = pref[n - 1].getInverse();
  for (unsigned int i = n - 1; i > 0; --i) {
    dest[i] *= invProd * pref[i - 1];
    invProd *= divs[i];
  }
  dest[0] *= invProd;
}

}  // namespace math
#endif  // NTRP_MATH_MODULAR_X86_H
