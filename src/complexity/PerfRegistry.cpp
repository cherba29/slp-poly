/**
 * @file PerfRegistry.cpp
 * @brief Implementation of complexity::PerfRegistry.
 */

#include "complexity/PerfRegistry.h"

#include "complexity/Estimator.h"
#include "util/log.h"

#include <limits>

#define LOG_MODULE ::logging::LogModuleEnum::COMPLEXITY

namespace complexity {

int PerfRegistry::registerAlg(const std::string& alg,
                              boost::shared_ptr<TrackWithEqn> eqn) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::pair<Name2TrackerMap::iterator, bool> inserted =
      trackedAlgs_.insert(std::make_pair(alg, eqn));
  return inserted.second ? 0 : -1;
}

boost::shared_ptr<TrackWithEqn> PerfRegistry::getTracker(
    const std::string& alg) const {
  std::lock_guard<std::mutex> lock(mutex_);
  Name2TrackerMap::const_iterator it = trackedAlgs_.find(alg);
  if (it == trackedAlgs_.end()) {
    return boost::shared_ptr<TrackWithEqn>();
  }
  return it->second;
}

const Equation* PerfRegistry::getEquation(const std::string& alg) const {
  std::lock_guard<std::mutex> lock(mutex_);
  Name2TrackerMap::const_iterator it = trackedAlgs_.find(alg);
  if (it == trackedAlgs_.end()) {
    LDBG_ << "Algorithm " << alg << " is not tracked";
    return nullptr;
  }
  return &(it->second->getEquation());
}

double PerfRegistry::predicted(const std::string& alg, double size,
                               int nTimes) const {
  boost::shared_ptr<TrackWithEqn> tracker = getTracker(alg);
  if (!tracker) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  return nTimes * tracker->getEquation().evaluateAt(size);
}

void PerfRegistry::exercise(const std::string& alg, TestFunction f,
                            double maxTime, unsigned int precisionDigits) {
  boost::shared_ptr<TrackWithEqn> tracker = getTracker(alg);
  if (!tracker) {
    return;
  }
  Estimator est(f, tracker);
  est.run(maxTime, precisionDigits);
}

PerfRegistry& PerfRegistry::defaultRegistry() {
  static PerfRegistry instance;
  return instance;
}

}  // namespace complexity

#undef LOG_MODULE
