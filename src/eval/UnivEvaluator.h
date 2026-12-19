#ifndef NTRP_EVAL_UNIV_EVALUATOR_H
#define NTRP_EVAL_UNIV_EVALUATOR_H

/**
 * @file UnivEvaluator.h Definition of eval::UnivEvaluator
 */

#include "eval/Evaluator.h"

#include <vector>

namespace eval {

/**
 * @brief This class represents a black box function
 *        in single variable. Implements interface of Evaluator
 */
template <typename F>
class UnivEvaluator {
  std::vector<F> vals_;
  std::vector<F> scratch_;
  const Evaluator<F>& evaluator_;
  int idx_;

 public:
  UnivEvaluator(const Evaluator<F>& e, int idx, const F* vals)
      : vals_(vals, vals + e.getNumberOfVariables()),
        scratch_(e.getDataSize()),
        evaluator_(e),
        idx_(idx) {}
  UnivEvaluator(const UnivEvaluator&) = delete;
  UnivEvaluator& operator=(const UnivEvaluator&) = delete;

  int getNumberOfVariables() const { return 1; }

  ~UnivEvaluator() = default;

  F operator()(const F* val) {
    vals_[idx_] = *val;
    return evaluator_.eval(vals_.data(), scratch_.data());
  }
};

}  // namespace eval

#endif  // NTRP_EVAL_UNIV_EVALUATOR_H
