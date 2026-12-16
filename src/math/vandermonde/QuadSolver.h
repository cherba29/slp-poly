#ifndef NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
#define NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H

/**
 * @file QuadSolver.h
 * @brief Implementation of quadratic vandermonde solver
 */

#include "math/vandermonde/Solver.h"
#include "util/ThreadPool.h"

namespace math::vandermonde {

/**
 * @brief Quadratic-time solver of Vandermonde matrix systems
 *        Zippel, _Effective Polynomial Computation_, p.213
 * Setup this solver precomputing Lagrange polynomial in O(n^2) (or parallel
 * divide-and-conquer chunked setup + FFT merge for large sizes).
 *
 * Intra-solver parallelism (setup, solveTranspose, evaluate) automatically
 * activates on the provided ThreadPool (defaulting to ThreadPool::global())
 * when size exceeds threshold and the caller is not already inside a pool
 * worker (avoiding oversubscription during Option 1 batch solves).
 */
template <typename F>
class QuadSolver : public Solver<F> {
 public:
  QuadSolver(unsigned int size, const F* entries,
             util::ThreadPool* pool = nullptr);

  virtual ~QuadSolver();

  virtual unsigned int getMatrixSize() const { return size_; }
  virtual F getEntry(unsigned int i) const { return entries_[i]; }
  virtual void solveTranspose(const F* values, F* result) const;

  virtual void evaluate(const F* coeffs, F* result) const;

 private:
  unsigned int size_;  // Size of Vandermonde system
  F* entries_;         // Vandermonde system entries
  F* rootPoly_;
  util::ThreadPool* pool_;  // Non-owning pointer (defaults to global pool)
};

}  // namespace math::vandermonde

#include "math/vandermonde/QuadSolver-Impl.h"

#endif  // NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
