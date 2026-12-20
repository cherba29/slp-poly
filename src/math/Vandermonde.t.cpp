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

//******************************************************************************
// Verifies intra-solver multi-threading in QuadSolver (parallel divide-and-
// conquer setup, row-parallel solveTranspose with per-thread batch inversion,
// point-parallel evaluate, in-place safety, and worker exception propagation)
// against single-threaded QuadSolver across all field types.
BOOST_AUTO_TEST_CASE_TEMPLATE(vand_quad_parallel_equivalence, F,
                              math::FieldTypes) {
  math::FieldFixture<F> f;
  BOOST_CHECK(f);

  util::ThreadPool seqPool(1);
  util::ThreadPool parPool(4);

  // Sizes span above the parallel thresholds for evaluate/solve (128/256) and
  // divide-and-conquer setup (512), including odd non-power-of-2 sizes.
  const unsigned int sizes[] = {300, 533};
  for (unsigned int size : sizes) {
    boost::scoped_array<F> entries(new F[size]);
    boost::scoped_array<F> coeffs(new F[size]);
    boost::scoped_array<F> rhs(new F[size]);
    for (unsigned int i = 0; i < size; ++i) {
      entries[i] = F(static_cast<typename F::sbase_type>(i + 1));
      coeffs[i].invertableRandom();
      rhs[i].invertableRandom();
    }

    math::vandermonde::QuadSolver<F> seqSolver(size, entries.get(), &seqPool);
    math::vandermonde::QuadSolver<F> parSolver(size, entries.get(), &parPool);

    boost::scoped_array<F> evalSeq(new F[size]);
    boost::scoped_array<F> evalPar(new F[size]);
    seqSolver.evaluate(coeffs.get(), evalSeq.get());
    parSolver.evaluate(coeffs.get(), evalPar.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(evalPar[i], evalSeq[i]);
    }

    // In-place evaluate (coeffs == result) under multi-threading
    boost::scoped_array<F> evalInPlace(new F[size]);
    for (unsigned int i = 0; i < size; ++i) evalInPlace[i] = coeffs[i];
    parSolver.evaluate(evalInPlace.get(), evalInPlace.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(evalInPlace[i], evalSeq[i]);
    }

    // solveTranspose equivalence + in-place solveTranspose under multi-threading
    boost::scoped_array<F> solSeq(new F[size]);
    boost::scoped_array<F> solPar(new F[size]);
    seqSolver.solveTranspose(rhs.get(), solSeq.get());
    parSolver.solveTranspose(rhs.get(), solPar.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(solPar[i], solSeq[i]);
    }

    boost::scoped_array<F> solInPlace(new F[size]);
    for (unsigned int i = 0; i < size; ++i) solInPlace[i] = rhs[i];
    parSolver.solveTranspose(solInPlace.get(), solInPlace.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(solInPlace[i], solSeq[i]);
    }
  }

  // Verify singular matrix throws cleanly when detected inside a worker thread.
  const unsigned int singSize = 520;
  boost::scoped_array<F> singEntries(new F[singSize]);
  boost::scoped_array<F> singVals(new F[singSize]);
  boost::scoped_array<F> singOut(new F[singSize]);
  for (unsigned int i = 0; i < singSize; ++i) {
    singEntries[i] = F(static_cast<typename F::sbase_type>(i + 1));
    singVals[i] = F(1);
  }
  singEntries[singSize - 5] = singEntries[10];  // Duplicate in later worker chunk
  math::vandermonde::QuadSolver<F> singPar(singSize, singEntries.get(),
                                           &parPool);
  BOOST_CHECK_THROW(singPar.solveTranspose(singVals.get(), singOut.get()),
                    std::runtime_error);
}

//******************************************************************************
// Verifies parallel QuadSolver setup falls back cleanly to exact schoolbook
// tree merge when a dynamic prime has low 2-adic Fourier order (p = 10007 has
// Fourier order 1, so FFT polyProduct cannot merge polynomials of degree >= 2).
BOOST_AUTO_TEST_CASE(vand_quad_parallel_low_fourier_order_fallback) {
  using F = math::field::Field<uint32_t>;
  F::setPrime(10007u);
  struct ResetGuard {
    ~ResetGuard() { F::reset(); }
  } guard;

  util::ThreadPool seqPool(1);
  util::ThreadPool parPool(4);
  const unsigned int size = 540;
  boost::scoped_array<F> entries(new F[size]);
  boost::scoped_array<F> rhs(new F[size]);
  for (unsigned int i = 0; i < size; ++i) {
    entries[i] = F(static_cast<int32_t>(i + 1));
    rhs[i] = F(static_cast<int32_t>((i * 37 + 5) % 10007));
  }

  math::vandermonde::QuadSolver<F> seqSolver(size, entries.get(), &seqPool);
  math::vandermonde::QuadSolver<F> parSolver(size, entries.get(), &parPool);

  boost::scoped_array<F> solSeq(new F[size]);
  boost::scoped_array<F> solPar(new F[size]);
  seqSolver.solveTranspose(rhs.get(), solSeq.get());
  parSolver.solveTranspose(rhs.get(), solPar.get());
  for (unsigned int i = 0; i < size; ++i) {
    BOOST_REQUIRE_EQUAL(solPar[i], solSeq[i]);
  }
}

//******************************************************************************
// Verifies intra-solver multi-threaded FFTSolver (Option 3) produces bit-for-bit
// identical setup, evaluate (including in-place), and solveTranspose (including
// in-place) results across all field types, for both power-of-2 and arbitrary
// non-power-of-2 sizes.
BOOST_AUTO_TEST_CASE_TEMPLATE(vand_fft_parallel_equivalence, F,
                              math::FieldTypes) {
  math::FieldFixture<F> f;
  BOOST_CHECK(f);

  util::ThreadPool seqPool(1);
  util::ThreadPool parPool(4);

  const unsigned int testSizes[] = {257u, 512u, 533u};
  for (unsigned int size : testSizes) {
    boost::scoped_array<F> entries(new F[size]);
    boost::scoped_array<F> coeffs(new F[size]);
    boost::scoped_array<F> rhs(new F[size]);
    for (unsigned int i = 0; i < size; ++i) {
      entries[i] = F(static_cast<typename F::sbase_type>(i + 1));
      coeffs[i].invertableRandom();
      rhs[i].invertableRandom();
    }

    math::vandermonde::FFTSolver<F> seqSolver(size, entries.get(), &seqPool);
    math::vandermonde::FFTSolver<F> parSolver(size, entries.get(), &parPool);

    boost::scoped_array<F> evalSeq(new F[size]);
    boost::scoped_array<F> evalPar(new F[size]);
    seqSolver.evaluate(coeffs.get(), evalSeq.get());
    parSolver.evaluate(coeffs.get(), evalPar.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(evalPar[i], evalSeq[i]);
    }

    // In-place evaluate (coeffs == result) under multi-threading.
    boost::scoped_array<F> evalInPlace(new F[size]);
    for (unsigned int i = 0; i < size; ++i) evalInPlace[i] = coeffs[i];
    parSolver.evaluate(evalInPlace.get(), evalInPlace.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(evalInPlace[i], evalSeq[i]);
    }

    // solveTranspose equivalence + in-place solveTranspose under multi-threading.
    boost::scoped_array<F> solSeq(new F[size]);
    boost::scoped_array<F> solPar(new F[size]);
    seqSolver.solveTranspose(rhs.get(), solSeq.get());
    parSolver.solveTranspose(rhs.get(), solPar.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(solPar[i], solSeq[i]);
    }

    boost::scoped_array<F> solInPlace(new F[size]);
    for (unsigned int i = 0; i < size; ++i) solInPlace[i] = rhs[i];
    parSolver.solveTranspose(solInPlace.get(), solInPlace.get());
    for (unsigned int i = 0; i < size; ++i) {
      BOOST_REQUIRE_EQUAL(solInPlace[i], solSeq[i]);
    }
  }
}

namespace {

template <typename F>
void verifyLargeParallelFftAndPolyProduct() {
  util::ThreadPool seqPool(1);
  util::ThreadPool parPool(4);

  // Direct parallel polyProduct verification at nCoeffs = 8193 (limit = 32768,
  // logdeg = 15 >= parFftMinLogDeg for both 32-bit AVX2 and 64-bit/generic).
  const unsigned int nCoeffs = 8193u;
  boost::scoped_array<F> left(new F[nCoeffs]);
  boost::scoped_array<F> right(new F[nCoeffs]);
  boost::scoped_array<F> prodSeq(new F[nCoeffs]);
  boost::scoped_array<F> prodPar(new F[nCoeffs]);
  for (unsigned int i = 0; i < nCoeffs; ++i) {
    left[i].invertableRandom();
    right[i].invertableRandom();
  }
  math::fft::polyProduct<F>(nCoeffs, left.get(), right.get(), prodSeq.get(),
                            &seqPool);
  math::fft::polyProduct<F>(nCoeffs, left.get(), right.get(), prodPar.get(),
                            &parPool);
  for (unsigned int i = 0; i < nCoeffs; ++i) {
    BOOST_REQUIRE_EQUAL(prodPar[i], prodSeq[i]);
  }

  // In-place parallel polyProduct (prod == left).
  boost::scoped_array<F> prodInPlace(new F[nCoeffs]);
  for (unsigned int i = 0; i < nCoeffs; ++i) prodInPlace[i] = left[i];
  math::fft::polyProduct<F>(nCoeffs, prodInPlace.get(), right.get(),
                            prodInPlace.get(), &parPool);
  for (unsigned int i = 0; i < nCoeffs; ++i) {
    BOOST_REQUIRE_EQUAL(prodInPlace[i], prodSeq[i]);
  }

  // Large non-power-of-2 FFTSolver (triggers parallel polyProduct inside
  // solveTranspose and inner-parallel top-level divisions for 64-bit/generic).
  const unsigned int size = 4103u;
  boost::scoped_array<F> entries(new F[size]);
  boost::scoped_array<F> rhs(new F[size]);
  for (unsigned int i = 0; i < size; ++i) {
    entries[i] = F(static_cast<typename F::sbase_type>(i + 1));
    rhs[i].invertableRandom();
  }
  math::vandermonde::FFTSolver<F> seqSolver(size, entries.get(), &seqPool);
  math::vandermonde::FFTSolver<F> parSolver(size, entries.get(), &parPool);
  boost::scoped_array<F> solSeq(new F[size]);
  boost::scoped_array<F> solPar(new F[size]);
  seqSolver.solveTranspose(rhs.get(), solSeq.get());
  parSolver.solveTranspose(rhs.get(), solPar.get());
  for (unsigned int i = 0; i < size; ++i) {
    BOOST_REQUIRE_EQUAL(solPar[i], solSeq[i]);
  }
}

}  // namespace

// Exercises every parallel polyProduct & large FFTSolver kernel path:
// AVX2 31-bit (P31), AVX2 30-bit lazy (P30), Goldilocks64, 64-bit Montgomery
// (A64), and generic composite (Field_uint2x).
BOOST_AUTO_TEST_CASE(vand_fft_parallel_large_kernels) {
  verifyLargeParallelFftAndPolyProduct<
      math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31> >();
  verifyLargeParallelFftAndPolyProduct<
      math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P30> >();
#ifdef __LP64__
  verifyLargeParallelFftAndPolyProduct<math::field::GoldilocksField>();
  verifyLargeParallelFftAndPolyProduct<
      math::field::Field_uint<uint64_t, math::Prime<uint64_t>::A> >();
#endif
  verifyLargeParallelFftAndPolyProduct<math::field::Field_uint2x<
      uint32_t, math::Prime<uint32_t>::A, math::Prime<uint32_t>::B> >();
}

BOOST_AUTO_TEST_CASE(vand_error_handling_throws_consistently) {
  using F = math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31>;
  util::ThreadPool seqPool(1);

  // Zero-size FFTSolver throws std::invalid_argument.
  BOOST_CHECK_THROW((math::vandermonde::FFTSolver<F>(0, nullptr, &seqPool)),
                    std::invalid_argument);

  // Singular Vandermonde matrices (duplicate entries) throw std::runtime_error
  // in both FFTSolver (during setup) and QuadSolver (during solveTranspose).
  F dupEntries[3] = {F(3), F(3), F(5)};
  BOOST_CHECK_THROW((math::vandermonde::FFTSolver<F>(3, dupEntries, &seqPool)),
                    std::runtime_error);

  math::vandermonde::QuadSolver<F> qSolver(3, dupEntries, &seqPool);
  F rhs[3] = {F(1), F(2), F(3)};
  F out[3];
  BOOST_CHECK_THROW(qSolver.solveTranspose(rhs, out), std::runtime_error);
}

BOOST_AUTO_TEST_SUITE_END();
