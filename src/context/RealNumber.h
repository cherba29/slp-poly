#ifndef NTRP_CONTEXT_REALNUMBER_H
#define NTRP_CONTEXT_REALNUMBER_H

/**
 * @file RealNumber.h Definition of parsed context::RealNumber class.
 */

#include "context/Value.h"

namespace context {

class RealNumber : public Value {
 public:
  RealNumber(double val) : val_(val) {}

  double getValue() const { return val_; }

  virtual void accept(Processor& proc) const { proc.process(*this); }

 private:
  double val_;
};

}  // namespace context

#endif  // NTRP_CONTEXT_REALNUMBER_H
