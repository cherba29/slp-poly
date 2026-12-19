#include "context/maple/Driver.h"

#include "context/InterpContext.h"

#include <boost/test/unit_test.hpp>
#include <stdexcept>
#include <string>

BOOST_AUTO_TEST_SUITE(MapleDriverSuite);

BOOST_AUTO_TEST_CASE(parse_arithmetic_and_variables) {
  boost::shared_ptr<context::InterpContext> ctx(new context::InterpContext());
  maple::Driver driver;

  const std::string slp =
      "t1 := x^2 + 3*y - 2;\n"
      "t2 := -t1 * (z + 1);\n"
      "result := t2 + x*y*z;\n";

  BOOST_REQUIRE(driver.parse_string(slp, ctx));
  BOOST_CHECK_EQUAL(ctx->getNumberOfStatements(), 3u);
  BOOST_CHECK_EQUAL(ctx->getNumberOfVariables(), 3);
  BOOST_CHECK_EQUAL(ctx->getNumberOfIdentifiers(), 6);

  // Unbound variables should occupy indices 0..2.
  const int ix = ctx->getIdIndex("x");
  const int iy = ctx->getIdIndex("y");
  const int iz = ctx->getIdIndex("z");
  BOOST_CHECK(ix >= 0 && ix < 3);
  BOOST_CHECK(iy >= 0 && iy < 3);
  BOOST_CHECK(iz >= 0 && iz < 3);
  BOOST_CHECK(ix != iy && iy != iz && ix != iz);
  BOOST_CHECK_EQUAL(ctx->getVarName(ix), "x");
  BOOST_CHECK_EQUAL(ctx->getVarName(iy), "y");
  BOOST_CHECK_EQUAL(ctx->getVarName(iz), "z");

  // Bound identifiers should have indices >= nVars after finalize().
  BOOST_CHECK_GE(ctx->getIdIndex("t1"), 3);
  BOOST_CHECK_GE(ctx->getIdIndex("t2"), 3);
  BOOST_CHECK_GE(ctx->getIdIndex("result"), 3);
  BOOST_CHECK_EQUAL(ctx->getIdIndex("nonexistent"), -1);
  BOOST_CHECK_THROW(ctx->getVarName(999), std::logic_error);
}

BOOST_AUTO_TEST_CASE(parse_sparse_matrix_and_determinant) {
  boost::shared_ptr<context::InterpContext> ctx(new context::InterpContext());
  maple::Driver driver;

  const std::string slp =
      "p := x + 2*y;\n"
      "mtx := array(`sparse`, 1..2, 1..2, [\n"
      "  (1,1) = p,\n"
      "  (1,2) = -z,\n"
      "  (2,1) = y,\n"
      "  (2,2) = x^2\n"
      "]);\n"
      "result := det(mtx);\n";

  BOOST_REQUIRE(driver.parse_string(slp, ctx));
  BOOST_CHECK_EQUAL(ctx->getNumberOfVariables(), 3);
  // Matrix declarations register in matrices_ rather than statements_.
  BOOST_CHECK_EQUAL(ctx->getNumberOfStatements(), 2u);
  BOOST_CHECK(ctx->getMatrix("mtx") != nullptr);
  BOOST_CHECK(ctx->getMatrix("missing_mtx") == nullptr);
}

BOOST_AUTO_TEST_CASE(parse_invalid_syntax_and_missing_file) {
  {
    boost::shared_ptr<context::InterpContext> ctx(new context::InterpContext());
    maple::Driver driver;
    BOOST_CHECK(!driver.parse_string("result := x +* y;", ctx));
  }
  {
    boost::shared_ptr<context::InterpContext> ctx(new context::InterpContext());
    maple::Driver driver;
    BOOST_CHECK(!driver.parse_file("/nonexistent/path/missing.slp", ctx));
  }
}

BOOST_AUTO_TEST_CASE(context_rejects_rebinding_unbound_variable) {
  context::InterpContext ctx;
  BOOST_CHECK(ctx.addIdentifier("x", false));
  // Attempting to later bind a previously unbound variable must fail.
  BOOST_CHECK(!ctx.addIdentifier("x", true));
  // Re-referencing an existing bound variable is allowed.
  BOOST_CHECK(ctx.addIdentifier("t", true));
  BOOST_CHECK(ctx.addIdentifier("t", true));
}

BOOST_AUTO_TEST_SUITE_END();
