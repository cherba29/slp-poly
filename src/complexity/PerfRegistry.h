#ifndef NTRP_COMPLEXITY_PERF_REGISTRY_H
#define NTRP_COMPLEXITY_PERF_REGISTRY_H

/**
 * @file PerfRegistry.h
 * @brief Instance-owned registry of algorithm complexity trackers and fitted
 *        equations, replacing process-global mutable Perf state.
 */

#include "complexity/Tracker.h"

#include <boost/function.hpp>
#include <boost/shared_ptr.hpp>
#include <map>
#include <mutex>
#include <string>

namespace complexity {

typedef boost::function<long double(long double size)> TestFunction;

/**
 * @brief Owns complexity trackers keyed by algorithm name.
 *
 * Construct one registry per interpolation or benchmark session and pass it
 * explicitly to consumers (VandSolverFactory, Interpolator, PerfAlg, Perf) so
 * complexity calibration state is isolated and visible in interfaces.
 */
class PerfRegistry {
 public:
  PerfRegistry() = default;
  ~PerfRegistry() = default;
  PerfRegistry(const PerfRegistry&) = delete;
  PerfRegistry& operator=(const PerfRegistry&) = delete;

  int registerAlg(const std::string& alg, boost::shared_ptr<TrackWithEqn> eqn);

  template <typename EQN>
  int registerAlg(const std::string& alg);

  boost::shared_ptr<TrackWithEqn> getTracker(const std::string& alg) const;

  const Equation* getEquation(const std::string& alg) const;

  double predicted(const std::string& alg, double size, int nTimes) const;

  void exercise(const std::string& alg, TestFunction f, double maxTime,
                unsigned int precisionDigits = 3);

  /**
   * @brief Process-wide fallback registry used only by legacy static Perf::*
   *        wrappers. New code should construct and inject a PerfRegistry.
   */
  static PerfRegistry& defaultRegistry();

 private:
  typedef std::map<std::string, boost::shared_ptr<TrackWithEqn> >
      Name2TrackerMap;
  mutable std::mutex mutex_;
  Name2TrackerMap trackedAlgs_;
};

template <typename EQN>
int PerfRegistry::registerAlg(const std::string& alg) {
  boost::shared_ptr<TrackWithEqn> tracker(new Tracker<EQN>());
  return registerAlg(alg, tracker);
}

}  // namespace complexity

#endif  // NTRP_COMPLEXITY_PERF_REGISTRY_H
