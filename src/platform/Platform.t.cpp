/**
 * @file Platform.t.cpp Test driver for Platform class
 */

#include "platform/Platform.h"
#include "platform/Version.h"

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(platform_suite)

BOOST_AUTO_TEST_CASE(test_platform_info) {
  BOOST_CHECK_EQUAL(Platform::getApplicationName(), "slp-poly");
  BOOST_CHECK(!std::string(Platform::getApplicationDescription()).empty());
  BOOST_CHECK_EQUAL(Platform::getMajorVersion(), SLP_POLY_VERSION_MAJOR);
  BOOST_CHECK_EQUAL(Platform::getMinorVersion(), SLP_POLY_VERSION_MINOR);
  BOOST_CHECK_EQUAL(Platform::getBugFixVersion(), SLP_POLY_VERSION_PATCH);
  BOOST_CHECK_EQUAL(Platform::getVersionStr(), SLP_POLY_VERSION_STR);

  BOOST_CHECK(Platform::getCompilerVersion() > 0);
  BOOST_CHECK(!std::string(Platform::getCompilerName()).empty());
  BOOST_CHECK(!std::string(Platform::getCompileDate()).empty());
  BOOST_CHECK(!std::string(Platform::getSite()).empty());
  BOOST_CHECK(!std::string(Platform::getLicenseInfo()).empty());
  BOOST_CHECK(!std::string(Platform::getBuildType()).empty());
  BOOST_CHECK(!std::string(Platform::getCompilerFlags()).empty());

  BOOST_CHECK(Platform::getCommitHash() != NULL);
  BOOST_CHECK(Platform::getCommitDateTime() != NULL);
  BOOST_CHECK(Platform::getBugReportUrl() != NULL);

  boost::posix_time::ptime bt = Platform::getBuildTime();
  BOOST_CHECK(!bt.is_not_a_date_time());
}

BOOST_AUTO_TEST_SUITE_END()
