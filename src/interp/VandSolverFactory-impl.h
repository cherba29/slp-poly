#ifndef NTRP_INTERP_VAND_SOLVER_FACTORY_H
#error \
    "Do not include this file. This is used internally by VandSolverFactory.h"
#endif

/**
 * @file VandSolverFactory-impl.h
 */

#include "complexity/AlgEnum.h"
#include "complexity/PerfAlg.h"
#include "math/vandermonde/FFTSolver.h"
#include "math/vandermonde/QuadSolver.h"
#include "util/log.h"

#include <boost/log/attributes/named_scope.hpp>
#include <stdexcept>
#include <string>

#define LOG_MODULE ::logging::LogModuleEnum::VANDERMONDE

namespace interp {

namespace detail {

int getQuadFFTDiff(const complexity::PerfRegistry& registry, long double* diff,
                   long double size, int nSolve);

}  // namespace detail

template <class F>
VandSolverFactory<F>::VandSolverFactory(
    VandSolveTypeEnum choice,
    boost::shared_ptr<complexity::PerfRegistry> perfRegistry)
    : choice_(choice), perfRegistry_(std::move(perfRegistry)) {
  LTRC_ << "Creating Vandermonde factory for " << choice;
}

/******************************************************************************/
template <class F>
boost::shared_ptr<math::vandermonde::Solver<F> >
VandSolverFactory<F>::newSolver(unsigned int size, const F* entries, int nSolve,
                                util::ThreadPool* pool) const {
  BOOST_LOG_FUNCTION();
  LTRC_ << __FUNCTION__ << " Size: " << size;

  typedef boost::shared_ptr<math::vandermonde::Solver<F> > SolverPtr;
  typedef typename complexity::PerfAlg<complexity::NLogN2Equation,
                                       math::vandermonde::FFTSolver<F> >
      PerfFFTSolver;
  typedef typename complexity::PerfAlg<complexity::QuadEquation,
                                       math::vandermonde::QuadSolver<F> >
      PerfQuadSolver;

  switch (choice_.getId()) {
    case VandSolveTypeEnum::QUAD: {
      LTRC_ << "Building Quad Vandermonde of size: " << size;
      return SolverPtr(new PerfQuadSolver(
          perfRegistry_, complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE, size,
          entries, pool));
    }
    case VandSolveTypeEnum::FFT: {
      LTRC_ << "Building FFT Vandermonde of size: " << size;
      return SolverPtr(new PerfFFTSolver(
          perfRegistry_, complexity::AlgEnum::VAL_OF_VAND_FFT_SOLVE, size,
          entries, pool));
    }
    case VandSolveTypeEnum::BEST: {
      LTRC_ << "Building BEST Vandermonde of size: " << size;
      if (!perfRegistry_) {
        const char* msg = "VandSolverFactory(BEST): PerfRegistry is required";
        LERR_ << msg;
        throw std::runtime_error(msg);
      }
      long double diff;
      if (0 != detail::getQuadFFTDiff(*perfRegistry_, &diff, size, nSolve)) {
        const char* msg =
            "VandSolverFactory(BEST): missing complexity equations in "
            "PerfRegistry";
        LERR_ << msg;
        throw std::runtime_error(msg);
      }
      // diff = quadTotTime - fftTotTime, so diff <= 0 means QUAD is faster
      // (or tied) and diff > 0 means FFT is faster.
      if (diff <= 0) {
        LDBG_ << "Built QUAD Vandermonde";
        return SolverPtr(new PerfQuadSolver(
            perfRegistry_, complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE, size,
            entries, pool));
      } else {
        LDBG_ << "Built FFT Vandermonde";
        return SolverPtr(new PerfFFTSolver(
            perfRegistry_, complexity::AlgEnum::VAL_OF_VAND_FFT_SOLVE, size,
            entries, pool));
      }
    }
    case VandSolveTypeEnum::UNKNOWN:
    default: {
      const std::string msg =
          std::string("VandSolverFactory: unknown solver choice: ") +
          choice_.toString();
      LERR_ << msg;
      throw std::invalid_argument(msg);
    }
  }
}

template <class F>
const char* VandSolverFactory<F>::getAlgName(unsigned int size,
                                             int nSolve) const {
  switch (choice_.getId()) {
    case VandSolveTypeEnum::QUAD: {
      return complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE;
    }
    case VandSolveTypeEnum::FFT: {
      return complexity::AlgEnum::VAL_OF_VAND_FFT_SOLVE;
    }
    case VandSolveTypeEnum::BEST: {
      if (!perfRegistry_) {
        LWRN_ << "VandSolverFactory(BEST) requires a PerfRegistry";
        return nullptr;
      }
      long double diff;
      if (0 != detail::getQuadFFTDiff(*perfRegistry_, &diff, size, nSolve)) {
        return nullptr;
      }
      // diff = quadTotTime - fftTotTime: choose QUAD when diff <= 0, else FFT.
      if (diff <= 0) {
        return complexity::AlgEnum::VAL_OF_VAND_QUAD_SOLVE;
      } else {
        return complexity::AlgEnum::VAL_OF_VAND_FFT_SOLVE;
      }
    }
    default:
      break;
  }
  return nullptr;
}

}  // namespace interp

#undef LOG_MODULE
