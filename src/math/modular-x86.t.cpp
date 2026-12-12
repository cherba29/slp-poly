#include "math/util/modular-x86.h"

#include "math/util/prime.h"

#include <boost/mpl/list.hpp>
#include <boost/test/unit_test.hpp>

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
  BOOST_CHECK_EQUAL(a, 1);

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::add(p - 2, p - 3, p);
  BOOST_CHECK_EQUAL(x, p - 5);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(sub_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::sub(2, 3, 5);
  BOOST_CHECK_EQUAL(a, 4);

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::sub(p - 2, p - 3, p);
  BOOST_CHECK_EQUAL(x, 1);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(mul_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::mul(2, 3, 5);
  BOOST_CHECK_EQUAL(a, 1);

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::mul(p - 2, p - 3, p);
  BOOST_CHECK_EQUAL(x, 6);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(mul_add_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::mul_add(2, 3, 4, 5);
  BOOST_CHECK_EQUAL(a, 0);

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::mul_add(p - 2, p - 3, p - 6, p);
  BOOST_CHECK_EQUAL(x, 0);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(sub_mul_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::sub_mul(2, 3, 4, 5);
  BOOST_CHECK_EQUAL(a, 1);

  U p = math::Prime<U>::A;

  U x = math::ModOp<U>::sub_mul(p - 2, p - 4, (p - 1) / 2, p);
  BOOST_CHECK_EQUAL(x, p - 1);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(pow_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::pow(2, 3, 5);
  BOOST_CHECK_EQUAL(a, 3);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(sqrt_mod_test, U, UIntTypes) {
  U a = math::ModOp<U>::sqrt(1, 5);
  BOOST_CHECK_EQUAL(a, 1);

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
  BOOST_CHECK_EQUAL(mixMuls[0], 1);
  BOOST_CHECK_EQUAL(mixMuls[1], 2);  // 3*2 mod 5 == 1
  BOOST_CHECK_EQUAL(mixMuls[2], 1);  // (3*5) * 1 mod 7 == 1
  BOOST_CHECK_EQUAL(mixMuls[3], 2);  // (3*5*7) * 2 mod 11 == 1

  math::MultiMod<U> crt(primes, N);

  U rads[N];
  U crts[N] = {1, 1, 1, 1};
  crt.crtToMixedRadix(rads, crts);
  BOOST_CHECK_EQUAL(rads[0], 1);
  BOOST_CHECK_EQUAL(rads[1], 0);
  BOOST_CHECK_EQUAL(rads[2], 0);
  BOOST_CHECK_EQUAL(rads[3], 0);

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

BOOST_AUTO_TEST_SUITE_END()
