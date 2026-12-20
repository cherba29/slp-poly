#include "context/maple/Driver.h"
#include "eval/CodeGenerator.h"
#include "eval/Evaluator.h"
#include "eval/UnivEvaluator.h"
#include "eval/util/DataAllocator.h"
#include "eval/util/InstructionMaxDegree.h"
#include "operation/field/setup.h"
#include "util/ThreadPool.h"

#include <boost/test/unit_test.hpp>
#include <string>
#include <vector>

BOOST_AUTO_TEST_SUITE(EvalPipelineSuite);

namespace {

template <typename F>
boost::shared_ptr<eval::Evaluator<F> > compileSlp(const std::string& slp) {
  boost::shared_ptr<context::InterpContext> ctx(new context::InterpContext());
  maple::Driver driver;
  BOOST_REQUIRE(driver.parse_string(slp, ctx));
  eval::CodeGenerator<F> cg(ctx);
  boost::shared_ptr<eval::Evaluator<F> > ev = cg.getEvaluator();
  BOOST_REQUIRE(ev);
  return ev;
}

template <typename F>
int findVarIdx(const eval::Evaluator<F>& ev, const std::string& name) {
  const int nVars = ev.getNumberOfVariables();
  for (int i = 0; i < nVars; ++i) {
    if (ev.getAnnotation().getDataName(i) == name) {
      return i;
    }
  }
  return -1;
}

}  // namespace

BOOST_AUTO_TEST_CASE(data_allocator_reserve_release_and_reuse) {
  eval::DataAllocator alloc;
  const int v0 = alloc.reserveLocation(3, false);  // slots 0, 1, 2 (non-temp)
  BOOST_CHECK_EQUAL(v0, 0);
  BOOST_CHECK(!alloc.isTemporaryLocation(0));
  BOOST_CHECK(!alloc.isTemporaryLocation(2));
  BOOST_CHECK_EQUAL(alloc.getMaxAllocSize(), 3);

  const int t0 = alloc.reserveLocation(1, true);  // slot 3
  const int t1 = alloc.reserveLocation(1, true);  // slot 4
  BOOST_CHECK_EQUAL(t0, 3);
  BOOST_CHECK_EQUAL(t1, 4);
  BOOST_CHECK(alloc.isTemporaryLocation(t0));
  BOOST_CHECK_EQUAL(alloc.getMaxAllocSize(), 5);

  // Release slot 3 and ensure a single-slot reservation reuses it.
  alloc.releaseLocation(t0);
  BOOST_CHECK(!alloc.isTemporaryLocation(t0));
  const int reused = alloc.reserveLocation(1, true);
  BOOST_CHECK_EQUAL(reused, 3);
  BOOST_CHECK_EQUAL(alloc.getMaxAllocSize(), 5);
}

using TestFields = boost::mpl::list<
    math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31>
#ifdef __LP64__
    ,
    math::field::GoldilocksField
#endif
    >;

BOOST_AUTO_TEST_CASE_TEMPLATE(compile_and_eval_arithmetic_and_powers, F,
                              TestFields) {
  // f(x, y, z) = (x^2 + 3*y - 2) * (z + 1) - x*y^3
  const std::string slp =
      "t1 := x^2 + 3*y - 2;\n"
      "t2 := t1 * (z + 1);\n"
      "result := t2 - x * y^3;\n";

  auto ev = compileSlp<F>(slp);
  BOOST_REQUIRE_EQUAL(ev->getNumberOfVariables(), 3);
  const int ix = findVarIdx(*ev, "x");
  const int iy = findVarIdx(*ev, "y");
  const int iz = findVarIdx(*ev, "z");
  BOOST_REQUIRE(ix >= 0 && iy >= 0 && iz >= 0);

  std::vector<F> scratch(ev->getDataSize());
  for (int k = 1; k <= 10; ++k) {
    const F x(k * 3 + 1);
    const F y(k * 5 + 2);
    const F z(k * 7 + 3);
    F pt[3];
    pt[ix] = x;
    pt[iy] = y;
    pt[iz] = z;

    const F expected = (x * x + F(3) * y - F(2)) * (z + F(1)) - x * y * y * y;
    BOOST_CHECK_EQUAL((*ev)(pt), expected);
    BOOST_CHECK_EQUAL(ev->eval(pt, scratch.data()), expected);
  }
}

BOOST_AUTO_TEST_CASE_TEMPLATE(compile_and_eval_sparse_determinants, F,
                              TestFields) {
  // 2x2 determinant: det([[x^2 + y, z], [-y, x + 2*y - z]])
  //   = (x^2 + y)*(x + 2*y - z) + y*z
  const std::string slp2 =
      "p := x + 2*y - z;\n"
      "mtx := array(`sparse`, 1..2, 1..2, [\n"
      "  (1,1) = x^2 + y,\n"
      "  (1,2) = z,\n"
      "  (2,1) = -y,\n"
      "  (2,2) = p\n"
      "]);\n"
      "result := det(mtx);\n";

  auto ev2 = compileSlp<F>(slp2);
  BOOST_REQUIRE_EQUAL(ev2->getNumberOfVariables(), 3);
  const int ix = findVarIdx(*ev2, "x");
  const int iy = findVarIdx(*ev2, "y");
  const int iz = findVarIdx(*ev2, "z");
  BOOST_REQUIRE(ix >= 0 && iy >= 0 && iz >= 0);

  for (int k = 1; k <= 8; ++k) {
    const F x(k + 2);
    const F y(2 * k + 1);
    const F z(3 * k + 4);
    F pt[3];
    pt[ix] = x;
    pt[iy] = y;
    pt[iz] = z;

    const F expected = (x * x + y) * (x + F(2) * y - z) + y * z;
    BOOST_CHECK_EQUAL((*ev2)(pt), expected);
  }

  // 3x3 determinant: det([[x, 1, 0], [y, x, 2], [0, z, y]])
  //   = x*(x*y - 2*z) - 1*(y*y) = x^2*y - 2*x*z - y^2
  const std::string slp3 =
      "m3 := array(`sparse`, 1..3, 1..3, [\n"
      "  (1,1) = x, (1,2) = 1,\n"
      "  (2,1) = y, (2,2) = x, (2,3) = 2,\n"
      "  (3,2) = z, (3,3) = y\n"
      "]);\n"
      "result := det(m3);\n";

  auto ev3 = compileSlp<F>(slp3);
  const int ix3 = findVarIdx(*ev3, "x");
  const int iy3 = findVarIdx(*ev3, "y");
  const int iz3 = findVarIdx(*ev3, "z");
  BOOST_REQUIRE(ix3 >= 0 && iy3 >= 0 && iz3 >= 0);

  for (int k = 1; k <= 8; ++k) {
    const F x(k + 3);
    const F y(k * 2 + 5);
    const F z(k * 3 + 7);
    F pt[3];
    pt[ix3] = x;
    pt[iy3] = y;
    pt[iz3] = z;

    const F expected = x * x * y - F(2) * x * z - y * y;
    BOOST_CHECK_EQUAL((*ev3)(pt), expected);
  }
}

BOOST_AUTO_TEST_CASE_TEMPLATE(univ_evaluator_and_max_degree_bounds, F,
                              TestFields) {
  // f(x, y, z) = (x^2 + y)^2 * z^3 + x*y^4
  // True degrees: deg_x = 4, deg_y = 4, deg_z = 3
  const std::string slp =
      "a := x^2 + y;\n"
      "result := a^2 * z^3 + x * y^4;\n";

  auto ev = compileSlp<F>(slp);
  const int nVars = ev->getNumberOfVariables();
  BOOST_REQUIRE_EQUAL(nVars, 3);
  const int ix = findVarIdx(*ev, "x");
  const int iy = findVarIdx(*ev, "y");
  const int iz = findVarIdx(*ev, "z");

  // Verify InstructionMaxDegree computes valid upper bounds (>= true degree).
  eval::InstructionMaxDegree degEst(nVars, ev->getDataSize());
  ev->traceWith(degEst);
  const unsigned int* bounds = degEst.get();
  BOOST_REQUIRE(bounds != nullptr);
  BOOST_CHECK_EQUAL(bounds[ix], 4u);
  BOOST_CHECK_EQUAL(bounds[iy], 4u);
  BOOST_CHECK_EQUAL(bounds[iz], 3u);

  // Verify UnivEvaluator matches full Evaluator along each variable slice.
  F fixed[3];
  fixed[ix] = F(7);
  fixed[iy] = F(11);
  fixed[iz] = F(13);

  for (int varIdx = 0; varIdx < 3; ++varIdx) {
    eval::UnivEvaluator<F> ue(*ev, varIdx, fixed);
    for (int v = 1; v <= 6; ++v) {
      F val(v * 3);
      F pt[3] = {fixed[0], fixed[1], fixed[2]};
      pt[varIdx] = val;
      BOOST_CHECK_EQUAL(ue(&val), (*ev)(pt));
    }
  }
}

BOOST_AUTO_TEST_CASE_TEMPLATE(concurrent_eval_is_thread_safe, F, TestFields) {
  const std::string slp =
      "p := x + 2*y - z;\n"
      "mtx := array(`sparse`, 1..2, 1..2, [\n"
      "  (1,1) = x^2 + y,\n"
      "  (1,2) = z,\n"
      "  (2,1) = -y,\n"
      "  (2,2) = p^3\n"
      "]);\n"
      "result := det(mtx);\n";

  auto ev = compileSlp<F>(slp);
  const int ix = findVarIdx(*ev, "x");
  const int iy = findVarIdx(*ev, "y");
  const int iz = findVarIdx(*ev, "z");

  constexpr unsigned int kNumPts = 200;
  std::vector<F> seqOut(kNumPts);
  std::vector<F> parOut(kNumPts);
  for (unsigned int k = 0; k < kNumPts; ++k) {
    F pt[3];
    pt[ix] = F(k + 1u);
    pt[iy] = F(2u * k + 3u);
    pt[iz] = F(3u * k + 5u);
    seqOut[k] = (*ev)(pt);
  }

  util::ThreadPool pool(4);
  pool.parallelRun(4, [&](unsigned int w) {
    std::vector<F> scratch(ev->getDataSize());
    for (unsigned int k = w; k < kNumPts; k += 4) {
      F pt[3];
      pt[ix] = F(k + 1u);
      pt[iy] = F(2u * k + 3u);
      pt[iz] = F(3u * k + 5u);
      parOut[k] = ev->eval(pt, scratch.data());
    }
  });

  for (unsigned int k = 0; k < kNumPts; ++k) {
    BOOST_REQUIRE_EQUAL(parOut[k], seqOut[k]);
  }
}

BOOST_AUTO_TEST_CASE(unknown_instruction_throws_explicit_exceptions) {
  using F = math::field::Field_uint<uint32_t, math::Prime<uint32_t>::P31>;
  eval::Instruction<F> badInstr(eval::InstructionEnum::UNKNOWN, 0, 0, 0);

  boost::shared_ptr<std::vector<eval::Instruction<F> > > code(
      new std::vector<eval::Instruction<F> >(1, badInstr));
  boost::shared_ptr<eval::CodeAnnotation> ann(new eval::CodeAnnotation());
  ann->setDataName(0, "x");

  eval::Evaluator<F> ev(1, 1, code, ann);
  F pt[1] = {F(2)};
  BOOST_CHECK_THROW(ev(pt), std::runtime_error);

  eval::InstructionMaxDegree degEst(1, 1);
  BOOST_CHECK_THROW(ev.traceWith(degEst), std::runtime_error);

  std::ostringstream oss;
  BOOST_CHECK_THROW(oss << badInstr, std::invalid_argument);
  eval::InstructionPrinter printer(oss, *ann);
  BOOST_CHECK_THROW(ev.traceWith(printer), std::invalid_argument);
}

BOOST_AUTO_TEST_SUITE_END();
