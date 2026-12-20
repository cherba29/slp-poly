#include "math/util/modular-x86.h"

#include "math/util/prime.h"

#include <boost/mpl/list.hpp>
#include <boost/test/unit_test.hpp>
#include <vector>

BOOST_AUTO_TEST_SUITE(modular_x86)

typedef boost::mpl::list<uint32_t
#ifdef __LP64__
                         ,
                         uint64_t
#endif
                         >
    UIntTypes;

BOOST_AUTO_TEST_CASE_TEMPLATE(mul_add_test, U, UIntTypes) {
  U a = math::ModOp<U>::add(2, 4, 5);
  BOOST_CHECK_EQUAL(a, U(1));

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::add(p - 2, p - 3, p);
  BOOST_CHECK_EQUAL(x, p - 5);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(sub_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::sub(2, 3, 5);
  BOOST_CHECK_EQUAL(a, U(4));

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::sub(p - 2, p - 3, p);
  BOOST_CHECK_EQUAL(x, U(1));
}

BOOST_AUTO_TEST_CASE_TEMPLATE(mul_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::mul(2, 3, 5);
  BOOST_CHECK_EQUAL(a, U(1));

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::mul(p - 2, p - 3, p);
  BOOST_CHECK_EQUAL(x, U(6));
}

BOOST_AUTO_TEST_CASE_TEMPLATE(mul_add_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::mul_add(2, 3, 4, 5);
  BOOST_CHECK_EQUAL(a, U(0));

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::mul_add(p - 2, p - 3, p - 6, p);
  BOOST_CHECK_EQUAL(x, U(0));
}

BOOST_AUTO_TEST_CASE_TEMPLATE(sub_mul_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::sub_mul(2, 3, 4, 5);
  BOOST_CHECK_EQUAL(a, U(1));

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::sub_mul(p - 2, p - 4, (p - 1) / 2, p);
  BOOST_CHECK_EQUAL(x, p - 1);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(pow_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::pow(2, 3, 5);
  BOOST_CHECK_EQUAL(a, U(3));
}

BOOST_AUTO_TEST_CASE_TEMPLATE(sqrt_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::sqrt(1, 5);
  BOOST_CHECK_EQUAL(a, U(1));

  U p = math::Prime<U>::A;
  U x = math::ModOp<U>::sqrt(p - 1, p);
  U y = math::ModOp<U>::mul(x, x, p);
  BOOST_CHECK_EQUAL(y, p - 1);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(multi_mod_test, U, UIntTypes) {
  U primes[] =  //{ math::Prime<U>::A, math::Prime<U>::B };
      {3, 5, 7, 11};
  const size_t N = sizeof(primes) / sizeof(*primes);

  U mixMuls[N];
  math::MultiMod<U>::mixedMults(mixMuls, primes, N);
  BOOST_CHECK_EQUAL(mixMuls[0], U(1));
  BOOST_CHECK_EQUAL(mixMuls[1], U(2));  // 3*2 mod 5 == 1
  BOOST_CHECK_EQUAL(mixMuls[2], U(1));  // (3*5) * 1 mod 7 == 1
  BOOST_CHECK_EQUAL(mixMuls[3], U(2));  // (3*5*7) * 2 mod 11 == 1

  math::MultiMod<U> crt(primes, N);

  U rads[N];
  U crts[N] = {1, 1, 1, 1};
  crt.crtToMixedRadix(rads, crts);
  BOOST_CHECK_EQUAL(rads[0], U(1));
  BOOST_CHECK_EQUAL(rads[1], U(0));
  BOOST_CHECK_EQUAL(rads[2], U(0));
  BOOST_CHECK_EQUAL(rads[3], U(0));

  BOOST_CHECK_EQUAL(false, crt.mixedRadixIsNegative(rads));

  char buf[20];
  int len = crt.mixedRadixToString(buf, sizeof(buf), rads, 10);
  BOOST_CHECK_EQUAL(len, 1);
  BOOST_CHECK_EQUAL(buf[0], '1');
  BOOST_CHECK_EQUAL(buf[1], '\0');
}

BOOST_AUTO_TEST_CASE_TEMPLATE(fast_mod_and_branchless_ops_test, U, UIntTypes) {
  const U moduli[] = {
      static_cast<U>(2),
      static_cast<U>(5),
      static_cast<U>(65537),
      math::Prime<U>::A,
      math::Prime<U>::B,
      math::Prime<U>::C,
  };
  for (U m : moduli) {
    const math::FastMod<U> fm = math::FastMod<U>::fromModulus(m);
    const U edges[] = {
        static_cast<U>(0),
        static_cast<U>(1),
        static_cast<U>(m / 2),
        static_cast<U>(m - 1),
        static_cast<U>(m >= 3 ? m - 2 : 0),
    };
    for (U a : edges) {
      for (U b : edges) {
        const U expectedMul = math::ModOp<U>::mul(a, b, m);
        BOOST_CHECK_EQUAL(fm.mul(a, b), expectedMul);

        // Verify addNorm and subNorm are inverses and stay in [0, m).
        const U sum = math::addNorm(a, b, m);
        BOOST_CHECK_LT(sum, m);
        BOOST_CHECK_EQUAL(math::subNorm(sum, b, m), a);
        BOOST_CHECK_EQUAL(math::subNorm(sum, a, m), b);
      }
      if (a != 0 && m > 2) {
        const U inv = math::ModOp<U>::inv_unsigned(a, m);
        BOOST_CHECK_LT(inv, m);
        BOOST_CHECK_EQUAL(fm.mul(a, inv), static_cast<U>(1));
      }
    }
  }

  // Verify compile-time mulConst against ModOp::mul for Prime<U>::A.
  const U pA = math::Prime<U>::A;
  const U testVals[] = {0, 1, 2, pA / 2, pA - 2, pA - 1};
  for (U a : testVals) {
    for (U b : testVals) {
      BOOST_CHECK_EQUAL((math::mulConst<U, math::Prime<U>::A>(a, b)),
                        math::ModOp<U>::mul(a, b, pA));
    }
  }
}

// Verifies MontMod (round-trip, full Montgomery multiply, mixed standard *
// Montgomery multiply, inv2, and rejection of even moduli) and ShoupMul across
// small primes and full-width MSB-set primes.
BOOST_AUTO_TEST_CASE_TEMPLATE(mont_and_shoup_test, U, UIntTypes) {
  // Even modulus 2 is rejected by MontMod.
  BOOST_CHECK(!math::MontMod<U>::fromModulus(static_cast<U>(2)).isValid());

  const U oddModuli[] = {
      static_cast<U>(3),
      static_cast<U>(5),
      static_cast<U>(65537),
      math::Prime<U>::A,
      math::Prime<U>::B,
      math::Prime<U>::C,
  };
  for (U m : oddModuli) {
    const math::MontMod<U> mm = math::MontMod<U>::fromModulus(m);
    BOOST_REQUIRE(mm.isValid());
    BOOST_CHECK_EQUAL(static_cast<U>(mm.m * mm.m_inv), static_cast<U>(1));
    BOOST_CHECK_EQUAL(math::ModOp<U>::mul(static_cast<U>(2),
                                          math::MontMod<U>::inv2(m), m),
                      static_cast<U>(1));

    const U edges[] = {
        static_cast<U>(0),
        static_cast<U>(1),
        static_cast<U>(2 % m),
        static_cast<U>(m / 2),
        static_cast<U>(m - 2),
        static_cast<U>(m - 1),
    };
    for (U a : edges) {
      const U aMont = mm.toMont(a);
      BOOST_CHECK_LT(aMont, m);
      BOOST_CHECK_EQUAL(mm.fromMont(aMont), a);

      const math::ShoupMul<U> sm = math::ShoupMul<U>::fromScalar(a, m);
      for (U b : edges) {
        const U expected = math::ModOp<U>::mul(a, b, m);
        // Full Montgomery domain product
        const U bMont = mm.toMont(b);
        BOOST_CHECK_EQUAL(mm.fromMont(mm.mul(aMont, bMont)), expected);
        // Mixed standard * Montgomery -> standard directly
        BOOST_CHECK_EQUAL(mm.mul(b, aMont), expected);
        // Shoup precomputed scalar multiply
        BOOST_CHECK_EQUAL(sm.mul(b), expected);
      }
    }
  }
}

#ifdef __LP64__
// Exhaustively verifies GoldilocksMod::reduce128, mul, add, sub, addition-chain
// inv, O(1) invPow2, and mulConst across borrow/carry/overflow edge cases.
BOOST_AUTO_TEST_CASE(goldilocks_mod_test) {
  constexpr uint64_t P = math::GoldilocksMod::P;
  constexpr uint64_t EPS = math::GoldilocksMod::EPSILON;
  BOOST_CHECK_EQUAL(P, math::Prime<uint64_t>::GOLDILOCKS);
  BOOST_CHECK_EQUAL(P, (~UINT64_C(0)) - EPS + 1);

  const uint64_t loVals[] = {
      0, 1, 2, EPS - 1, EPS, EPS + 1, P - 2, P - 1, P, ~UINT64_C(0),
  };
  const uint64_t hiParts[] = {0, 1, 2, 0x80000000ULL, EPS - 1, EPS};
  for (uint64_t lo : loVals) {
    for (uint64_t hiLo : hiParts) {
      for (uint64_t hiHi : hiParts) {
        const uint64_t hi = (hiHi << 32) | hiLo;
        const uint128_t full = (static_cast<uint128_t>(hi) << 64) | lo;
        const uint64_t expected = static_cast<uint64_t>(full % P);
        const uint64_t got = math::GoldilocksMod::reduce128(lo, hi);
        BOOST_CHECK_LT(got, P);
        BOOST_CHECK_EQUAL(got, expected);
      }
    }
  }

  // Verify mul, add, sub, addition-chain inv, and mulConst specialization.
  const uint64_t edges[] = {
      0, 1, 2, 7, EPS - 1, EPS, EPS + 1, P / 2, P - 2, P - 1,
  };
  for (uint64_t a : edges) {
    for (uint64_t b : edges) {
      const uint64_t expectedMul = math::ModOp<uint64_t>::mul(a, b, P);
      BOOST_CHECK_EQUAL(math::GoldilocksMod::mul(a, b), expectedMul);
      BOOST_CHECK_EQUAL(
          (math::mulConst<uint64_t, math::Prime<uint64_t>::GOLDILOCKS>(a, b)),
          expectedMul);

      const uint64_t sum = math::GoldilocksMod::add(a, b);
      BOOST_CHECK_LT(sum, P);
      BOOST_CHECK_EQUAL(math::GoldilocksMod::sub(sum, b), a);
      BOOST_CHECK_EQUAL(math::GoldilocksMod::sub(sum, a), b);
    }
    if (a != 0) {
      const uint64_t invChain = math::GoldilocksMod::inv(a);
      const uint64_t invEuclid = math::ModOp<uint64_t>::inv_unsigned(a, P);
      BOOST_CHECK_LT(invChain, P);
      BOOST_CHECK_EQUAL(invChain, invEuclid);
      BOOST_CHECK_EQUAL(math::GoldilocksMod::mul(a, invChain), UINT64_C(1));
    }
  }

  // Verify O(1) invPow2(k) == (2^k)^{-1} mod P for all k in [0, 32].
  uint64_t pow2 = 1;
  for (unsigned int k = 0; k <= 32; ++k) {
    const uint64_t inv2k = math::GoldilocksMod::invPow2(k);
    BOOST_CHECK_LT(inv2k, P);
    BOOST_CHECK_EQUAL(math::GoldilocksMod::mul(pow2, inv2k), UINT64_C(1));
    pow2 = math::GoldilocksMod::add(pow2, pow2);
  }
}
#endif  // __LP64__

#if NTRP_HAS_AVX2_DISPATCH
// Verifies AVX2 31-bit/30-bit bulk add/sub/mul/mulScalar/montMul kernels and
// AVX2 radix-2 DIT FFT butterflies (exact 31-bit and lazy 30-bit) against
// scalar reference arithmetic across edge sizes and moduli.
BOOST_AUTO_TEST_CASE(avx2_mod32_kernels_test) {
  if (!math::avx2::avx2Supported()) {
    return;
  }

  const uint32_t primes31[] = {
      65537u,                       // Small 17-bit Fermat prime (order 16)
      math::Prime<uint32_t>::P30,   // 30-bit lazy NTT prime (998244353)
      math::Prime<uint32_t>::P31,   // 31-bit exact NTT prime (2013265921)
      2147483647u,                  // Max 31-bit prime (2^31 - 1)
  };
  const unsigned int lengths[] = {1, 7, 8, 9, 15, 16, 17, 63, 64, 65};

  for (uint32_t m : primes31) {
    const auto mm = math::MontMod<uint32_t>::fromModulus(m);
    BOOST_REQUIRE(mm.isValid());
    BOOST_REQUIRE(math::avx2::isOddMod31(m));

    for (unsigned int n : lengths) {
      std::vector<uint32_t> a(n), b(n), out(n), outIp(n);
      uint64_t rng = 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(m) << 16) ^ n;
      for (unsigned int i = 0; i < n; ++i) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        a[i] = (i == 0) ? (m - 1)
               : (i == 1) ? 0u
               : (i == 2) ? (m - 2)
               : static_cast<uint32_t>((rng >> 32) % m);
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        b[i] = (i == 0) ? (m - 1)
               : (i == 1) ? 1u
               : (i == 2) ? (m - 1)
               : static_cast<uint32_t>((rng >> 32) % m);
      }
      const uint32_t scalar = m - 3;
      const uint32_t sMont = mm.toMont(scalar);

      // Bulk add / addInPlace / addScalar
      math::avx2::addBulkAvx2(out.data(), a.data(), b.data(), n, m);
      outIp = a;
      math::avx2::addInPlaceAvx2(outIp.data(), b.data(), n, m);
      for (unsigned int i = 0; i < n; ++i) {
        const uint32_t exp = math::addNorm(a[i], b[i], m);
        BOOST_CHECK_EQUAL(out[i], exp);
        BOOST_CHECK_EQUAL(outIp[i], exp);
      }
      math::avx2::addScalarAvx2(out.data(), a.data(), scalar, n, m);
      for (unsigned int i = 0; i < n; ++i) {
        BOOST_CHECK_EQUAL(out[i], math::addNorm(a[i], scalar, m));
      }

      // Bulk sub / subInPlace / subScalar
      math::avx2::subBulkAvx2(out.data(), a.data(), b.data(), n, m);
      outIp = a;
      math::avx2::subInPlaceAvx2(outIp.data(), b.data(), n, m);
      for (unsigned int i = 0; i < n; ++i) {
        const uint32_t exp = math::subNorm(a[i], b[i], m);
        BOOST_CHECK_EQUAL(out[i], exp);
        BOOST_CHECK_EQUAL(outIp[i], exp);
      }
      math::avx2::subScalarAvx2(out.data(), a.data(), scalar, n, m);
      for (unsigned int i = 0; i < n; ++i) {
        BOOST_CHECK_EQUAL(out[i], math::subNorm(a[i], scalar, m));
      }

      // Bulk mul / mulInPlace / mulScalar / mulScalarInPlace / montMulInPlace
      math::avx2::mulBulkAvx2(out.data(), a.data(), b.data(), n, m, mm.m_inv,
                              mm.r2);
      outIp = a;
      math::avx2::mulInPlaceAvx2(outIp.data(), b.data(), n, m, mm.m_inv, mm.r2);
      for (unsigned int i = 0; i < n; ++i) {
        const uint32_t exp = math::ModOp<uint32_t>::mul(a[i], b[i], m);
        BOOST_CHECK_EQUAL(out[i], exp);
        BOOST_CHECK_EQUAL(outIp[i], exp);
      }
      math::avx2::mulScalarAvx2(out.data(), a.data(), sMont, n, m, mm.m_inv);
      outIp = a;
      math::avx2::mulScalarInPlaceAvx2(outIp.data(), sMont, n, m, mm.m_inv);
      for (unsigned int i = 0; i < n; ++i) {
        const uint32_t exp = math::ModOp<uint32_t>::mul(a[i], scalar, m);
        BOOST_CHECK_EQUAL(out[i], exp);
        BOOST_CHECK_EQUAL(outIp[i], exp);
      }
      outIp = a;
      math::avx2::montMulInPlaceAvx2(outIp.data(), b.data(), n, m, mm.m_inv);
      for (unsigned int i = 0; i < n; ++i) {
        BOOST_CHECK_EQUAL(outIp[i], mm.mul(a[i], b[i]));
      }
    }
  }

  // Verify AVX2 FFT butterflies (both 30-bit lazy and 31-bit exact) against
  // scalar reference butterflies for logsize = 4, 5, 7, 10.
  const uint32_t fftPrimes[] = {
      math::Prime<uint32_t>::P30,
      math::Prime<uint32_t>::P31,
  };
  for (uint32_t m : fftPrimes) {
    const auto mm = math::MontMod<uint32_t>::fromModulus(m);
    uint32_t rootsStd[16];
    uint32_t rootsMont[16];
    uint32_t w = m - 1;
    for (unsigned int l = 0; l < 12; ++l) {
      rootsStd[l] = w;
      rootsMont[l] = mm.toMont(w);
      w = math::ModOp<uint32_t>::sqrt(w, m);
    }

    const unsigned int logSizes[] = {4, 5, 7, 10};
    for (unsigned int logsize : logSizes) {
      const unsigned int sz = 1u << logsize;
      std::vector<uint32_t> avxData(sz), refData(sz);
      uint64_t rng = 0x123456789ABCDEFULL ^ m ^ logsize;
      for (unsigned int i = 0; i < sz; ++i) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        const uint32_t v = static_cast<uint32_t>((rng >> 32) % m);
        avxData[i] = v;
        refData[i] = v;
      }

      // Reference scalar DIT butterflies
      for (unsigned int l = 0, spread = 1; l < logsize; ++l, spread <<= 1) {
        uint32_t curW = 1;
        for (unsigned int j = 0; j < spread; ++j) {
          for (unsigned int base = j; base < sz; base += (spread << 1)) {
            const uint32_t u = refData[base];
            const uint32_t t =
                math::ModOp<uint32_t>::mul(curW, refData[base + spread], m);
            refData[base] = math::addNorm(u, t, m);
            refData[base + spread] = math::subNorm(u, t, m);
          }
          curW = math::ModOp<uint32_t>::mul(curW, rootsStd[l], m);
        }
      }

      math::avx2::butterfliesAvx2(logsize, rootsMont, avxData.data(), m,
                                  mm.m_inv, mm.one);
      for (unsigned int i = 0; i < sz; ++i) {
        BOOST_REQUIRE_LT(avxData[i], m);
        BOOST_REQUIRE_EQUAL(avxData[i], refData[i]);
      }
    }
  }
}
#endif  // NTRP_HAS_AVX2_DISPATCH

BOOST_AUTO_TEST_SUITE_END()
