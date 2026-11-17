/**
 * @file Timer.t.cpp Test driver for util::Timer functions and classes
 */

#include "util/Timer.h"

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(timer)

using namespace util;

BOOST_AUTO_TEST_CASE(test_format_secs_seconds) {
  std::string s = formatSecs(15.0L);
  BOOST_CHECK_EQUAL(s, "15.000000s");
}

BOOST_AUTO_TEST_CASE(test_format_secs_minutes) {
  std::string s = formatSecs(75.0L);
  BOOST_CHECK_EQUAL(s, "1.000000m 15.000000s");
}

BOOST_AUTO_TEST_CASE(test_format_secs_hours) {
  // 1 hour, 2 minutes, 3 seconds = 3600 + 120 + 3 = 3723
  std::string s = formatSecs(3723.0L);
  BOOST_CHECK_EQUAL(s, "1.000000h 2.000000m 3.000000s");
}

BOOST_AUTO_TEST_CASE(test_format_secs_days) {
  // 1 day (86400) + 2 hours (7200) + 3 mins (180) + 4 secs = 93784
  std::string s = formatSecs(93784.0L);
  BOOST_CHECK_EQUAL(s, "1.000000d 2.000000h 3.000000m 4.000000s");
}

BOOST_AUTO_TEST_CASE(test_format_secs_years) {
  // 1 year (365 days = 31536000s) + 1 day (86400) + 1 hour (3600) + 1 min (60) + 1 sec
  long double secs = 31536000.0L + 86400.0L + 3600.0L + 60.0L + 1.0L;
  std::string s = formatSecs(secs);
  BOOST_CHECK_EQUAL(s, "1.000000y 1.000000d 1.000000h 1.000000m 1.000000s");
}

BOOST_AUTO_TEST_CASE(test_current_time_string) {
  std::string s = getCurrentTimeString();
  BOOST_CHECK(!s.empty());
}

BOOST_AUTO_TEST_CASE(test_timera_stopwatch) {
  Timera t;
  t.measure();
  BOOST_CHECK(t.lapse() >= 0.0);
}

BOOST_AUTO_TEST_SUITE_END()
