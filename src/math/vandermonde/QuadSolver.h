#ifndef NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
#define NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H

/**
 * @file QuadSolver.h
 * @brief Implementation of quadratic vandermonde solver
 */

#include "math/field/FieldTraits.h"
#include "math/vandermonde/Solver.h"
#include "util/ThreadPool.h"

#include <vector>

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
  NTRP_ASSERT_FIELD_CONTRACT(F);

 public:
  QuadSolver(unsigned int size, const F* entries,
             util::ThreadPool* pool = nullptr);

  ~QuadSolver() override = default;
  QuadSolver(const QuadSolver&) = default;
  QuadSolver& operator=(const QuadSolver&) = default;
  QuadSolver(QuadSolver&&) noexcept = default;
  QuadSolver& operator=(QuadSolver&&) noexcept = default;

  unsigned int getMatrixSize() const override { return size_; }
  F getEntry(unsigned int i) const override { return entries_[i]; }
  void solveTranspose(const F* values, F* result) const override;

  void evaluate(const F* coeffs, F* result) const override;

 private:
  unsigned int size_;       // Size of Vandermonde system
  std::vector<F> entries_;  // Vandermonde system entries
  std::vector<F> rootPoly_;
  util::ThreadPool* pool_;  // Non-owning pointer (defaults to global pool)
};

}  // namespace math::vandermonde

#include "math/vandermonde/QuadSolver-Impl.h"

#endif  // NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
