/**
 * @file Vandermonde.h
 *
 */

#include "math/vandermonde/FFTSolver.h"
#include "math/vandermonde/QuadSolver.h"
#include "operation/field/setup.h"
// #define BOOST_TEST_MAIN
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(Vandermonde);

//******************************************************************************
BOOST_AUTO_TEST_CASE_TEMPLATE(vand_quad_simple, F, math::FieldTypes) {
  math::FieldFixture<F> f;
  BOOST_CHECK(f);  // avoid unreferenced local variable warning

  BOOST_TEST_MESSAGE("  Testing " << F::getName());

  unsigned int size = 3;
  boost::scoped_array<F> entries(new F[size + 1]);
  entries[0].template setTo<-1>();
  entries[1].template setTo<0>();
  entries[2].template setTo<1>();

  BOOST_CHECK(entries[0].template is<-1>());

  math::vandermonde::QuadSolver<F> qSolver(size, entries.get());

  BOOST_CHECK_EQUAL(qSolver.getMatrixSize(), size);

  BOOST_CHECK_EQUAL(qSolver.getEntry(0), F(-1));
  BOOST_CHECK_EQUAL(qSolver.getEntry(1), F(0));
  BOOST_CHECK_EQUAL(qSolver.getEntry(2), F(1));

  boost::scoped_array<F> values(new F[size]);

  values[0].template setTo<1>();
  values[1].template setTo<0>();
  values[2].template setTo<1>();

  boost::scoped_array<F> result(new F[size]);

  qSolver.solveTranspose(values.get(), result.get());

  BOOST_CHECK_EQUAL(result[0], F(1) / F(2));
  BOOST_CHECK_EQUAL(result[1], F(0));
  BOOST_CHECK_EQUAL(result[2], F(1) / F(2));
}

//******************************************************************************
BOOST_AUTO_TEST_CASE_TEMPLATE(vand_fft_simple, F, math::FieldTypes) {
  math::FieldFixture<F> f;
  BOOST_CHECK(f);  // avoid unreferenced local variable warning

  BOOST_TEST_MESSAGE("  Testing " << F::getName());

  unsigned int size = 3;
  boost::scoped_array<F> entries(new F[size]);
  entries[0].template setTo<-1>();
  entries[1].template setTo<0>();
  entries[2].template setTo<1>();

  BOOST_CHECK(entries[0].template is<-1>());
  BOOST_CHECK(entries[1].template is<0>());
  BOOST_CHECK(entries[2].template is<1>());

  math::vandermonde::FFTSolver<F> fftSolver(size, entries.get());

  BOOST_CHECK_EQUAL(fftSolver.getMatrixSize(), size);

  BOOST_CHECK_EQUAL(fftSolver.getEntry(0), F(-1));
  BOOST_CHECK_EQUAL(fftSolver.getEntry(1), F(0));
  BOOST_CHECK_EQUAL(fftSolver.getEntry(2), F(1));

  boost::scoped_array<F> coeffs(new F[size]);
  coeffs[0] = F(1) / F(2);
  coeffs[1] = F(0);
  coeffs[2] = F(1) / F(2);

  boost::scoped_array<F> values(new F[size]);

  values[0].template setTo<1>();
  values[1].template setTo<0>();
  values[2].template setTo<1>();

  boost::scoped_array<F> result(new F[size]);

  fftSolver.evaluate(coeffs.get(), result.get());

  BOOST_CHECK_EQUAL(result[0], F(1));
  BOOST_CHECK_EQUAL(result[1], F(1) / F(2));
  BOOST_CHECK_EQUAL(result[2], F(1));

  fftSolver.solveTranspose(values.get(), result.get());

  BOOST_CHECK_EQUAL(result[0], F(1) / F(2));
  BOOST_CHECK_EQUAL(result[1], F(0));
  BOOST_CHECK_EQUAL(result[2], F(1) / F(2));
}

//******************************************************************************
// Verifies QuadSolver and FFTSolver produce identical evaluations and exact
// transposed solves across power-of-2 and non-power-of-2 sizes, including
// in-place QuadSolver::solveTranspose and singular-matrix error reporting.
BOOST_AUTO_TEST_CASE_TEMPLATE(vand_quad_and_fft_roundtrip, F,
                              math::FieldTypes) {
  math::FieldFixture<F> f;
  BOOST_CHECK(f);

  const unsigned int sizes[] = {1, 2, 7, 16, 65};
  for (unsigned int size : sizes) {
    boost::scoped_array<F> entries(new F[size]);
    boost::scoped_array<F> coeffs(new F[size]);
    boost::scoped_array<F> evalQuad(new F[size]);
    boost::scoped_array<F> evalFFT(new F[size]);
    boost::scoped_array<F> solvedQuad(new F[size]);
    boost::scoped_array<F> solvedFFT(new F[size]);

    for (unsigned int i = 0; i < size; ++i) {
      entries[i] = F(static_cast<typename F::sbase_type>(i + 1));
      coeffs[i].invertableRandom();
    }

    math::vandermonde::QuadSolver<F> qSolver(size, entries.get());
    math::vandermonde::FFTSolver<F> fftSolver(size, entries.get());

    // Evaluate polynomial P(x) = sum coeffs[k] x^k at entries[i].
    qSolver.evaluate(coeffs.get(), evalQuad.get());
    fftSolver.evaluate(coeffs.get(), evalFFT.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_CHECK_EQUAL(evalQuad[i], evalFFT[i]);
    }

    // Build transposed Vandermonde RHS: rhs[k] = sum_i coeffs[i] * entries[i]^k
    boost::scoped_array<F> rhs(new F[size]);
    boost::scoped_array<F> pows(new F[size]);
    for (unsigned int i = 0; i < size; ++i) {
      pows[i].template setTo<1>();
    }
    for (unsigned int k = 0; k < size; ++k) {
      rhs[k].template setTo<0>();
      for (unsigned int i = 0; i < size; ++i) {
        rhs[k] += coeffs[i] * pows[i];
        pows[i] *= entries[i];
      }
    }

    qSolver.solveTranspose(rhs.get(), solvedQuad.get());
    fftSolver.solveTranspose(rhs.get(), solvedFFT.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_CHECK_EQUAL(solvedQuad[i], coeffs[i]);
      BOOST_CHECK_EQUAL(solvedFFT[i], coeffs[i]);
    }

    // Verify in-place solveTranspose (values == result) on QuadSolver
    boost::scoped_array<F> inPlace(new F[size]);
    for (unsigned int i = 0; i < size; ++i) inPlace[i] = rhs[i];
    qSolver.solveTranspose(inPlace.get(), inPlace.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_CHECK_EQUAL(inPlace[i], coeffs[i]);
    }
  }

  // Verify singular matrix throws in QuadSolver::solveTranspose
  boost::scoped_array<F> dupEntries(new F[2]);
  dupEntries[0] = F(3);
  dupEntries[1] = F(3);
  math::vandermonde::QuadSolver<F> singularSolver(2, dupEntries.get());
  boost::scoped_array<F> vals(new F[2]);
  vals[0] = F(1);
  vals[1] = F(2);
  boost::scoped_array<F> out(new F[2]);
  BOOST_CHECK_THROW(singularSolver.solveTranspose(vals.get(), out.get()),
                    std::runtime_error);
}

BOOST_AUTO_TEST_SUITE_END();
