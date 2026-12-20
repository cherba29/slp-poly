#include "interp/VandSolverFactory.h"

#include "complexity/AlgEnum.h"
#include "complexity/PerfRegistry.h"
#include "math/util/prime.h"
#include "operation/field/setup.h"

#include <boost/test/unit_test.hpp>
#include <cmath>
#include <cstring>
#include <vector>

BOOST_AUTO_TEST_SUITE(VandSolverFactorySuite);

namespace {

boost::shared_ptr<complexity::PerfRegistry> makeRegistry(double quadSetupC,
                                                         double quadSolveC,
                                                         double fftSetupC,
                                                         double fftSolveC) {
  using namespace complexity;
  boost::shared_ptr<PerfRegistry> reg(new PerfRegistry());
  reg->registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SETUP);
  reg->registerAlg<BigOQuadEquation>(AlgEnum::VAL_OF_VAND_QUAD_SOLVE);
  reg->registerAlg<BigONLogN2Equation>(AlgEnum::VAL_OF_VAND_FFT_SETUP);
  reg->registerAlg<BigONLogN2Equation>(AlgEnum::VAL_OF_VAND_FFT_SOLVE);

  auto seedQuad = [&](const char* alg, double c) {
    auto tr = reg->getTracker(alg);
    BOOST_REQUIRE(tr);
    for (int n : {16, 32, 64, 128}) {
      tr->addMeasurement(n, c * n * n, n);
    }
  };
  auto seedFft = [&](const char* alg, double c) {
    auto tr = reg->getTracker(alg);
    BOOST_REQUIRE(tr);
    for (int n : {16, 32, 64, 128}) {
      const double lg = std::log2(static_cast<double>(n));
      tr->addMeasurement(n, c * n * lg * lg, n);
    }
  };

  seedQuad(AlgEnum::VAL_OF_VAND_QUAD_SETUP, quadSetupC);
  seedQuad(AlgEnum::VAL_OF_VAND_QUAD_SOLVE, quadSolveC);
  seedFft(AlgEnum::VAL_OF_VAND_FFT_SETUP, fftSetupC);
  seedFft(AlgEnum::VAL_OF_VAND_FFT_SOLVE, fftSolveC);
  return reg;
}

}  // namespace

BOOST_AUTO_TEST_CASE(best_selects_faster_algorithm) {
  using F = math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31>;
  using namespace complexity;

  // Feed synthetic equations with a crossover around n ~ 20:
  //   QUAD: 1e-6 * n^2 (fast for small n, slow for large n)
  //   FFT:  1e-6 * n * log2(n)^2 (slower for small n, faster for large n)
  auto reg = makeRegistry(1e-7, 1e-6, 5e-6, 1e-6);

  interp::VandSolverFactory<F> bestFactory(interp::VandSolveTypeEnum::BEST,
                                           reg);
  util::ThreadPool seqPool(1);

  // Small n = 8: QUAD (6.4e-5 per solve) < FFT (7.2e-5 per solve + setup)
  {
    const unsigned int sz = 8;
    std::vector<F> entries(sz);
    for (unsigned int i = 0; i < sz; ++i) entries[i] = F(i + 1u);

    const char* alg = bestFactory.getAlgName(sz, 100);
    BOOST_REQUIRE(alg != nullptr);
    BOOST_CHECK_EQUAL(std::strcmp(alg, AlgEnum::VAL_OF_VAND_QUAD_SOLVE), 0);

    auto solver = bestFactory.newSolver(sz, entries.data(), 100, &seqPool);
    BOOST_REQUIRE(solver);
    BOOST_CHECK(dynamic_cast<math::vandermonde::QuadSolver<F>*>(solver.get()) !=
                nullptr);
  }

  // Large n = 128: FFT (6.3e-3 per solve) < QUAD (1.64e-2 per solve)
  {
    const unsigned int sz = 128;
    std::vector<F> entries(sz);
    for (unsigned int i = 0; i < sz; ++i) entries[i] = F(i + 1u);

    const char* alg = bestFactory.getAlgName(sz, 100);
    BOOST_REQUIRE(alg != nullptr);
    BOOST_CHECK_EQUAL(std::strcmp(alg, AlgEnum::VAL_OF_VAND_FFT_SOLVE), 0);

    auto solver = bestFactory.newSolver(sz, entries.data(), 100, &seqPool);
    BOOST_REQUIRE(solver);
    BOOST_CHECK(dynamic_cast<math::vandermonde::FFTSolver<F>*>(solver.get()) !=
                nullptr);
  }
}

BOOST_AUTO_TEST_CASE(independent_registries_are_isolated) {
  using F = math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31>;
  using namespace complexity;

  // Registry A strongly favors QUAD; Registry B strongly favors FFT.
  auto regQuad = makeRegistry(1e-9, 1e-9, 1e-3, 1e-3);
  auto regFft = makeRegistry(1e-3, 1e-3, 1e-9, 1e-9);

  interp::VandSolverFactory<F> facQuad(interp::VandSolveTypeEnum::BEST,
                                       regQuad);
  interp::VandSolverFactory<F> facFft(interp::VandSolveTypeEnum::BEST, regFft);
  interp::VandSolverFactory<F> facMissing(interp::VandSolveTypeEnum::BEST);

  const char* algQuad = facQuad.getAlgName(64, 50);
  const char* algFft = facFft.getAlgName(64, 50);
  BOOST_REQUIRE(algQuad != nullptr);
  BOOST_REQUIRE(algFft != nullptr);
  BOOST_CHECK_EQUAL(std::strcmp(algQuad, AlgEnum::VAL_OF_VAND_QUAD_SOLVE), 0);
  BOOST_CHECK_EQUAL(std::strcmp(algFft, AlgEnum::VAL_OF_VAND_FFT_SOLVE), 0);
  BOOST_CHECK(facMissing.getAlgName(64, 50) == nullptr);

  // newSolver throws explicit exceptions rather than returning null pointers.
  F entries[2] = {F(1), F(2)};
  util::ThreadPool seqPool(1);
  BOOST_CHECK_THROW(facMissing.newSolver(2, entries, 1, &seqPool),
                    std::runtime_error);

  boost::shared_ptr<PerfRegistry> emptyReg(new PerfRegistry());
  interp::VandSolverFactory<F> facEmpty(interp::VandSolveTypeEnum::BEST,
                                        emptyReg);
  BOOST_CHECK_THROW(facEmpty.newSolver(2, entries, 1, &seqPool),
                    std::runtime_error);

  interp::VandSolverFactory<F> facUnknown(interp::VandSolveTypeEnum::UNKNOWN,
                                          regQuad);
  BOOST_CHECK_THROW(facUnknown.newSolver(2, entries, 1, &seqPool),
                    std::invalid_argument);
}

BOOST_AUTO_TEST_SUITE_END();
