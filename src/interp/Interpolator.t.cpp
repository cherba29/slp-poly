#include "interp/Interpolator.h"

#include "complexity/AlgEnum.h"
#include "complexity/Perf.h"
#include "context/maple/Driver.h"
#include "eval/CodeGenerator.h"
#include "operation/field/setup.h"

#include <boost/test/unit_test.hpp>
#include <cmath>
#include <map>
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

// Seeds Perf with synthetic complexity equations so BEST/adapt works cleanly
// without spending 25 seconds on live startup calibration in unit tests.
void seedSyntheticPerfEquations() {
  using namespace complexity;
  Perf::registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SETUP);
  Perf::registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SOLVE);
  Perf::registerAlg<BigONLogN2Equation>(AlgEnum::VAL_OF_VAND_FFT_SETUP);
  Perf::registerAlg<BigONLogN2Equation>(AlgEnum::VAL_OF_VAND_FFT_SOLVE);
  Perf::registerAlg<BigOLinearEquation>(AlgEnum::VAL_OF_EVAL);

  auto seedQuad = [](const char* alg, double c) {
    auto tr = Perf::getTracker(alg);
    if (tr) {
      for (int n : {16, 32, 64}) {
        tr->addMeasurement(n, c * n * n, n);
      }
    }
  };
  auto seedFft = [](const char* alg, double c) {
    auto tr = Perf::getTracker(alg);
    if (tr) {
      for (int n : {16, 32, 64}) {
        const double lg = std::log2(static_cast<double>(n));
        tr->addMeasurement(n, c * n * lg * lg, n);
      }
    }
  };
  auto seedLinear = [](const char* alg, double c) {
    auto tr = Perf::getTracker(alg);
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
  math::random<typename F::ubase_type>::setSeed(42);
  seedSyntheticPerfEquations();

  // f(x) = 3*x^4 - 2*x^3 - 2*x^2 + 5 (4 non-zero terms)
  const std::string slp =
      "a := x^2;\n"
      "b := a + x;\n"
      "result := 3*a*x^2 - 2*b*x + 5;\n";

  auto ev = compileSlp<F>(slp);
  boost::shared_ptr<interp::VandSolverFactory<F> > vf(
      new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::QUAD));
  interp::Interpolator<F> interp(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 5, 5, 1);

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
  seedSyntheticPerfEquations();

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
      math::random<typename F::ubase_type>::setSeed(123);
      auto ev = compileSlp<F>(slp);
      boost::shared_ptr<interp::VandSolverFactory<F> > vf(
          new interp::VandSolverFactory<F>(mode));
      interp::Interpolator<F> interp(
          vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
          interp::PrunningEnum::NONE, 5, 5, nt);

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
  seedSyntheticPerfEquations();
  math::random<typename F::ubase_type>::setSeed(99);

  // (x + 2*y - z)^3 + (x*y - z^2)^2: denser 3-variable polynomial exercising
  // multi-stage Vandermonde batch solving across 4 worker threads.
  const std::string slp =
      "u := x + 2*y - z;\n"
      "v := x*y - z^2;\n"
      "result := u^3 + v^2;\n";

  auto evSeq = compileSlp<F>(slp);
  auto evPar = compileSlp<F>(slp);

  boost::shared_ptr<interp::VandSolverFactory<F> > vf(
      new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::BEST));
  interp::Interpolator<F> interpSeq(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 5, 5, 1);
  interp::Interpolator<F> interpPar(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 5, 5, 4);

  auto polySeq = interpSeq.template interpolate<eval::Evaluator<F> >(*evSeq);
  auto polyPar = interpPar.template interpolate<eval::Evaluator<F> >(*evPar);
  BOOST_REQUIRE(polySeq);
  BOOST_REQUIRE(polyPar);
  BOOST_CHECK_EQUAL(polyPar->getNumberOfTerms(), polySeq->getNumberOfTerms());
  verifyPolyMatchesEvaluator(*polySeq, *evSeq, 30);
  verifyPolyMatchesEvaluator(*polyPar, *evPar, 30);
}

BOOST_AUTO_TEST_CASE_TEMPLATE(calibrate_parallel_speedup_bounds, F,
                              InterpTestFields) {
  seedSyntheticPerfEquations();
  boost::shared_ptr<interp::VandSolverFactory<F> > vf(
      new interp::VandSolverFactory<F>(interp::VandSolveTypeEnum::QUAD));

  interp::Interpolator<F> seqInterp(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 1, 1, 1);
  BOOST_CHECK_EQUAL(seqInterp.calibrateParallelSpeedup(), 1.0);
  BOOST_CHECK_EQUAL(seqInterp.getParallelSpeedup(), 1.0);

  interp::Interpolator<F> parInterp(
      vf, typename algebra::PartialPolynomial<F>::MaxTermsOrder(),
      interp::PrunningEnum::NONE, 1, 1, 4);
  const double s = parInterp.calibrateParallelSpeedup();
  BOOST_CHECK_GE(s, 1.0);
  BOOST_CHECK_LE(s, 4.0);
  BOOST_CHECK_EQUAL(parInterp.getParallelSpeedup(), s);
}

BOOST_AUTO_TEST_SUITE_END();
