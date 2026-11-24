/**
 * @file Estimator.cpp Implementation of Estimator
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

#include "Estimator.h"

#include "math/Base.h"  // for uint64_t
#include "math/numeric/svd.h"
#include "util/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <vector>

#define LOG_MODULE ::logging::LogModuleEnum::COMPLEXITY

namespace complexity {

namespace {

// Minimum measurement duration in seconds to rise above timer/call overhead.
constexpr long double kMinMeasurementTime = 0.00003L;

// Growth factor while probing for an initial size above kMinMeasurementTime.
constexpr long double kInitialGrowFactor = 2.0L;

// Minimum number of rounds before trusting non-zero sample variance.
constexpr size_t kMinNoisyRounds = 6;

struct TrimmedStats {
  long double mean = 0.0L;
  long double relStdErr = std::numeric_limits<long double>::infinity();
};

// Computes an upper-tail-trimmed mean and its relative standard error to
// suppress one-sided OS scheduling / preemption spikes.
TrimmedStats computeTrimmedStats(const std::vector<long double>& samples) {
  TrimmedStats stats;
  const size_t n = samples.size();
  if (n == 0) {
    return stats;
  }

  std::vector<long double> sorted(samples);
  std::sort(sorted.begin(), sorted.end());

  // Trim bottom 10% and top 25% once enough samples exist.
  size_t lo = (n >= 10) ? (n / 10) : 0;
  size_t hi = (n >= 4) ? (n - n / 4) : n;
  if (hi <= lo) {
    lo = 0;
    hi = n;
  }

  const size_t count = hi - lo;
  long double sum = 0.0L;
  for (size_t i = lo; i < hi; ++i) {
    sum += sorted[i];
  }
  stats.mean = sum / static_cast<long double>(count);

  if (count >= 2 && stats.mean > 0.0L) {
    long double sqDiffSum = 0.0L;
    for (size_t i = lo; i < hi; ++i) {
      const long double d = sorted[i] - stats.mean;
      sqDiffSum += d * d;
    }
    const long double variance = sqDiffSum / static_cast<long double>(count - 1);
    const long double stdErr =
        std::sqrt(variance / static_cast<long double>(count));
    stats.relStdErr = stdErr / stats.mean;
  } else if (count >= 2) {
    stats.relStdErr = 0.0L;
  }
  return stats;
}

// Fits equation coefficients via SVD for the given (size, time) pairs.
void fitCoefficients(const Equation& eq,
                     const std::vector<long double>& sizes,
                     const std::vector<long double>& times,
                     std::vector<long double>* coeffs) {
  const int m = static_cast<int>(sizes.size());
  const int nTerms = eq.getNTerms();
  coeffs->assign(nTerms, 0.0L);
  if (m < nTerms) {
    return;
  }

  std::vector<long double> matrixData(static_cast<size_t>(m) * nTerms, 0.0L);
  std::vector<long double*> rows(static_cast<size_t>(m));
  std::vector<long double> rhs(times.begin(), times.end());
  for (int i = 0; i < m; ++i) {
    rows[i] = matrixData.data() + static_cast<size_t>(i) * nTerms;
    eq.evaluateTermsAt(sizes[i], rows[i]);
  }
  math::numeric::solveViaSVD(rows.data(), coeffs->data(), rhs.data(), m,
                             nTerms);
}

unsigned int computeAchievedDigits(long double relErr, unsigned int maxDigits) {
  const unsigned int cap = (maxDigits > 0) ? maxDigits : 6;
  if (!std::isfinite(relErr)) {
    return 1;
  }
  if (relErr <= 0.0L) {
    return cap;
  }
  const long double rawDigits = -std::log10(relErr) + 1.0e-9L;
  if (rawDigits < 1.0L) {
    return 1;
  }
  const unsigned int digits =
      static_cast<unsigned int>(std::floor(rawDigits));
  return std::min(digits, cap);
}

}  // anonymous namespace

void Estimator::run(double maxRunTime, unsigned int precisionDigits) {
  achievedPrecisionDigits_ = 0;
  LDBG_ << "Estimating for up to " << maxRunTime
        << " seconds (precisionDigits=" << precisionDigits << ")";
  if (!tracker_) {
    LWRN_ << "Tracker is not set!";
    return;
  }
  if (maxRunTime <= 0.0) {
    LWRN_ << "Was not able to get accurate estimate in " << maxRunTime
          << " secs.";
    return;
  }

  const Equation& eqTemplate = tracker_->getEquation();
  const int nTerms = eqTemplate.getNTerms();
  const long double tolerance =
      (precisionDigits > 0)
          ? std::pow(10.0L, -static_cast<int>(precisionDigits))
          : 0.0L;

  long double totTime = 0.0L;
  long double baseSize = kInitialGrowFactor;
  long double baseTime = 0.0L;
  const uint64_t maxProbeIter = static_cast<uint64_t>(
      std::log(static_cast<long double>(std::numeric_limits<uint64_t>::max())) /
      std::log(kInitialGrowFactor));

  const auto runStart = std::chrono::steady_clock::now();
  auto elapsedBudget = [&]() -> long double {
    const long double wallElapsed =
        std::chrono::duration<long double>(std::chrono::steady_clock::now() -
                                           runStart)
            .count();
    return std::max(totTime, wallElapsed);
  };

  // Phase 1: Probe exponentially to find a base size above kMinMeasurementTime.
  for (uint64_t count = 0; elapsedBudget() < maxRunTime && count < maxProbeIter;
       ++count) {
    LDBG_ << "Probing size: " << baseSize;
    const long double timeTaken = f_(baseSize);
    totTime += timeTaken;
    if (timeTaken > kMinMeasurementTime) {
      baseTime = timeTaken;
      LDBG_ << "Found base size " << baseSize << " with time " << baseTime;
      break;
    }
    baseSize *= kInitialGrowFactor;
  }

  if (baseTime <= kMinMeasurementTime) {
    LWRN_ << "Was not able to get accurate estimate in " << maxRunTime
          << " secs. Got 0, need " << nTerms;
    return;
  }

  // Phase 2: Choose nTerms + 1 well-spaced problem sizes starting at baseSize
  // and refine their timings across interleaved rounds until accuracy reaches
  // precisionDigits decimal digits (or maxRunTime is exhausted).
  const size_t numSizes = static_cast<size_t>(nTerms) + 1;
  const long double stepMult = (nTerms <= 2) ? 1.0L : 0.5L;
  std::vector<long double> sizes(numSizes);
  sizes[0] = baseSize;
  for (size_t j = 1; j < numSizes; ++j) {
    const long double target = std::floor(baseSize * (1.0L + stepMult * j));
    sizes[j] = std::max(sizes[j - 1] + 1.0L, target);
  }

  std::vector<std::vector<long double> > samples(numSizes);
  samples[0].push_back(baseTime);

  bool hasPrevCoeff = false;
  long double prevLeadCoeff = 0.0L;
  long double lastCoeffRelErr = std::numeric_limits<long double>::infinity();
  size_t lastCheckRound = 0;
  size_t completedRounds = 0;
  bool reachedExactMatch = false;
  std::vector<long double> coeffs(nTerms, 0.0L);
  size_t nextCheckRound = 0;

  for (size_t round = 0; elapsedBudget() < maxRunTime; ++round) {
    bool completedRound = true;
    for (size_t j = 0; j < numSizes; ++j) {
      // Reuse the probe measurement for (round == 0, j == 0).
      if (round == 0 && j == 0) {
        continue;
      }
      if (elapsedBudget() >= maxRunTime) {
        completedRound = false;
        break;
      }
      const long double timeTaken = f_(sizes[j]);
      totTime += timeTaken;
      if (timeTaken > 0.0L) {
        samples[j].push_back(timeTaken);
      }
    }

    if (!completedRound) {
      break;
    }
    completedRounds = round + 1;

    if (round < nextCheckRound) {
      continue;
    }
    const size_t stride =
        (round < 16) ? 1 : std::max<size_t>(1, (round + 1) / 16);
    nextCheckRound = round + stride;

    std::vector<long double> estTimes(numSizes, 0.0L);
    long double maxRelStdErr = 0.0L;
    bool allValid = true;
    for (size_t j = 0; j < numSizes; ++j) {
      if (samples[j].empty()) {
        allValid = false;
        break;
      }
      const TrimmedStats stats = computeTrimmedStats(samples[j]);
      estTimes[j] = stats.mean;
      if (stats.relStdErr > maxRelStdErr) {
        maxRelStdErr = stats.relStdErr;
      }
    }

    if (!allValid) {
      continue;
    }

    fitCoefficients(eqTemplate, sizes, estTimes, &coeffs);
    const long double currLeadCoeff = coeffs[nTerms - 1];
    if (!std::isfinite(currLeadCoeff) || currLeadCoeff <= 0.0L) {
      continue;
    }

    if (hasPrevCoeff) {
      const long double coeffRelErr =
          std::fabs(currLeadCoeff - prevLeadCoeff) / std::fabs(currLeadCoeff);
      lastCoeffRelErr = coeffRelErr;
      lastCheckRound = completedRounds;

      LDBG_ << "Round " << completedRounds << " (totTime=" << totTime
            << "s, tol=" << tolerance << "): maxRelStdErr=" << maxRelStdErr
            << ", coeffRelErr=" << coeffRelErr
            << ", leadCoeff=" << currLeadCoeff;

      if (precisionDigits > 0) {
        const bool exactMatch = (maxRelStdErr == 0.0L && coeffRelErr == 0.0L);
        const bool converged =
            exactMatch || (completedRounds >= kMinNoisyRounds &&
                           maxRelStdErr <= tolerance &&
                           coeffRelErr <= tolerance);
        if (converged) {
          reachedExactMatch = exactMatch;
          LDBG_ << "Reached target accuracy (" << precisionDigits
                << " decimal digits) after " << completedRounds << " rounds in "
                << totTime << " seconds";
          break;
        }
      }
    } else {
      lastCheckRound = completedRounds;
    }

    prevLeadCoeff = currLeadCoeff;
    hasPrevCoeff = true;
  }

  // Compute final statistics and commit the refined measurements to tracker.
  std::vector<long double> finalEstTimes(numSizes, 0.0L);
  long double finalMaxRelStdErr = 0.0L;
  int nMeasurements = 0;
  for (size_t j = 0; j < numSizes; ++j) {
    if (!samples[j].empty()) {
      const TrimmedStats stats = computeTrimmedStats(samples[j]);
      finalEstTimes[j] = stats.mean;
      if (stats.relStdErr > finalMaxRelStdErr) {
        finalMaxRelStdErr = stats.relStdErr;
      }
      tracker_->addMeasurement(sizes[j], stats.mean, sizes[j]);
      nMeasurements++;
    }
  }

  if (nMeasurements < nTerms) {
    LWRN_ << "Was not able to get accurate estimate in " << maxRunTime
          << " secs. Got " << nMeasurements << ", need " << nTerms;
    achievedPrecisionDigits_ = 1;
    tracker_->setPrecisionDigits(achievedPrecisionDigits_);
    return;
  }

  if (reachedExactMatch) {
    achievedPrecisionDigits_ = (precisionDigits > 0) ? precisionDigits : 6;
  } else {
    if (static_cast<size_t>(nMeasurements) == numSizes && hasPrevCoeff &&
        completedRounds > lastCheckRound) {
      fitCoefficients(eqTemplate, sizes, finalEstTimes, &coeffs);
      const long double finalLeadCoeff = coeffs[nTerms - 1];
      if (std::isfinite(finalLeadCoeff) && finalLeadCoeff > 0.0L) {
        lastCoeffRelErr = std::fabs(finalLeadCoeff - prevLeadCoeff) /
                          std::fabs(finalLeadCoeff);
      }
    }
    const long double effectiveRelErr =
        std::max(finalMaxRelStdErr, lastCoeffRelErr);
    achievedPrecisionDigits_ =
        computeAchievedDigits(effectiveRelErr, precisionDigits);
  }
  tracker_->setPrecisionDigits(achievedPrecisionDigits_);
  LDBG_ << "Achieved " << achievedPrecisionDigits_
        << " digits precision after " << completedRounds << " rounds in "
        << elapsedBudget() << " seconds";
}

}  // namespace complexity
