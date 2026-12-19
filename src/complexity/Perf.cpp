/**
 * @file  Implementation of Perf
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
 *
 */

#include "Perf.h"

#include "util/log.h"

#include <limits>

#define LOG_MODULE ::logging::LogModuleEnum::COMPLEXITY

namespace complexity {

Perf::Perf(PerfRegistry& registry, const std::string& alg, double size,
           int nTimes)
    : tracker_(registry.getTracker(alg)), size_(size), nTimes_(nTimes) {
  LTRC_ << "Starting perf monitor for " << alg << " size=" << size
        << ", ntimes=" << nTimes << " predicted " << this->predicted();
  startTime_ = std::chrono::steady_clock::now();
}

Perf::Perf(const std::string& alg, double size, int nTimes)
    : Perf(PerfRegistry::defaultRegistry(), alg, size, nTimes) {}

Perf::~Perf() {
  if (tracker_) {
    double measurement = current() / nTimes_;
    LDBG_ << "Adding measurement of " << measurement << " for size " << size_;
    tracker_->addMeasurement(size_, measurement, size_);
  }
}

double Perf::predicted() const {
  if (tracker_) {
    return nTimes_ * tracker_->getEquation().evaluateAt(size_);
  } else {
    return std::numeric_limits<double>::quiet_NaN();
  }
}

double Perf::predicted(const std::string& alg, double size, int nTimes) {
  return PerfRegistry::defaultRegistry().predicted(alg, size, nTimes);
}

double Perf::current() const {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                       startTime_)
      .count();
}

int Perf::registerAlg(const std::string& alg,
                      boost::shared_ptr<TrackWithEqn> eqn) {
  return PerfRegistry::defaultRegistry().registerAlg(alg, eqn);
}

boost::shared_ptr<TrackWithEqn> Perf::getTracker(const std::string& alg) {
  return PerfRegistry::defaultRegistry().getTracker(alg);
}

const Equation* Perf::getEquation(const std::string& alg) {
  return PerfRegistry::defaultRegistry().getEquation(alg);
}

void Perf::exercise(const std::string& alg, TestFunction f, double maxTime,
                    unsigned int precisionDigits) {
  PerfRegistry::defaultRegistry().exercise(alg, f, maxTime, precisionDigits);
}

}  // namespace complexity
