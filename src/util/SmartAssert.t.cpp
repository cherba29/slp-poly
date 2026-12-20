/**
 * @file SmartAssert.t.cpp Test driver for SmartAssert and Context classes
 */

#include "util/SmartAssert.h"

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(smart_assert_suite)

using namespace smart_assert;

namespace {
int g_handler_called = 0;
std::string g_last_message;

void testHandler(const Context& context) {
  g_handler_called++;
  g_last_message = context.getMessage();
}
}  // namespace

BOOST_AUTO_TEST_CASE(test_context_properties) {
  Context ctx("x > 0");
  ctx.setFileName("test.cpp");
  ctx.setFunctionName("test_func");
  ctx.setLineNumber(42);
  ctx.setLevel(LevelEnum::WARN);
  ctx.setDescription("value out of range");
  ctx.addValue("x", "-1");
  ctx.addValue("y", "100");

  BOOST_CHECK_EQUAL(ctx.getFileName(), "test.cpp");
  BOOST_CHECK_EQUAL(ctx.getFunctionName(), "test_func");
  BOOST_CHECK_EQUAL(ctx.getLineNumber(), 42u);
  BOOST_CHECK_EQUAL(ctx.getLevel(), LevelEnum::WARN);
  BOOST_CHECK_EQUAL(ctx.getDescription(), "value out of range");
  BOOST_CHECK_EQUAL(ctx.getExpression(), "x > 0");
  BOOST_CHECK_EQUAL(ctx.getValues().size(), 2u);

  std::string msg = ctx.getMessage();
  BOOST_CHECK(msg.find("test.cpp:42") != std::string::npos);
  BOOST_CHECK(msg.find("expression 'x > 0' has failed") != std::string::npos);
  BOOST_CHECK(msg.find("x = -1") != std::string::npos);
  BOOST_CHECK(msg.find("y = 100") != std::string::npos);

  AssertException ex(ctx);
  BOOST_CHECK_EQUAL(ex.what(), msg);
}

BOOST_AUTO_TEST_CASE(test_smart_assert_dispatch) {
  g_handler_called = 0;
  g_last_message.clear();

  SmartAssert::setHandler(LevelEnum::WARN, &testHandler);

  {
    SmartAssert sa("a == b");
    sa.setContext("my_file.cpp", "my_func", 123);
    sa.setExpression("a == b");
    sa.warn("Check equality");
    sa.msg("message info");
    sa.addValue("a", 5);
  }

  BOOST_CHECK_EQUAL(g_handler_called, 1);
  BOOST_CHECK(g_last_message.find("my_file.cpp:123") != std::string::npos);
  BOOST_CHECK(g_last_message.find("a = 5") != std::string::npos);

  // Disable handler
  SmartAssert::setHandler(LevelEnum::WARN, NULL);
}

BOOST_AUTO_TEST_CASE(test_smart_assert_levels) {
  g_handler_called = 0;
  SmartAssert::setHandler(LevelEnum::DEBUG, &testHandler);
  {
    SmartAssert sa("debug_expr");
    sa.setContext("f.cpp", "fn", 1);
    sa.debug("debug message");
  }
  BOOST_CHECK_EQUAL(g_handler_called, 1);
  SmartAssert::setHandler(LevelEnum::DEBUG, NULL);

  g_handler_called = 0;
  SmartAssert::setHandler(LevelEnum::ERROR, &testHandler);
  {
    SmartAssert sa("error_expr");
    sa.setContext("f.cpp", "fn", 2);
    sa.error("error message");
  }
  BOOST_CHECK_EQUAL(g_handler_called, 1);
  SmartAssert::setHandler(LevelEnum::ERROR, NULL);
}

BOOST_AUTO_TEST_CASE(test_assert_macro_success) {
  // When assertion condition is true, nothing is executed
  ASSERT0(1 + 1 == 2)("should not fail").addValue("val", 2);
  ASSERT1(2 * 3 == 6)("should not fail");
  ASSERT2(true);
}

BOOST_AUTO_TEST_SUITE_END()
