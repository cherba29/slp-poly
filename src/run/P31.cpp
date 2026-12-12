#ifdef FIELD_P31
/**
 * @file P31.cpp Run interpolation and benchmarks using the hardcoded 31-bit
 *       AVX2-accelerated NTT prime (15 * 2^27 + 1 = 2013265921, order 27).
 */

#include "FieldBenchmarks.h"
#include "Interpolation.h"
#include "math/field/Field_uint.h"
#include "math/util/prime.h"
#include "util/SmartAssert.h"
#include "util/log.h"

#define LOG_MODULE ::logging::Module::RUN

namespace run {
typedef math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31> field;

int Interpolation::runP31(
    const boost::shared_ptr<context::InterpContext>& ctxtPtr,
    util::MultiIndexMap* m) {
  LAPP_ << "Interpolating with P31 (31-bit AVX2 NTT prime): "
        << field::getName();

  return runWithField<field>(ctxtPtr, m);
}

int FieldBenchmarks::runP31(util::MultiIndexMap* m) {
  LAPP_ << "Benchmarking with P31 (31-bit AVX2 NTT prime): "
        << field::getName();

  return runWithField<field>(m);
}

}  // namespace run

#endif  // FIELD_P31
