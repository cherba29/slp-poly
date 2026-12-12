#ifdef FIELD_P30
/**
 * @file P30.cpp Run interpolation and benchmarks using the hardcoded 30-bit
 *       lazy-AVX2 NTT prime (119 * 2^23 + 1 = 998244353, order 23).
 */

#include "FieldBenchmarks.h"
#include "Interpolation.h"
#include "math/field/Field_uint.h"
#include "math/util/prime.h"
#include "util/SmartAssert.h"
#include "util/log.h"

#define LOG_MODULE ::logging::Module::RUN

namespace run {
typedef math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P30> field;

int Interpolation::runP30(
    const boost::shared_ptr<context::InterpContext>& ctxtPtr,
    util::MultiIndexMap* m) {
  LAPP_ << "Interpolating with P30 (30-bit lazy AVX2 NTT prime): "
        << field::getName();

  return runWithField<field>(ctxtPtr, m);
}

int FieldBenchmarks::runP30(util::MultiIndexMap* m) {
  LAPP_ << "Benchmarking with P30 (30-bit lazy AVX2 NTT prime): "
        << field::getName();

  return runWithField<field>(m);
}

}  // namespace run

#endif  // FIELD_P30
