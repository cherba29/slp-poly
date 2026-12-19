/**
 * @file Perf.t.h Test driver for Perf component
 *
 * Copyright (C) 2010  Arthur D. Cherba
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "Perf.h"

#include "complexity/AlgEnum.h"
#include "complexity/Estimator.h"

#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cmath>
#include <sstream>

BOOST_AUTO_TEST_SUITE(complexity)

using namespace complexity;
#define LOG_MODULE ::logging::LogModuleEnum::COMPLEXITY

BOOST_AUTO_TEST_CASE(test_perf_not_found) {
  int n = 1000;
  Perf t("nonexistent_alg", n, 50);

  BOOST_CHECK(!t);
  BOOST_CHECK(std::isnan(t.predicted()));
  BOOST_CHECK(std::isnan(Perf::predicted("nonexistent_alg", n, 50)));
  BOOST_CHECK(!Perf::getTracker("nonexistent_alg"));
  BOOST_CHECK(Perf::getEquation("nonexistent_alg") == NULL);
  BOOST_CHECK(t.current() >= 0.0);
}

class QuadSetup {
 public:
  double operator()(double size) {
    const auto start = std::chrono::steady_clock::now();

    for (int n = 0; n < size; ++n) {
      double x = 1.001;
      for (int i = 0; i < 1000; ++i) {
        x *= x;
      }
    }
    return std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                         start)
        .count();
  }
};

BOOST_AUTO_TEST_CASE(test_perf) {
  boost::shared_ptr<TrackWithEqn> tracker(new Tracker<LinearEquation>());

  LDBG_ << "Registering the algorithm";
  Perf::registerAlg(AlgEnum::VAL_OF_VAND_QUAD_SETUP, tracker);

  double n = 10000;
  int nTimes = 5;
  QuadSetup eval;

  LDBG_ << "Estimating for 1 sec";
  Estimator est(eval, tracker);
  est.run(1.0);  // run for that many seconds

  n = tracker->getEquation().solveFor(.5);  // n which is solvable in 1 seconds
  double prevDiff = 10;
  LDBG_ << "In 1 sec solvable size " << n;

  for (int i = 1; i < nTimes; ++i) {
    LDBG_ << "Equation " << i << ": " << tracker->getEquation() << " residual "
          << tracker->getResidual();
    Perf t(AlgEnum::VAL_OF_VAND_QUAD_SETUP, i * n, nTimes - i);

    BOOST_CHECK(t);
    BOOST_CHECK(t.predicted() >= 0);

    double actual = 0;
    for (int j = 0; j < nTimes - i; ++j) {
      actual += eval(i * n);  // Add one more measurement
    }
    double diff = fabs(actual - t.predicted());
    BOOST_CHECK_MESSAGE(diff < 1 || diff < prevDiff * 1.05,  // with in 5%
                        "Actual: " << actual << " Predicted: " << t.predicted()
                                   << " Difference " << diff
                                   << " should be smaller than prev "
                                   << prevDiff);
    prevDiff = diff;
  }
  LDBG_ << "Final Equation: " << tracker->getEquation() << " residual "
        << tracker->getResidual();
}

BOOST_AUTO_TEST_CASE(test_perf_registration_and_exercise) {
  boost::shared_ptr<TrackWithEqn> tracker(new Tracker<LinearEquation>());
  const std::string algName = "custom_test_alg";

  int res1 = Perf::registerAlg(algName, tracker);
  BOOST_CHECK_EQUAL(res1, 0);

  // Duplicate registration should return -1
  int res2 = Perf::registerAlg(algName, tracker);
  BOOST_CHECK_EQUAL(res2, -1);

  BOOST_CHECK_EQUAL(Perf::getTracker(algName), tracker);
  BOOST_CHECK(Perf::getEquation(algName) != NULL);

  QuadSetup eval;
  // Exercise registered algorithm
  Perf::exercise(algName, eval, 0.05);

  // Exercise unregistered algorithm (no-op)
  Perf::exercise("unregistered_alg", eval, 0.05);
}

BOOST_AUTO_TEST_CASE(test_estimator_stops_early_linear) {
  boost::shared_ptr<TrackWithEqn> tracker(new Tracker<LinearEquation>());
  int callCount = 0;
  long double simulatedTime = 0.0L;
  const long double kSlope = 1.23456e-6L;
  const long double kIntercept = 2.0e-4L;

  TestFunction syntheticLinear = [&](long double size) -> long double {
    ++callCount;
    const long double t = kIntercept + kSlope * size;
    simulatedTime += t;
    return t;
  };

  Estimator est(syntheticLinear, tracker);
  est.run(10.0, 3);

  // Should stop well before exhausting the 10-second time budget.
  BOOST_CHECK_LT(simulatedTime, 1.0L);
  const Equation& eq = tracker->getEquation();
  const long double estSlope = eq.getCoeffs()[1];
  const long double relErr = std::fabs(estSlope - kSlope) / kSlope;
  BOOST_CHECK_LE(relErr, 1.0e-3L);
}

BOOST_AUTO_TEST_CASE(test_estimator_stops_early_quad) {
  boost::shared_ptr<TrackWithEqn> tracker(new Tracker<QuadEquation>());
  long double simulatedTime = 0.0L;
  const long double kQuad = 2.5e-8L;
  const long double kLin = 1.0e-6L;
  const long double kConst = 5.0e-5L;

  TestFunction syntheticQuad = [&](long double size) -> long double {
    const long double t = kConst + kLin * size + kQuad * size * size;
    simulatedTime += t;
    return t;
  };

  Estimator est(syntheticQuad, tracker);
  est.run(10.0, 3);

  // Should stop well before exhausting the 10-second time budget.
  BOOST_CHECK_LT(simulatedTime, 1.0L);
  const Equation& eq = tracker->getEquation();
  const long double estQuad = eq.getCoeffs()[2];
  const long double relErr = std::fabs(estQuad - kQuad) / kQuad;
  BOOST_CHECK_LE(relErr, 1.0e-3L);
}

BOOST_AUTO_TEST_CASE(test_estimator_stops_early_noisy_and_respects_budget) {
  // Deterministic pseudo-noise (+/-0.5%) with periodic +30% spikes.
  {
    boost::shared_ptr<TrackWithEqn> tracker(new Tracker<LinearEquation>());
    long double simulatedTime = 0.0L;
    int callIdx = 0;
    const long double kSlope = 2.0e-6L;

    TestFunction noisyLinear = [&](long double size) -> long double {
      ++callIdx;
      long double noise = 1.0L + 0.005L * ((callIdx % 2 == 0) ? 1.0L : -1.0L);
      if (callIdx % 7 == 0) {
        noise = 1.30L;  // OS preemption spike
      }
      const long double t = kSlope * size * noise;
      simulatedTime += t;
      return t;
    };

    Estimator est(noisyLinear, tracker);
    est.run(10.0, 3);

    BOOST_CHECK_LT(simulatedTime, 2.0L);
    const Equation& eq = tracker->getEquation();
    const long double estSlope = eq.getCoeffs()[1];
    const long double relErr = std::fabs(estSlope - kSlope) / kSlope;
    BOOST_CHECK_LE(relErr, 1.0e-2L);
  }

  // Passing precisionDigits = 0 disables early stopping and runs until budget.
  {
    boost::shared_ptr<TrackWithEqn> tracker(new Tracker<LinearEquation>());
    long double simulatedTime = 0.0L;
    TestFunction exactLinear = [&](long double size) -> long double {
      const long double t = 1.0e-6L * size;
      simulatedTime += t;
      return t;
    };

    Estimator est(exactLinear, tracker);
    est.run(0.05, 0);

    BOOST_CHECK_GE(simulatedTime, 0.05L);
  }
}

BOOST_AUTO_TEST_CASE(test_equation_prints_achieved_precision) {
  // Exact function targeting 6 digits prints 6 significant digits.
  {
    boost::shared_ptr<TrackWithEqn> tracker(new Tracker<BigOLinearEquation>());
    TestFunction exactLinear = [](long double size) -> long double {
      return 1.234567e-6L * size;
    };

    Estimator est(exactLinear, tracker);
    est.run(5.0, 6);

    BOOST_CHECK_EQUAL(est.getAchievedPrecisionDigits(), 6u);
    const Equation& eq = tracker->getEquation();
    BOOST_CHECK_EQUAL(eq.getPrecisionDigits(), 6u);

    std::ostringstream oss;
    oss << eq;
    BOOST_CHECK_EQUAL(oss.str(), "1.23457e-06*n");
  }

  // Formatting respects achieved precision in both default and scientific modes
  // and restores stream precision afterward.
  {
    BigOQuadEquation eq;
    eq.getCoeffs()[0] = 6.012345e-9L;
    eq.setPrecisionDigits(4);

    std::ostringstream ossDefault;
    ossDefault << eq;
    BOOST_CHECK_EQUAL(ossDefault.str(), "6.012e-09*n^2");
    BOOST_CHECK_EQUAL(ossDefault.precision(), 6);

    std::ostringstream ossSci;
    ossSci << std::scientific << eq;
    BOOST_CHECK_EQUAL(ossSci.str(), "6.012e-09*n^2");
    BOOST_CHECK_EQUAL(ossSci.precision(), 6);
  }

  // Noisy function that hits time budget reports actual achieved digits (< 6).
  {
    boost::shared_ptr<TrackWithEqn> tracker(new Tracker<BigOLinearEquation>());
    int callIdx = 0;
    TestFunction noisyLinear = [&](long double size) -> long double {
      ++callIdx;
      const int bucket = ((callIdx * 7) % 5) - 2;  // -2, -1, 0, 1, 2
      const long double noise = 1.0L + 0.01L * bucket;
      return 1.234567e-6L * size * noise;
    };

    Estimator est(noisyLinear, tracker);
    est.run(0.05, 6);

    const unsigned int achieved = est.getAchievedPrecisionDigits();
    BOOST_CHECK_GE(achieved, 1u);
    BOOST_CHECK_LT(achieved, 6u);
    BOOST_CHECK_EQUAL(tracker->getEquation().getPrecisionDigits(), achieved);
  }
}

BOOST_AUTO_TEST_CASE(test_perf_registry_isolation) {
  PerfRegistry regA;
  PerfRegistry regB;

  BOOST_CHECK_EQUAL(regA.registerAlg<BigOLinearEquation>("alg_x"), 0);
  BOOST_CHECK_EQUAL(regA.registerAlg<BigOLinearEquation>("alg_x"), -1);
  BOOST_CHECK_EQUAL(regB.registerAlg<BigOLinearEquation>("alg_x"), 0);

  regA.exercise(
      "alg_x", [](long double n) -> long double { return 1.0e-6L * n; }, 1.0, 4);
  regB.exercise(
      "alg_x", [](long double n) -> long double { return 5.0e-6L * n; }, 1.0, 4);

  const double predA = regA.predicted("alg_x", 1000.0, 1);
  const double predB = regB.predicted("alg_x", 1000.0, 1);
  BOOST_CHECK_CLOSE(predA, 1.0e-3, 1.0);
  BOOST_CHECK_CLOSE(predB, 5.0e-3, 1.0);

  // Neither registry leaks into the process-wide default registry.
  BOOST_CHECK(Perf::getEquation("alg_x") == nullptr);

  // Scoped Perf bound to regA updates only regA.
  {
    Perf scoped(regA, "alg_x", 100.0, 1);
    BOOST_CHECK(scoped);
    BOOST_CHECK(std::isfinite(scoped.predicted()));
  }
  BOOST_CHECK(Perf::getEquation("alg_x") == nullptr);
}

BOOST_AUTO_TEST_SUITE_END()
