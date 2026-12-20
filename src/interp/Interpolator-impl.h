#ifndef NTRP_INTERP_INTERPOLATOR_H
#error "Do not include this file. This is used internally by Interepolator.h"
#endif

/**
 * @file Interpolator-impl.h Implementation of interp::Interpolator::intepolate
 * and sparseInterpolateStage.
 */

#include "complexity/AlgEnum.h"
#include "complexity/PerfRegistry.h"
#include "eval/UnivEvaluator.h"
#include "eval/util/InstructionMaxDegree.h"
#include "math/util/modular-x86.h"
#include "math/util/random.h"
#include "math/vandermonde/QuadSolver.h"
#include "util/SmartAssert.h"
#include "util/Timer.h"

#include <algorithm>
#include <atomic>
#include <boost/timer/timer.hpp>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <limits>
#include <random>
#include <vector>

#define LOG_MODULE ::logging::LogModuleEnum::INTERPOLATOR

namespace interp {

namespace detail {
/**
 * @brief Check if given polynomial matches evaluator at n random eval points.
 * @param[in] verifyCount evaluate evaluator and polynomial at that many points
 *            and compare results. If single mismatch occurs returns false
 * @param[in] ppol partial polynomial to evaluate
 * @param[in] evaluator black box representing polynomial
 * @return false if blackbox mismatches polynomial
 */
template <typename F, typename E, typename Rng>
bool validatePolynomial(
    unsigned int verifyCount,
    boost::shared_ptr<algebra::PartialPolynomial<F> const> ppol, E& evaluator,
    Rng& rng) {
  int nVars = ppol->getTotalNumberOfVariables();
  std::vector<F> evalPoints(nVars);
  for (unsigned int i = 0; i < verifyCount; ++i) {
    for (int j = 0; j < nVars; ++j) {
      evalPoints[j] = ppol->getFixedVal(j);
      // evalPoints[j].setTo(math::primes[j]);
      LTRC_ << "Fixed evaluation point " << j << ". "
            << evaluator.getAnnotation().getDataName(j) << " = "
            << evalPoints[j];
    }
    boost::shared_ptr<algebra::Polynomial<F> const> mpol =
        ppol->getPolynomial();
    int mNVars = mpol->getNumberOfVariables();
    for (int j = 0; j < mNVars; ++j) {
      int idx = ppol->getVarIdx(j);
      evalPoints[idx].invertableRandom(rng);
      LTRC_ << "Random evaluation point " << idx << ". "
            << evaluator.getAnnotation().getDataName(idx) << " = "
            << evalPoints[idx];
    }
    F polVal = (*ppol)(evalPoints.data());
    F evalVal = evaluator(evalPoints.data());
    LTRC_ << "Evaluated pol==" << polVal << " bbox==" << evalVal;
    if (polVal != evalVal) {
      LERR_ << "Did not match Black box polVal=" << polVal
            << " evalVal=" << evalVal;
      return false;
    }
  }
  return true;
}
}  // namespace detail

template <typename F>
double Interpolator<F>::calibrateParallelSpeedup() {
  const unsigned int numThreads = pool_.size();
  if (numThreads <= 1u) {
    parallelSpeedup_ = 1.0;
    return parallelSpeedup_;
  }

  // Pick a calibration matrix size targeting ~1.5 ms per QuadSolver solve so
  // the calibration finishes in ~40-60 ms while saturating all cores/SMT units.
  unsigned int sz = 512u;
  if (const complexity::Equation* eq =
          perfRegistry_
              ? perfRegistry_->getEquation(
                    complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE)
              : nullptr) {
    const double t256 = eq->evaluateAt(256.0);
    if (std::isfinite(t256) && t256 > 0.0) {
      const double scaled = 256.0 * std::sqrt(0.0015 / t256);
      if (std::isfinite(scaled)) {
        sz = static_cast<unsigned int>(std::clamp(scaled, 128.0, 2048.0));
      }
    }
  }
  const double maxDistinct =
      std::min<double>(2048.0, std::max<double>(16.0, F::getSize() - 1.0));
  sz = std::min(sz, static_cast<unsigned int>(maxDistinct));
  if (sz < 16u) {
    parallelSpeedup_ = 1.0;
    return parallelSpeedup_;
  }

  boost::scoped_array<F> entries(new F[sz]);
  entries[0].template setTo<1>();
  for (unsigned int i = 1; i < sz; ++i) {
    entries[i] = entries[i - 1] + entries[0];
  }

  util::ThreadPool seqPool(1u);
  math::vandermonde::QuadSolver<F> solver(sz, entries.get(), &seqPool);
  boost::scoped_array<F> seqOut(new F[sz]);

  // Warmup caches & worker pool threads.
  solver.solveTranspose(entries.get(), seqOut.get());
  pool_.parallelRun(numThreads, [&](unsigned int) {
    boost::scoped_array<F> warmOut(new F[sz]);
    solver.solveTranspose(entries.get(), warmOut.get());
  });

  // Measure 1-thread per-solve time (run at least 4 reps and >= 15 ms).
  unsigned int seqReps = 0u;
  double seqElapsed = 0.0;
  const auto seqStart = std::chrono::steady_clock::now();
  while (seqReps < 4u || (seqElapsed < 0.015 && seqReps < 32u)) {
    solver.solveTranspose(entries.get(), seqOut.get());
    ++seqReps;
    seqElapsed = std::chrono::duration<double>(
                     std::chrono::steady_clock::now() - seqStart)
                     .count();
  }
  const double tPerSolve1 = seqElapsed / static_cast<double>(seqReps);

  // Measure full-pool batch throughput (Option 1 pattern: independent solves
  // grabbed dynamically across all pool_ threads, at least 15 ms total).
  const unsigned int batchPerWave = numThreads * 4u;
  unsigned int totalParSolves = 0u;
  double parElapsed = 0.0;
  const auto parStart = std::chrono::steady_clock::now();
  while (totalParSolves == 0u ||
         (parElapsed < 0.015 && totalParSolves < numThreads * 64u)) {
    std::atomic<unsigned int> nextTask(0u);
    pool_.parallelRun(numThreads, [&](unsigned int) {
      boost::scoped_array<F> localOut(new F[sz]);
      for (;;) {
        const unsigned int idx =
            nextTask.fetch_add(1u, std::memory_order_relaxed);
        if (idx >= batchPerWave) {
          break;
        }
        solver.solveTranspose(entries.get(), localOut.get());
      }
    });
    totalParSolves += batchPerWave;
    parElapsed = std::chrono::duration<double>(
                     std::chrono::steady_clock::now() - parStart)
                     .count();
  }

  if (parElapsed > 0.0 && tPerSolve1 > 0.0) {
    const double tPerSolvePar = parElapsed / static_cast<double>(totalParSolves);
    parallelSpeedup_ = std::clamp(tPerSolve1 / tPerSolvePar, 1.0,
                                  static_cast<double>(numThreads));
  } else {
    parallelSpeedup_ = 1.0;
  }
  return parallelSpeedup_;
}

template <typename F>
double Interpolator<F>::predictParallelWallTime(double singleThreadTotalTime,
                                                unsigned int nTasks,
                                                bool isQuad) const {
  if (!std::isfinite(singleThreadTotalTime) || singleThreadTotalTime <= 0.0 ||
      nTasks == 0u || pool_.size() <= 1u) {
    return singleThreadTotalTime;
  }

  const unsigned int T = pool_.size();
  const double S = std::clamp(parallelSpeedup_, 1.0, static_cast<double>(T));

  // Single-task phase: Option 1 stays on 1 thread, while Option 2 (QuadSolver)
  // or Option 3 (FFTSolver) intra-solver parallelism accelerates the solve.
  if (nTasks == 1u) {
    const double intraSpeedup =
        std::max(1.0, S * (isQuad ? 0.70 : 0.35));
    return singleThreadTotalTime / intraSpeedup;
  }

  // Multi-task batch (Option 1): full waves of T tasks run at calibrated
  // throughput S; any partial tail wave of rem < T tasks scales along the
  // smooth saturation curve passing through (1, 1) and (T, S).
  const double tOne = singleThreadTotalTime / static_cast<double>(nTasks);
  const unsigned int fullWaves = nTasks / T;
  const unsigned int rem = nTasks % T;

  double wallTime =
      static_cast<double>(fullWaves * T) * tOne / S;
  if (rem > 0u) {
    const double alpha =
        (static_cast<double>(T) / S - 1.0) / static_cast<double>(T - 1u);
    wallTime += tOne * (1.0 + alpha * static_cast<double>(rem - 1u));
  }
  return wallTime;
}

template <typename F>
template <typename E>
boost::shared_ptr<algebra::Polynomial<F> const> Interpolator<F>::interpolate(
    E& evaluator, boost::shared_ptr<algebra::PartialPolynomial<F> > ppol) {
  int nVars = evaluator.getNumberOfVariables();

  if (nVars < 1) {
    LAPP2_ << "Got constant polynomial ...";
    boost::shared_ptr<algebra::Polynomial<F> > constPol(
        new algebra::Polynomial<F>(std::vector<std::string>(), 1));
    constPol->setCoeff(0, evaluator(NULL));
    return constPol;
  }

  // Get an upper bound on maximum degree of  each variable
  eval::InstructionMaxDegree maxDegree(nVars, evaluator.getDataSize());
  evaluator.traceWith(maxDegree);

  const unsigned int* varMaxDegrees = maxDegree.get();
  LAPP_ << "Estimated Max degree bounds for " << nVars << " variable(s)";
  long double maxNTerms = 1.0;
  for (int i = 0; i < nVars; i++) {
    LAPP_ << std::setw(3) << std::right << (i + 1) << ". "
          << evaluator.getAnnotation().getDataName(i)
          << " <= " << varMaxDegrees[i];
    maxNTerms *= (varMaxDegrees[i] + 1);
  }
  LAPP_ << "Maximum number of terms is: " << maxNTerms;

  // Use prime non-zero points for evaluation; all vars are fixed at these
  // values except one during univariate interpolation.
  std::vector<F> evalPoints(nVars);
  for (int i = 0; i < nVars; ++i) {
    evalPoints[i].setTo(math::primes[i]);
    LDBG_ << "Random evaluation point " << i << ". "
          << evaluator.getAnnotation().getDataName(i) << " = " << evalPoints[i];
  }

  // Build a pool of partial polynomials which can be merged to larger ones
  typedef boost::shared_ptr<algebra::PartialPolynomial<F> >
      PartialPolynomialPtr;

  if (nVars == 1) {                 // Perform univariate interpolation
    std::vector<int> varIdx(1, 0);  // univariate
    LAPP2_ << "Single variable, newton interpolating ...";
    std::mt19937_64 univRng(math::deriveSeed(randomSeed_, 0u));
    PartialPolynomialPtr univPartialPol(new algebra::PartialPolynomial<F>(
        nVars,              // Total number of variables
        evalPoints.data(),  // Values to which variables have been fixed
        varIdx,             // Variable indices composing this polynomial
        newtonInterpolateUnivariateEvaluator<F>(
            varMaxDegrees[0], evaluator.getAnnotation().getDataName(0),
            evaluator, univRng)));

    LAPP2_ << "Verifying stage " << verifyStage_ << " time(s)...";
    std::mt19937_64 verifyRng(
        math::deriveSeed(randomSeed_, UINT64_C(0x100000000)));
    if (!detail::validatePolynomial<F, E>(verifyStage_, univPartialPol,
                                          evaluator, verifyRng)) {
      throw std::runtime_error(
          "Intermediate polynomial did not match black box");
    }

    return univPartialPol->getPolynomial();
  }

  typedef std::multiset<boost::shared_ptr<algebra::PartialPolynomial<F> >,
                        typename algebra::PartialPolynomial<F>::PtrOrder>
      PartialPolynomialSet;

  PartialPolynomialSet polPool(polOrderSortBy_);
  if (ppol) {  // Add passed in partial polynomial to the pool
    polPool.insert(ppol);
  }

  boost::timer::cpu_timer tm;
  int maxTotalDegree = 0;
  maxNTerms = 1.0;

  // Pre-initialize primitive root tables on the main thread before any
  // parallel stage starts.
  (void)F::getPrimRoots();
  (void)F::getPrimRootInvs();

  // Interpolate each variable independently as a univariate polynomial.
  // Each task constructs its own UnivEvaluator scratch buffer and per-variable
  // std::mt19937_64 seeded from (randomSeed_, i), so parallel and sequential
  // runs evaluate identical points with zero RNG lock contention.
  std::vector<PartialPolynomialPtr> univPols(nVars);
  std::vector<double> univWallSecs(nVars, 0.0);
  if (pool_.size() > 1u && nVars > 1) {
    pool_.parallelFor(0u, static_cast<unsigned int>(nVars), [&](unsigned int i) {
      boost::timer::cpu_timer localTm;
      std::mt19937_64 localRng(
          math::deriveSeed(randomSeed_, static_cast<uint64_t>(i)));
      eval::UnivEvaluator<F> ue(evaluator, static_cast<int>(i),
                                evalPoints.data());
      std::vector<int> varIdx(1, static_cast<int>(i));
      univPols[i].reset(new algebra::PartialPolynomial<F>(
          nVars, evalPoints.data(), varIdx,
          newtonInterpolateUnivariateEvaluator<F>(
              varMaxDegrees[i],
              evaluator.getAnnotation().getDataName(static_cast<int>(i)), ue,
              localRng)));
      univWallSecs[i] = localTm.elapsed().wall / 1.0e9;
    });
  } else {
    for (int i = 0; i < nVars; ++i) {
      tm.start();
      std::mt19937_64 localRng(
          math::deriveSeed(randomSeed_, static_cast<uint64_t>(i)));
      eval::UnivEvaluator<F> ue(evaluator, i, evalPoints.data());
      std::vector<int> varIdx(1, i);
      univPols[i].reset(new algebra::PartialPolynomial<F>(
          nVars, evalPoints.data(), varIdx,
          newtonInterpolateUnivariateEvaluator<F>(
              varMaxDegrees[i], evaluator.getAnnotation().getDataName(i), ue,
              localRng)));
      univWallSecs[i] = tm.elapsed().wall / 1.0e9;
    }
  }

  for (int i = 0; i < nVars; ++i) {
    PartialPolynomialPtr& univPartialPol = univPols[i];
    LAPP1_ << "Interpolating variable " << (i + 1) << ". "
           << evaluator.getAnnotation().getDataName(i);
    LTRC_ << "  got polynomial " << *(univPartialPol->getPolynomial());
    maxTotalDegree += univPartialPol->getPolynomial()->getMaxDegree(0);
    maxNTerms *= (univPartialPol->getPolynomial()->getMaxDegree(0) -
                  univPartialPol->getPolynomial()->getMinDegree(0) + 1);
    LAPP1_ << "  Max Deg = " << univPartialPol->getPolynomial()->getMaxDegree(0)
           << ", Min Deg = " << univPartialPol->getPolynomial()->getMinDegree(0)
           << ", nTerms  = "
           << univPartialPol->getPolynomial()->getNumberOfTerms()
           << " time taken: " << univWallSecs[i];

    LAPP2_ << "Verifying stage " << verifyStage_ << " time(s)...";
    std::mt19937_64 verifyRng(math::deriveSeed(
        randomSeed_, UINT64_C(0x100000000) + static_cast<uint64_t>(i)));
    if (!detail::validatePolynomial<F, E>(verifyStage_, univPartialPol,
                                          evaluator, verifyRng)) {
      throw std::runtime_error(
          "Intermediate polynomial did not match black box");
    }

    polPool.insert(
        univPartialPol);  // Add it to the pool of partial polynomials
  }
  LAPP_ << "Maximum total degree: " << maxTotalDegree;
  LAPP_ << "Maximum number of terms: " << maxNTerms;

  ASSERT1(polPool.size() > 0)
  (polPool.size())
      .msg("By now there should have been at least one polynomial in the pool");

  uint64_t mergeStageIdx = 0;
  while (polPool.size() > 1) {  // Pool has more than one polynomial in it.
    LAPP1_ << "The following " << polPool.size()
           << " polynomials are in the pool ...";
    typename PartialPolynomialSet::const_iterator it = polPool.begin();
    for (; it != polPool.end(); ++it) {
      const algebra::PartialPolynomial<F>& ppol = *(*it);
      const algebra::Polynomial<F>& pol = *(ppol.getPolynomial());
      std::ostringstream ss;
      for (unsigned int i = 0; i < pol.getNumberOfVariables(); ++i) {
        if (i) ss << ",";
        ss << pol.getVarName(i);
      }
      LAPP1_ << "  [" << ss.str() << "]. " << pol.getNumberOfTerms()
             << " terms "
             << " tot deg " << pol.getTotDegree();
      // << " min tot deg " << pol.getMinTotalDegree();
      // LAPP1_ << p;
    }

    PartialPolynomialPtr polA = *(polPool.begin());
    polPool.erase(polPool.begin());

    PartialPolynomialPtr polB = *(polPool.begin());
    polPool.erase(polPool.begin());

    LAPP1_ << "Removed and merging two polynomials "
           << polA->getPolynomial()->getShortName() << " and "
           << polB->getPolynomial()->getShortName() << ". max size: "
           << polA->getPolynomial()->getNumberOfTerms() *
                  polB->getPolynomial()->getNumberOfTerms()
           << " ...";

    PartialPolynomialPtr merged =
        sparseInterpolateStage(evaluator, *polA, *polB);

    int nTerms = merged->getPolynomial()->getNumberOfTerms();
    long double prob = static_cast<long double>(maxTotalDegree) * nTerms *
                       (nTerms - 1) / (2 * (F::getSize() - 1));

    if (prob > 0.1) {
      LWRN_ << "Bound on probability of error is "
            << ((prob > 1.0) ? 1.0 : prob);
    } else {
      LAPP_ << "Bound on probability of error is " << prob;
    }

    LAPP2_ << "Verifying stage " << verifyStage_ << " time(s)...";
    std::mt19937_64 stageVerifyRng(
        math::deriveSeed(randomSeed_, UINT64_C(0x200000000) + mergeStageIdx++));
    if (!detail::validatePolynomial<F, E>(verifyStage_, merged, evaluator,
                                          stageVerifyRng)) {
      throw std::runtime_error(
          "Intermediate polynomial did not match black box");
    }

    LAPP2_ << "Polynomial matched black box ... adding to the pool";
    polPool.insert(merged);
  }
  PartialPolynomialPtr pol = *(polPool.begin());
  LAPP2_ << "Verifying final " << verifyFinal_ << " time(s)...";
  std::mt19937_64 finalVerifyRng(
      math::deriveSeed(randomSeed_, UINT64_C(0x300000000)));
  if (!detail::validatePolynomial<F, E>(verifyFinal_, pol, evaluator,
                                        finalVerifyRng)) {
    throw std::runtime_error("Final polynomial did not match black box");
  }
  return pol->getPolynomial();
}

template <typename F>
void Interpolator<F>::predictStageTiming(int nTermsA, int nTermsB) const {
  const unsigned int nSolvesAPred =
      (nTermsB > 1) ? static_cast<unsigned int>(nTermsB - 1) : 0u;
  const unsigned int nSolvesBPred =
      (nTermsA > 0) ? static_cast<unsigned int>(nTermsA) : 0u;
  const bool isParallel = pool_.size() > 1u;

  auto predictSeq = [&](const std::string& alg, double size, int nTimes) {
    return perfRegistry_ ? perfRegistry_->predicted(alg, size, nTimes)
                         : std::numeric_limits<double>::quiet_NaN();
  };
  auto lookupEqn = [&](const std::string& alg) -> const complexity::Equation* {
    return perfRegistry_ ? perfRegistry_->getEquation(alg) : nullptr;
  };

  const char* firstAlgCStr = vf_->getAlgName(nTermsA, nTermsB - 1);
  const std::string firstAlgName = firstAlgCStr ? firstAlgCStr : "";
  const bool firstIsQuad =
      (firstAlgName == complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE);
  const std::string firstSetupName =
      firstIsQuad ? complexity::AlgEnum::VAL_OF_VAND_QUAD_SETUP
                  : complexity::AlgEnum::VAL_OF_VAND_FFT_SETUP;
  const double firstSolveSeq = predictSeq(firstAlgName, nTermsA, nTermsB - 1);
  const double firstSetupSeq = predictSeq(firstSetupName, nTermsA, 1);
  const double firstSetupPar =
      predictParallelWallTime(firstSetupSeq, 1u, firstIsQuad);
  const double firstSolvePar =
      predictParallelWallTime(firstSolveSeq, nSolvesAPred, firstIsQuad);
  const double firstAlgSeq =
      firstSolveSeq + (std::isfinite(firstSetupSeq) ? firstSetupSeq : 0.0);
  const double firstAlgTime =
      firstSolvePar + (std::isfinite(firstSetupPar) ? firstSetupPar : 0.0);

  LAPP1_ << "  Will be solving " << std::right << (nTermsB - 1)
         << " vand systems of size " << nTermsA << " x " << nTermsA
         << " with alg " << firstAlgName;
  if (isParallel) {
    LAPP1_ << "    predicted time " << firstAlgTime << " (1-thread: "
           << firstAlgSeq << ")";
  } else {
    LAPP1_ << "    predicted time " << firstAlgTime;
  }
  const complexity::Equation* eqn = lookupEqn(firstAlgName);
  if (eqn) {
    LAPP1_ << "    equation " << *eqn;
  }

  const char* secondAlgCStr = vf_->getAlgName(nTermsB, nTermsA);
  const std::string secondAlgName = secondAlgCStr ? secondAlgCStr : "";
  const bool secondIsQuad =
      (secondAlgName == complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE);
  const std::string secondSetupName =
      secondIsQuad ? complexity::AlgEnum::VAL_OF_VAND_QUAD_SETUP
                   : complexity::AlgEnum::VAL_OF_VAND_FFT_SETUP;
  const double secondSolveSeq = predictSeq(secondAlgName, nTermsB, nTermsA);
  const double secondSetupSeq = predictSeq(secondSetupName, nTermsB, 1);
  const double secondSetupPar =
      predictParallelWallTime(secondSetupSeq, 1u, secondIsQuad);
  const double secondSolvePar =
      predictParallelWallTime(secondSolveSeq, nSolvesBPred, secondIsQuad);
  const double secondAlgSeq =
      secondSolveSeq + (std::isfinite(secondSetupSeq) ? secondSetupSeq : 0.0);
  const double secondAlgTime =
      secondSolvePar + (std::isfinite(secondSetupPar) ? secondSetupPar : 0.0);

  LAPP1_ << "  and " << nTermsA << " of size " << nTermsB << " x " << nTermsB
         << " vand systems, with alg " << secondAlgName;
  if (isParallel) {
    LAPP1_ << "    predicted time " << secondAlgTime << " (1-thread: "
           << secondAlgSeq << ")";
  } else {
    LAPP1_ << "    predicted time " << secondAlgTime;
  }
  eqn = lookupEqn(secondAlgName);
  if (eqn) {
    LAPP1_ << "    equation " << *eqn;
  }

  // Phase 1 performs nTermsA black-box evaluations per solve across all
  // (nTermsB - 1) solves concurrently on pool_.
  const uint64_t totalEvals =
      static_cast<uint64_t>(nTermsA) * static_cast<uint64_t>(nSolvesAPred);
  const double evalSeq =
      predictSeq(complexity::AlgEnum::VAL_OF_EVAL, nTermsA, nTermsB - 1);
  const double evalTime = predictParallelWallTime(evalSeq, nSolvesAPred, true);

  if (isParallel) {
    LAPP1_ << "  Will be evaluating black box " << totalEvals
           << " times, predicted time " << evalTime << " (1-thread: " << evalSeq
           << ")";
  } else {
    LAPP1_ << "  Will be evaluating black box " << totalEvals
           << " times, predicted time " << evalTime;
  }
  eqn = lookupEqn(complexity::AlgEnum::VAL_OF_EVAL);
  if (eqn) {
    LAPP1_ << "    equation " << *eqn;
  }

  if (isParallel) {
    LAPP1_ << "Total predicted time for the stage "
           << (firstAlgTime + secondAlgTime + evalTime) << " (1-thread: "
           << (firstAlgSeq + secondAlgSeq + evalSeq) << ")";
  } else {
    LAPP1_ << "Total predicted time for the stage "
           << (firstAlgTime + secondAlgTime + evalTime);
  }
}

template <typename F>
void Interpolator<F>::logMergeInputs(
    const algebra::PartialPolynomial<F>& ppolA,
    const algebra::PartialPolynomial<F>& ppolB) const {
  const algebra::Polynomial<F>& polA = *(ppolA.getPolynomial());
  const algebra::Polynomial<F>& polB = *(ppolB.getPolynomial());
  const int nVarsA = polA.getNumberOfVariables();
  const int nVarsB = polB.getNumberOfVariables();

  std::ostringstream polAIdxStr;
  for (int i = 0; i < nVarsA; ++i) {
    if (i) polAIdxStr << ",";
    polAIdxStr << ppolA.getVarIdx(i);
  }
  std::ostringstream polBIdxStr;
  for (int i = 0; i < nVarsB; ++i) {
    if (i) polBIdxStr << ",";
    polBIdxStr << ppolB.getVarIdx(i);
  }

  LAPP1_ << "  polA terms: " << polA.getNumberOfTerms() << " variables: ("
         << nVarsA << "): [" << polA.getShortName() << "]";
  LAPP2_ << "     indexes: [" << polAIdxStr.str() << "]";
  LAPP1_ << "  polB terms: " << polB.getNumberOfTerms() << " variables: ("
         << nVarsB << "): [" << polB.getShortName() << "]";
  LAPP2_ << "     indexes: [" << polBIdxStr.str() << "]";
}

template <typename F>
typename Interpolator<F>::StageEntries Interpolator<F>::buildVandermondeEntries(
    int nVars, const algebra::PartialPolynomial<F>& ppolA,
    const algebra::PartialPolynomial<F>& ppolB) const {
  const algebra::Polynomial<F>& polA = *(ppolA.getPolynomial());
  const algebra::Polynomial<F>& polB = *(ppolB.getPolynomial());
  const int nTermsA = polA.getNumberOfTerms();
  const int nTermsB = polB.getNumberOfTerms();
  const int nVarsA = polA.getNumberOfVariables();
  const int nVarsB = polB.getNumberOfVariables();

  StageEntries entries;

  // Exact-sized table (nTermsB x nVarsB) holding powers of polB's variables:
  // valsB[tB * nVarsB + j] = base[j]^(tB + 1).
  const size_t valsBSize =
      static_cast<size_t>(nTermsB) * static_cast<size_t>(nVarsB);
  LDBG_ << "Allocating memory for " << valsBSize << " field elements";
  entries.valsB.resize(valsBSize);
  if (nTermsB > 0) {
    for (int j = 0; j < nVarsB; ++j) {
      entries.valsB[static_cast<size_t>(j)] =
          ppolA.getFixedVal(ppolB.getVarIdx(j));
    }
    for (int tB = 1; tB < nTermsB; ++tB) {
      const F* prevRow =
          entries.valsB.data() + static_cast<size_t>(tB - 1) * nVarsB;
      F* curRow = entries.valsB.data() + static_cast<size_t>(tB) * nVarsB;
      for (int j = 0; j < nVarsB; ++j) {
        curRow[j] = prevRow[j] * entries.valsB[static_cast<size_t>(j)];
      }
    }
  }

  // Vandermonde matrix entries and their inverses for polB.
  LDBG_ << "Allocating memory for " << (static_cast<size_t>(nTermsB) * 2u)
        << " Vandermonde Matrix Entries";
  entries.vanEntrySetB.resize(nTermsB);
  entries.vanEntryInvSetB.resize(nTermsB);
  for (int tB = 0; tB < nTermsB; ++tB) {
    entries.vanEntrySetB[tB] = polB.monValue(tB, entries.valsB.data());
    entries.vanEntryInvSetB[tB] = entries.vanEntrySetB[tB].getInverse();
  }

  // Vandermonde matrix entries and their inverses for polA (prime base points).
  entries.valsA.resize(nVarsA);
  for (int i = 0; i < nVarsA; ++i) {
    entries.valsA[i] = F(math::primes[nVars + i]);
  }
  LDBG_ << "Allocating memory for " << (static_cast<size_t>(nTermsA) * 2u)
        << " vandermonde matrix entries";
  entries.vanEntrySetA.resize(nTermsA);
  entries.vanEntryInvSetA.resize(nTermsA);
  for (int tA = 0; tA < nTermsA; ++tA) {
    entries.vanEntrySetA[tA] = polA.monValue(tA, entries.valsA.data());
    entries.vanEntryInvSetA[tA] = entries.vanEntrySetA[tA].getInverse();
  }

  // Snapshot fixed values and variable index mappings for lock-free workers.
  entries.fixedVals.resize(nVars);
  for (int i = 0; i < nVars; ++i) {
    entries.fixedVals[i] = ppolA.getFixedVal(i);
  }
  entries.varIdxA.resize(nVarsA);
  for (int i = 0; i < nVarsA; ++i) {
    entries.varIdxA[i] = ppolA.getVarIdx(i);
  }
  entries.varIdxB.resize(nVarsB);
  for (int j = 0; j < nVarsB; ++j) {
    entries.varIdxB[j] = ppolB.getVarIdx(j);
  }

  return entries;
}

template <typename F>
template <typename E>
std::vector<F> Interpolator<F>::solvePhaseA(E& evaluator,
                                            const algebra::Polynomial<F>& polA,
                                            int nTermsB,
                                            StageEntries& entries) {
  const int nVars = evaluator.getNumberOfVariables();
  const int nTermsA = polA.getNumberOfTerms();
  const int nVarsA = polA.getNumberOfVariables();
  const int nVarsB = static_cast<int>(entries.varIdxB.size());

  const size_t gridSize =
      static_cast<size_t>(nTermsA) * static_cast<size_t>(nTermsB);
  LDBG_ << "Allocating memory " << gridSize << " element coefficient grid";
  std::vector<F> coeffByB(gridSize);

  // Row 0 (tB == 0) is already known from the input polynomial polA.
  if (nTermsB > 0) {
    for (int tA = 0; tA < nTermsA; ++tA) {
      coeffByB[static_cast<size_t>(tA)] = polA.getCoeff(tA);
    }
  }

  LAPP1_ << "Building Vandermonde Solver of size " << nTermsA;
  boost::shared_ptr<math::vandermonde::Solver<F> > vSolverA = vf_->newSolver(
      nTermsA, entries.vanEntrySetA.data(), nTermsB - 1, &pool_);
  if (!vSolverA) {
    throw std::runtime_error(
        "Interpolator: failed to construct Phase-A Vandermonde solver");
  }

  // Solve (nTermsB - 1) independent nTermsA x nTermsA Vandermonde systems in
  // parallel; each tB writes a unit-stride row of coeffByB.
  const int nSolvesA = (nTermsB > 1) ? (nTermsB - 1) : 0;
  LAPP1_ << "  solving " << std::setw(5) << std::right << nSolvesA
         << " vandermonde systems of size " << nTermsA << "x" << nTermsA
         << " using "
         << std::min<unsigned int>(pool_.size(), nSolvesA > 0 ? nSolvesA : 1)
         << " thread(s)";
  if (nSolvesA > 0) {
    const int evalDataSize = evaluator.getDataSize();
    const unsigned int maxWorkersA = static_cast<unsigned int>(nSolvesA);
    const unsigned int activeWorkersA = std::min(pool_.size(), maxWorkersA);
    const int chunkB = static_cast<int>(std::max<unsigned int>(
        1u, std::min<unsigned int>(
                16u, static_cast<unsigned int>(nSolvesA) /
                         (activeWorkersA * 4u > 0u ? activeWorkersA * 4u : 1u))));
    std::atomic<int> nextTB(1);

    pool_.parallelRun(maxWorkersA, [&](unsigned int /*workerId*/) {
      std::vector<F> localPointSet(entries.fixedVals);
      std::vector<F> localEvalScratch(evalDataSize);
      std::vector<F> localVanValueSetA(nTermsA);
      std::vector<F> localVanCoeffSetA(nTermsA);

      for (;;) {
        const int tBStart = nextTB.fetch_add(chunkB, std::memory_order_relaxed);
        if (tBStart >= nTermsB) {
          break;
        }
        const int tBEnd = std::min(tBStart + chunkB, nTermsB);
        for (int tB = tBStart; tB < tBEnd; ++tB) {
          const F* valsBRow =
              entries.valsB.data() + static_cast<size_t>(tB) * nVarsB;
          for (int j = 0; j < nVarsB; ++j) {
            localPointSet[entries.varIdxB[j]] = valsBRow[j];
          }
          for (int i = 0; i < nVarsA; ++i) {
            localPointSet[entries.varIdxA[i]] = entries.valsA[i];
          }
          localVanValueSetA[0] =
              evaluator.eval(localPointSet.data(), localEvalScratch.data());
          for (int tA = 1; tA < nTermsA; ++tA) {
            for (int i = 0; i < nVarsA; ++i) {
              localPointSet[entries.varIdxA[i]] *= entries.valsA[i];
            }
            localVanValueSetA[tA] =
                evaluator.eval(localPointSet.data(), localEvalScratch.data());
          }
          vSolverA->solveTranspose(localVanValueSetA.data(),
                                   localVanCoeffSetA.data());
          F* outRow = coeffByB.data() + static_cast<size_t>(tB) * nTermsA;
          math::BulkOps<F>::mul(outRow, localVanCoeffSetA.data(),
                                entries.vanEntryInvSetA.data(),
                                static_cast<unsigned int>(nTermsA));
        }
      }
    });
  }

  // Release Phase-1-only buffers before allocating the transposed grid.
  entries.valsB.clear();
  entries.valsB.shrink_to_fit();
  entries.vanEntrySetA.clear();
  entries.vanEntrySetA.shrink_to_fit();
  entries.vanEntryInvSetA.clear();
  entries.vanEntryInvSetA.shrink_to_fit();
  (void)nVars;

  return coeffByB;
}

template <typename F>
std::vector<F> Interpolator<F>::transposeGrid(const std::vector<F>& coeffByB,
                                              int nTermsA, int nTermsB) {
  const size_t gridSize =
      static_cast<size_t>(nTermsA) * static_cast<size_t>(nTermsB);
  std::vector<F> coeffAGrid(gridSize);
  if (gridSize == 0) {
    return coeffAGrid;
  }

  constexpr int kTile = 32;
  const int nTileRowsB = (nTermsB + kTile - 1) / kTile;
  const int nTileColsA = (nTermsA + kTile - 1) / kTile;
  auto transposeTileCol = [&](unsigned int tileA) {
    const int a0 = static_cast<int>(tileA) * kTile;
    const int a1 = std::min(a0 + kTile, nTermsA);
    for (int tileB = 0; tileB < nTileRowsB; ++tileB) {
      const int b0 = tileB * kTile;
      const int b1 = std::min(b0 + kTile, nTermsB);
      for (int b = b0; b < b1; ++b) {
        const F* srcRow = coeffByB.data() + static_cast<size_t>(b) * nTermsA;
        for (int a = a0; a < a1; ++a) {
          coeffAGrid[static_cast<size_t>(a) * nTermsB + b] = srcRow[a];
        }
      }
    }
  };
  if (pool_.size() > 1u && gridSize >= 4096u && nTileColsA > 1) {
    pool_.parallelFor(0u, static_cast<unsigned int>(nTileColsA),
                      transposeTileCol);
  } else {
    for (unsigned int tileA = 0;
         tileA < static_cast<unsigned int>(nTileColsA); ++tileA) {
      transposeTileCol(tileA);
    }
  }
  return coeffAGrid;
}

template <typename F>
boost::shared_ptr<algebra::PartialPolynomial<F> >
Interpolator<F>::solvePhaseBAndAssemble(
    int nVars, const algebra::PartialPolynomial<F>& ppolA,
    const algebra::PartialPolynomial<F>& ppolB, const StageEntries& entries,
    std::vector<F>& coeffAGrid) {
  const algebra::Polynomial<F>& polA = *(ppolA.getPolynomial());
  const algebra::Polynomial<F>& polB = *(ppolB.getPolynomial());
  const int nTermsA = polA.getNumberOfTerms();
  const int nTermsB = polB.getNumberOfTerms();
  const int nVarsA = polA.getNumberOfVariables();
  const int nVarsB = polB.getNumberOfVariables();

  std::vector<std::string> varNames(nVarsA + nVarsB);
  std::vector<int> varIdx(nVarsA + nVarsB);
  int idx = 0;
  for (int ia = 0; ia < nVarsA; ++ia, ++idx) {
    varNames[idx] = polA.getVarName(ia);
    varIdx[idx] = ppolA.getVarIdx(ia);
  }
  for (int jb = 0; jb < nVarsB; ++jb, ++idx) {
    varNames[idx] = polB.getVarName(jb);
    varIdx[idx] = ppolB.getVarIdx(jb);
  }

  boost::shared_ptr<algebra::Polynomial<F> > pol(
      new algebra::Polynomial<F>(varNames, nTermsA * nTermsB));

  LAPP1_ << "Building Vandermonde Solver of size " << nTermsB;
  boost::shared_ptr<math::vandermonde::Solver<F> > vSolverB = vf_->newSolver(
      nTermsB, entries.vanEntrySetB.data(), nTermsA, &pool_);
  if (!vSolverB) {
    throw std::runtime_error(
        "Interpolator: failed to construct Phase-B Vandermonde solver");
  }

  LAPP1_ << "  solving " << std::setw(5) << std::right << nTermsA << " "
         << std::setw(4) << std::right << nTermsB << "x" << std::setw(4)
         << std::left << nTermsB << " vand systems using "
         << std::min<unsigned int>(pool_.size(), nTermsA > 0 ? nTermsA : 1)
         << " thread(s)";
  if (nTermsA > 0) {
    const unsigned int maxWorkersB = static_cast<unsigned int>(nTermsA);
    const unsigned int activeWorkersB = std::min(pool_.size(), maxWorkersB);
    const int chunkA = static_cast<int>(std::max<unsigned int>(
        1u, std::min<unsigned int>(
                16u, static_cast<unsigned int>(nTermsA) /
                         (activeWorkersB * 4u > 0u ? activeWorkersB * 4u : 1u))));
    std::atomic<int> nextTA(0);

    pool_.parallelRun(maxWorkersB, [&](unsigned int /*workerId*/) {
      std::vector<F> localVanCoeffSetB(nTermsB);
      for (;;) {
        const int tAStart = nextTA.fetch_add(chunkA, std::memory_order_relaxed);
        if (tAStart >= nTermsA) {
          break;
        }
        const int tAEnd = std::min(tAStart + chunkA, nTermsA);
        for (int tA = tAStart; tA < tAEnd; ++tA) {
          vSolverB->solveTranspose(
              coeffAGrid.data() + static_cast<size_t>(tA) * nTermsB,
              localVanCoeffSetB.data());
          math::BulkOps<F>::mulInPlace(localVanCoeffSetB.data(),
                                       entries.vanEntryInvSetB.data(),
                                       static_cast<unsigned int>(nTermsB));
          int t = tA * nTermsB;
          for (int tB = 0; tB < nTermsB; ++tB, ++t) {
            pol->setCoeff(t, localVanCoeffSetB[tB]);
            int varPos = 0;
            for (int ia = 0; ia < nVarsA; ++ia, ++varPos) {
              pol->setDegree(t, varPos, polA.getDegree(tA, ia));
            }
            for (int jb = 0; jb < nVarsB; ++jb, ++varPos) {
              pol->setDegree(t, varPos, polB.getDegree(tB, jb));
            }
          }
        }
      }
    });
  }
  coeffAGrid.clear();
  coeffAGrid.shrink_to_fit();
  pol->removeZeroTerms();

  return boost::shared_ptr<algebra::PartialPolynomial<F> >(
      new algebra::PartialPolynomial<F>(nVars, entries.fixedVals.data(), varIdx,
                                        pol));
}

template <typename F>
template <typename E>
boost::shared_ptr<algebra::PartialPolynomial<F> >
Interpolator<F>::sparseInterpolateStage(
    E& evaluator, const algebra::PartialPolynomial<F>& ppolA,
    const algebra::PartialPolynomial<F>& ppolB) {
  const algebra::Polynomial<F>& polA = *(ppolA.getPolynomial());
  const algebra::Polynomial<F>& polB = *(ppolB.getPolynomial());
  const int nVars = evaluator.getNumberOfVariables();
  const int nTermsA = polA.getNumberOfTerms();
  const int nTermsB = polB.getNumberOfTerms();

  boost::timer::cpu_timer tm;

  predictStageTiming(nTermsA, nTermsB);
  logMergeInputs(ppolA, ppolB);

  StageEntries entries = buildVandermondeEntries(nVars, ppolA, ppolB);
  std::vector<F> coeffByB = solvePhaseA(evaluator, polA, nTermsB, entries);
  std::vector<F> coeffAGrid = transposeGrid(coeffByB, nTermsA, nTermsB);
  // Release Phase 1 buffer before allocating the merged polynomial.
  coeffByB.clear();
  coeffByB.shrink_to_fit();

  LDBG_ << "  Done solving vandermonde systems for A";
  LDBG_ << "  Proceeding to get final coefficients of each polB";

  boost::shared_ptr<algebra::PartialPolynomial<F> > merged =
      solvePhaseBAndAssemble(nVars, ppolA, ppolB, entries, coeffAGrid);

  LAPP1_ << "  Merged polynomial ... "
         << " Tot Deg = " << merged->getPolynomial()->getTotDegree()
         << " nTerms  = " << merged->getPolynomial()->getNumberOfTerms()
         << " in " << (tm.elapsed().wall / 1.0e9) << " secs";

  return merged;
}

}  // namespace interp
#undef LOG_MODULE
