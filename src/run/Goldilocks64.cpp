#ifdef FIELD_GOLDILOCKS64
/**
 * @file Goldilocks64.cpp Run interpolation and benchmarks using the specialized
 *       64-bit Goldilocks prime field (p = 2^64 - 2^32 + 1, order 32).
 */

#include "FieldBenchmarks.h"
#include "Interpolation.h"
#include "math/field/GoldilocksField.h"
#include "util/SmartAssert.h"
#include "util/log.h"

#define LOG_MODULE ::logging::Module::RUN

namespace run {
typedef math::field::GoldilocksField field;

int Interpolation::runGoldilocks64(
    const boost::shared_ptr<context::InterpContext>& ctxtPtr,
    util::MultiIndexMap* m) {
  LAPP_ << "Interpolating with GOLDILOCKS64 (2^64 - 2^32 + 1): "
        << field::getName();

  return runWithField<field>(ctxtPtr, m);
}

int FieldBenchmarks::runGoldilocks64(util::MultiIndexMap* m) {
  LAPP_ << "Benchmarking with GOLDILOCKS64 (2^64 - 2^32 + 1): "
        << field::getName();

  return runWithField<field>(m);
}

}  // namespace run

#endif  // FIELD_GOLDILOCKS64
