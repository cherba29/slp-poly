#ifndef NTRP_EVAL_UNIV_EVALUATOR_H
#define NTRP_EVAL_UNIV_EVALUATOR_H

/**
 * @file UnivEvaluator.h Definition of eval::UnivEvaluator
 */

#include "eval/Evaluator.h"

namespace eval {

/**
 * @brief This class represents a black box function
 *        in single variable. Implements interface of Evaluator
 */
template <typename F>
class UnivEvaluator {
  F* vals_;
  F* scratch_;
  const Evaluator<F>& evaluator_;
  int idx_;

 public:
  UnivEvaluator(const Evaluator<F>& e, int idx, const F* vals)
      : evaluator_(e), idx_(idx) {
    int nVars = evaluator_.getNumberOfVariables();
    vals_ = new F[nVars];
    scratch_ = new F[evaluator_.getDataSize()];
    for (int i = 0; i < nVars; i++) {
      vals_[i] = vals[i];
    }
  }
  UnivEvaluator(const UnivEvaluator&) = delete;
  UnivEvaluator& operator=(const UnivEvaluator&) = delete;

  int getNumberOfVariables() const { return 1; }

  ~UnivEvaluator() {
    delete[] vals_;
    delete[] scratch_;
  }

  F operator()(const F* val) {
    vals_[idx_] = *val;
    return evaluator_.eval(vals_, scratch_);
  }
};

}  // namespace eval

#endif  // NTRP_EVAL_UNIV_EVALUATOR_H
