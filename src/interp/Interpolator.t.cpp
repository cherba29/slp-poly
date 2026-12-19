#include "interp/Interpolator.h"

#include "complexity/AlgEnum.h"
#include "complexity/PerfRegistry.h"
#include "context/maple/Driver.h"
#include "eval/CodeGenerator.h"
#include "operation/field/setup.h"

#include <boost/test/unit_test.hpp>
#include <cmath>
#include <map>
#include <random>
#include <string>
#include <vector>

BOOST_AUTO_TEST_SUITE(InterpolatorSuite);

namespace {

template <typename F>
boost::shared_ptr<eval::Evaluator<F> > compileSlp(const std::string& slp) {
  boost::shared_ptr<context::InterpContext> ctx(new context::InterpContext());
  maple::Driver driver;
  BOOST_REQUIRE(driver.parse_string(slp, ctx));
  eval::CodeGenerator<F> cg(ctx);
  boost::shared_ptr<eval::Evaluator<F> > ev = cg.getEvaluator();
  BOOST_REQUIRE(ev);
  return ev;
}

// Constructs an isolated PerfRegistry seeded with synthetic complexity
// equations so BEST/calibration works cleanly without global mutable state.
boost::shared_ptr<complexity::PerfRegistry> makeSyntheticPerfRegistry() {
  using namespace complexity;
  boost::shared_ptr<PerfRegistry> reg(new PerfRegistry());
  reg->registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SETUP);
  reg->registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SOLVE);
  reg->registerAlg<BigONLogN2Equation>(AlgEnum::VAL_OF_VAND_FFT_SETUP);
  reg->registerAlg<BigONLogN2Equation>(AlgEnum::VAL_OF_VAND_FFT_SOLVE);
  reg->registerAlg<BigOLinearEquation>(AlgEnum::VAL_OF_EVAL);

  auto seedQuad = [&](const char* alg, double c) {
    auto tr = reg->getTracker(alg);
    if (tr) {
      for (int n : {16, 32, 64}) {
        tr->addMeasurement(n, c * n * n, n);
      }
    }
  };
  auto seedFft = [&](const char* alg, double c) {
    auto tr = reg->getTracker(alg);
    if (tr) {
      for (int n : {16, 32, 64}) {
        const double lg = std::log2(static_cast<double>(n));
        tr->addMeasurement(n, c * n * lg * lg, n);
      }
    }
  };
  auto seedLinear = [&](const char* alg, double c) {
    auto tr = reg->getTracker(alg);
    if (tr) {
      for (int n : {16, 32, 64}) {
        tr->addMeasurement(n, c * n, n);
      }
    }
  };

  seedQuad(AlgEnum::VAL_OF_VAND_QUAD_SETUP, 1e-9);
  seedQuad(AlgEnum::VAL_OF_VAND_QUAD_SOLVE, 5e-9);
  seedFft(AlgEnum::VAL_OF_VAND_FFT_SETUP, 1e-7);
  seedFft(AlgEnum::VAL_OF_VAND_FFT_SOLVE, 5e-8);
  seedLinear(AlgEnum::VAL_OF_EVAL, 5e-7);
  return reg;
}

// Evaluates a recovered Polynomial<F> at points mapped by variable name to match
// Evaluator<F>'s variable order.
template <typename F>
void verifyPolyMatchesEvaluator(const algebra::Polynomial<F>& poly,
                                eval::Evaluator<F>& ev, unsigned int nChecks) {
  const int nVars = ev.getNumberOfVariables();
  BOOST_REQUIRE_EQUAL(poly.getNumberOfVariables(),
                      static_cast<unsigned int>(nVars));

  std::vector<int> polyToEval(nVars, -1);
  for (int p = 0; p < nVars; ++p) {
    for (int e = 0; e < nVars; ++e) {
      if (poly.getVarName(p) == ev.getAnnotation().getDataName(e)) {
        polyToEval[p] = e;
        break;
      }
    }
    BOOST_REQUIRE(polyToEval[p] >= 0);
  }

  std::vector<F> evalPt(nVars);
  std::vector<F> polyPt(nVars);
  for (unsigned int k = 1; k <= nChecks; ++k) {
    for (int e = 0; e < nVars; ++e) {
      evalPt[e] = F(static_cast<typename F::sbase_type>((k * 17 + e * 31) + 5));
    }
    for (int p = 0; p < nVars; ++p) {
      polyPt[p] = evalPt[polyToEval[p]];
    }
    BOOST_CHECK_EQUAL(poly(polyPt.data()), ev(evalPt.data()));
  }
}

}  // namespace

using InterpTestFields = boost::mpl::list<
    math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31>
#ifdef __LP64__
    ,
    math::field::GoldilocksField
#endif
    >;

BOOST_AUTO_TEST_CASE_TEMPLATE(interpolate_univariate_slp, F, InterpTestFields) {
  auto reg = makeSyntheticPerfRegistry();

  // f(x) = 3*x^4 - 2*x^3 - 2*x^2 + 5 (4 non-zero terms)
  const std::string slp =
      "a := x^2;\n"
      "b := a + x;\n"
      "result := 3*a*x^2 - 2*b*x + 5;\n";

  auto ev = compileSlp<F>(slp);
  boost::shared_ptr<interp::VandSolverFactory<F> > vf(
      new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::QUAD, reg));
  interp::Interpolator<F> interp(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 5, 5, 1, reg, /*randomSeed=*/42);

  auto poly = interp.template interpolate<eval::Evaluator<F> >(*ev);
  BOOST_REQUIRE(poly);
  BOOST_CHECK_EQUAL(poly->getNumberOfVariables(), 1u);
  BOOST_CHECK_EQUAL(poly->getNumberOfTerms(), 4u);

  std::map<int, F> degToCoeff;
  for (unsigned int t = 0; t < poly->getNumberOfTerms(); ++t) {
    degToCoeff[poly->getDegree(t, 0)] = poly->getCoeff(t);
  }
  BOOST_CHECK_EQUAL(degToCoeff[0], F(5));
  BOOST_CHECK_EQUAL(degToCoeff[2], -F(2));
  BOOST_CHECK_EQUAL(degToCoeff[3], -F(2));
  BOOST_CHECK_EQUAL(degToCoeff[4], F(3));
}

BOOST_AUTO_TEST_CASE_TEMPLATE(interpolate_multivariate_det_quad_fft_and_threads,
                              F, InterpTestFields) {
  auto reg = makeSyntheticPerfRegistry();

  // det([[x^2 + y, z], [-y, x + 2*y - z]])
  //   = x^3 + 2*x^2*y - x^2*z + x*y + 2*y^2  (exact 5 non-zero terms)
  const std::string slp =
      "p := x + 2*y - z;\n"
      "mtx := array(`sparse`, 1..2, 1..2, [\n"
      "  (1,1) = x^2 + y,\n"
      "  (1,2) = z,\n"
      "  (2,1) = -y,\n"
      "  (2,2) = p\n"
      "]);\n"
      "result := det(mtx);\n";

  const interp::VandSolveTypeEnum modes[] = {
      interp::VandSolveTypeEnum::QUAD,
      interp::VandSolveTypeEnum::FFT,
      interp::VandSolveTypeEnum::BEST,
  };
  const unsigned int threadCounts[] = {1u, 4u};

  for (const auto& mode : modes) {
    for (unsigned int nt : threadCounts) {
      auto ev = compileSlp<F>(slp);
      boost::shared_ptr<interp::VandSolverFactory<F> > vf(
          new interp::VandSolverFactory<F>(mode, reg));
      interp::Interpolator<F> interp(
          vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
          interp::PrunningEnum::NONE, 5, 5, nt, reg, /*randomSeed=*/123);

      auto poly = interp.template interpolate<eval::Evaluator<F> >(*ev);
      BOOST_REQUIRE(poly);
      BOOST_CHECK_EQUAL(poly->getNumberOfVariables(), 3u);
      BOOST_CHECK_EQUAL(poly->getNumberOfTerms(), 5u);
      verifyPolyMatchesEvaluator(*poly, *ev, 25);
    }
  }
}

BOOST_AUTO_TEST_CASE_TEMPLATE(interpolate_larger_multivariate_polynomial, F,
                              InterpTestFields) {
  auto reg = makeSyntheticPerfRegistry();

  // (x + 2*y - z)^3 + (x*y - z^2)^2: denser 3-variable polynomial exercising
  // multi-stage Vandermonde batch solving across 4 worker threads.
  const std::string slp =
      "u := x + 2*y - z;\n"
      "v := x*y - z^2;\n"
      "result := u^3 + v^2;\n";

  auto evSeq = compileSlp<F>(slp);
  auto evPar = compileSlp<F>(slp);

  boost::shared_ptr<interp::VandSolverFactory<F> > vf(
      new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::BEST, reg));
  interp::Interpolator<F> interpSeq(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 5, 5, 1, reg, /*randomSeed=*/99);
  interp::Interpolator<F> interpPar(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 5, 5, 4, reg, /*randomSeed=*/99);

  auto polySeq = interpSeq.template interpolate<eval::Evaluator<F> >(*evSeq);
  auto polyPar = interpPar.template interpolate<eval::Evaluator<F> >(*evPar);
  BOOST_REQUIRE(polySeq);
  BOOST_REQUIRE(polyPar);
  BOOST_CHECK_EQUAL(polyPar->getNumberOfTerms(), polySeq->getNumberOfTerms());
  // Identical randomSeed yields identical term ordering & coefficients across
  // thread counts.
  for (unsigned int t = 0; t < polySeq->getNumberOfTerms(); ++t) {
    BOOST_CHECK_EQUAL(polyPar->getCoeff(t), polySeq->getCoeff(t));
    for (unsigned int v = 0; v < polySeq->getNumberOfVariables(); ++v) {
      BOOST_CHECK_EQUAL(polyPar->getDegree(t, v), polySeq->getDegree(t, v));
    }
  }
  verifyPolyMatchesEvaluator(*polySeq, *evSeq, 30);
  verifyPolyMatchesEvaluator(*polyPar, *evPar, 30);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(seeded_newton_rng_is_independent_of_global_rng, F,
                              InterpTestFields) {
  struct RecordingEval {
    std::vector<F> seenPoints;
    F operator()(const F* x) {
      seenPoints.push_back(*x);
      return (*x) * (*x) + F(3) * (*x) + F(7);
    }
  };

  RecordingEval ev1;
  RecordingEval ev2;

  std::mt19937_64 rng1(math::deriveSeed(777, 2));
  auto p1 = interp::newtonInterpolateUnivariateEvaluator<F>(3, "x", ev1, rng1);

  // Advance global RNG arbitrarily between runs; explicit RNG must be immune.
  math::random<typename F::ubase_type>::setSeed(999999);
  (void)math::random<typename F::ubase_type>::get();

  std::mt19937_64 rng2(math::deriveSeed(777, 2));
  auto p2 = interp::newtonInterpolateUnivariateEvaluator<F>(3, "x", ev2, rng2);

  BOOST_REQUIRE(p1);
  BOOST_REQUIRE(p2);
  BOOST_REQUIRE_EQUAL(ev1.seenPoints.size(), ev2.seenPoints.size());
  for (size_t i = 0; i < ev1.seenPoints.size(); ++i) {
    BOOST_CHECK_EQUAL(ev1.seenPoints[i], ev2.seenPoints[i]);
  }
}

BOOST_AUTO_TEST_CASE_TEMPLATE(calibrate_parallel_speedup_bounds, F,
                              InterpTestFields) {
  auto reg = makeSyntheticPerfRegistry();
  boost::shared_ptr<interp::VandSolverFactory<F> > vf(
      new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::QUAD, reg));

  interp::Interpolator<F> seqInterp(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 1, 1, 1, reg, /*randomSeed=*/1);
  BOOST_CHECK_EQUAL(seqInterp.calibrateParallelSpeedup(), 1.0);
  BOOST_CHECK_EQUAL(seqInterp.getParallelSpeedup(), 1.0);

  interp::Interpolator<F> parInterp(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 1, 1, 4, reg, /*randomSeed=*/1);
  const double s = parInterp.calibrateParallelSpeedup();
  BOOST_CHECK_GE(s, 1.0);
  BOOST_CHECK_LE(s, 4.0);
  BOOST_CHECK_EQUAL(parInterp.getParallelSpeedup(), s);
}

BOOST_AUTO_TEST_SUITE_END();
