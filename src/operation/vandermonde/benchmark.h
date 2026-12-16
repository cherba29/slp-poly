#ifndef NTRP_MATH_BENCHMARK_VANDERMONDE_SOLVER_H_
#define NTRP_MATH_BENCHMARK_VANDERMONDE_SOLVER_H_

#include "complexity/Equation.h"
#include "complexity/Tracker.h"
#include "math/vandermonde/FFTSolver.h"
#include "math/vandermonde/QuadSolver.h"

#include <boost/scoped_array.hpp>
#include <chrono>

#ifdef max
#undef max
#endif

namespace operation {
namespace vandermonde {

template <typename F>
class QuadSetup {
  util::ThreadPool* pool_;

 public:
  typedef complexity::QuadEquation ComplexityEquation;

  explicit QuadSetup(util::ThreadPool* pool = nullptr) : pool_(pool) {}

  long double operator()(long double size) {
    if (size < 1) {
      return 0.0;
    }
    if (size > std::numeric_limits<unsigned int>::max()) {
      return 0;
    }
    unsigned int sz = static_cast<unsigned int>(size);
    boost::scoped_array<F> testEntries(new F[sz]);
    boost::scoped_array<F> result(new F[sz]);
    testEntries[0].template setTo<1>();
    for (unsigned int i = 1; i < sz; i++) {
      testEntries[i] = testEntries[i - 1] + testEntries[0];
    }

    const auto start = std::chrono::steady_clock::now();
    math::vandermonde::QuadSolver<F> testVand(sz, testEntries.get(), pool_);
    // testVand.solveTranspose(testEntries.get(), result.get());
    return std::chrono::duration<long double>(
               std::chrono::steady_clock::now() - start)
        .count();
  }
};

template <typename F>
class QuadSolve {
  util::ThreadPool* pool_;

 public:
  typedef complexity::QuadEquation ComplexityEquation;

  explicit QuadSolve(util::ThreadPool* pool = nullptr) : pool_(pool) {}

  long double operator()(long double size) {
    if (size < 1) {
      return 0.0;
    }
    if (size > std::numeric_limits<unsigned int>::max()) {
      return 0;
    }
    unsigned int sz = static_cast<unsigned int>(size);
    boost::scoped_array<F> testEntries(new F[sz]);
    boost::scoped_array<F> result(new F[sz]);
    testEntries[0].template setTo<1>();
    for (unsigned int i = 1; i < sz; i++) {
      testEntries[i] = testEntries[i - 1] + testEntries[0];
    }

    math::vandermonde::QuadSolver<F> testVand(sz, testEntries.get(), pool_);
    const auto start = std::chrono::steady_clock::now();
    testVand.solveTranspose(testEntries.get(), result.get());

    return std::chrono::duration<long double>(
               std::chrono::steady_clock::now() - start)
        .count();
  }
};

template <typename F>
class FFTSetup {
  util::ThreadPool* pool_;

 public:
  typedef complexity::NLogN2Equation ComplexityEquation;

  explicit FFTSetup(util::ThreadPool* pool = nullptr) : pool_(pool) {}

  long double operator()(long double size) {
    if (size < 1) {
      return 0.0;
    }
    if (size > std::numeric_limits<unsigned int>::max()) {
      return 0;
    }
    unsigned int sz = static_cast<unsigned int>(size);
    boost::scoped_array<F> testEntries(new F[sz]);
    boost::scoped_array<F> result(new F[sz]);
    testEntries[0].template setTo<1>();
    for (unsigned int i = 1; i < sz; i++) {
      testEntries[i] = testEntries[i - 1] + testEntries[0];
    }

    const auto start = std::chrono::steady_clock::now();
    math::vandermonde::FFTSolver<F> testVand(sz, testEntries.get(), pool_);
    // testVand.solveTranspose(testEntries.get(), result.get());
    return std::chrono::duration<long double>(
               std::chrono::steady_clock::now() - start)
        .count();
  }
};

template <typename F>
class FFTSolve {
  util::ThreadPool* pool_;

 public:
  typedef complexity::NLogN2Equation ComplexityEquation;

  explicit FFTSolve(util::ThreadPool* pool = nullptr) : pool_(pool) {}

  long double operator()(long double size) {
    if (size < 1) {
      return 0.0;
    }
    if (size > std::numeric_limits<unsigned int>::max()) {
      return 0;
    }
    unsigned int sz = static_cast<unsigned int>(size);
    boost::scoped_array<F> testEntries(new F[sz]);
    boost::scoped_array<F> result(new F[sz]);
    testEntries[0].template setTo<1>();
    for (unsigned int i = 1; i < sz; i++) {
      testEntries[i] = testEntries[i - 1] + testEntries[0];
    }

    math::vandermonde::FFTSolver<F> testVand(sz, testEntries.get(), pool_);
    const auto start = std::chrono::steady_clock::now();
    testVand.solveTranspose(testEntries.get(), result.get());

    return std::chrono::duration<long double>(
               std::chrono::steady_clock::now() - start)
        .count();
  }
};

}  // namespace vandermonde
}  // namespace operation

#endif  // NTRP_MATH_BENCHMARK_VANDERMONDE_SOLVER_H_
