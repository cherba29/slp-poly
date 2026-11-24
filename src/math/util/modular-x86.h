#ifndef NTRP_MATH_MODULAR_X86_H
#define NTRP_MATH_MODULAR_X86_H

/**
 * @file: modular-x86.h modulo arithmetic.
 */

#include "math/Base.h"
#include "util/SmartAssert.h"

#include <algorithm>
#include <boost/scoped_array.hpp>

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

template <typename UIntType, UIntType MOD>
__forceinline UIntType mulConst(UIntType a, UIntType b) {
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

}  // namespace math
#endif  // NTRP_MATH_MODULAR_X86_H
