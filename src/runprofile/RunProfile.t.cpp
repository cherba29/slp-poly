/**
 * @file CommandLine.h Unit tests for CommandLine parser
 */

#include "runprofile/InterpProfile.h"
#include "runprofile/factory/CommandLine.h"

#include <boost/test/unit_test.hpp>
#include <numeric>

BOOST_AUTO_TEST_SUITE(command_line)

BOOST_AUTO_TEST_CASE(getRunProfile_showhelp) {
  const char* argv[] = {"interp", "-h"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::HELP);
}

BOOST_AUTO_TEST_CASE(getRunProfile_showhelp_intepolate) {
  const char* argv[] = {"interp", "-ht"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::HELP);
}

BOOST_AUTO_TEST_CASE(getRunProfile_showversion) {
  const char* argv[] = {"interp", "--version"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::VERSION);
}

BOOST_AUTO_TEST_CASE(getRunProfile_machine) {
  const char* argv[] = {"interp", "-m", "-o", "mach_info_out.txt"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::MACHINE_INFO);

  BOOST_CHECK_EQUAL(prof->getOutputFileName(), argv[3]);
}

BOOST_AUTO_TEST_CASE(getRunProfile_benchmark) {
  const char* argv[] = {"interp", "-b"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  try {
    std::unique_ptr<runprofile::RunProfile> prof =
        runprofile::factory::CommandLine::getRunProfile(
            argc, const_cast<char**>(argv));
    BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::BENCHMARK);
    BOOST_CHECK_EQUAL(prof->getOutputFileName(), "");
  } catch (const std::logic_error& e) {
    BOOST_ERROR(e.what());
  }
}

BOOST_AUTO_TEST_CASE(getRunProfile_interpolate_basic) {
  const char* argv[] = {"interp", "-t", "input.mpl", "-o", "output.yaml"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::INTERPOLATE);
  BOOST_CHECK_EQUAL(prof->getInputFileName(), argv[2]);
  BOOST_CHECK_EQUAL(prof->getOutputFileName(), argv[4]);
}

BOOST_AUTO_TEST_CASE(getRunProfile_interpolate_full) {
  const char* argv[] = {"interp", "-tw", "input.mpl", "-o", "output.yaml"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::INTERPOLATE);
  BOOST_CHECK(prof->isOverwrite());
  BOOST_CHECK_EQUAL(prof->getInputFileName(), argv[2]);
  BOOST_CHECK_EQUAL(prof->getOutputFileName(), argv[4]);
}

BOOST_AUTO_TEST_CASE(getRunProfile_interpolate_machine_info) {
  const char* argv[] = {"interp", "-tm", "-o", "output.yaml"};
  int const argc = sizeof(argv) / sizeof(argv[0]);
  BOOST_CHECK_THROW(runprofile::factory::CommandLine::getRunProfile(
                        argc, const_cast<char**>(argv)),
                    std::logic_error);
}

BOOST_AUTO_TEST_CASE(run_profile_direct_methods) {
  runprofile::RunProfile prof;

  BOOST_CHECK(!prof.isOverwrite());
  prof.setOverwrite(true);
  BOOST_CHECK(prof.isOverwrite());

  prof.setInputFileName("test.in");
  BOOST_CHECK_EQUAL(prof.getInputFileName(), "test.in");

  prof.setOutputFileName("test.out");
  BOOST_CHECK_EQUAL(prof.getOutputFileName(), "test.out");

  prof.setTraceFileName("test.trace");
  BOOST_CHECK(prof.getTraceFileName());
  BOOST_CHECK_EQUAL(*(prof.getTraceFileName()), "test.trace");

  prof.setInfoFileName("test.info");
  BOOST_CHECK(prof.getInfoFileName());
  BOOST_CHECK_EQUAL(*(prof.getInfoFileName()), "test.info");

  prof.setAction(runprofile::ActionEnum::INTERPOLATE);
  BOOST_CHECK_EQUAL(prof.getAction(), runprofile::ActionEnum::INTERPOLATE);

  prof.setLogLevel(logging::LogModuleEnum::APPLICATION,
                   logging::LogLevelEnum::DEBUG);
  BOOST_CHECK_EQUAL(prof.getLogLevel(logging::LogModuleEnum::APPLICATION),
                    logging::LogLevelEnum::DEBUG);

  boost::shared_ptr<runprofile::InterpProfile> iprof(
      new runprofile::InterpProfile());
  iprof->setFieldOption("A32");
  prof.setInterpProfile(iprof);
  BOOST_CHECK_EQUAL(prof.getInterpProfile(), iprof);

  std::ostringstream ss;
  ss << prof;
  BOOST_CHECK(!ss.str().empty());
}

BOOST_AUTO_TEST_CASE(command_line_advanced_options) {
  const char* argv[] = {
      "interp", "-t", "input.mpl", "-o", "output.yaml",
      "-f", "A32", "-r", "maxdeg", "-p", "none",
      "-l", "APPLICATION=debug", "--log-tags", "itml",
      "--verify-stage", "3", "--verify-final", "5", "-j", "4"
  };
  int const argc = sizeof(argv) / sizeof(argv[0]);
  std::unique_ptr<runprofile::RunProfile> prof =
      runprofile::factory::CommandLine::getRunProfile(argc,
                                                      const_cast<char**>(argv));
  BOOST_CHECK_EQUAL(prof->getAction(), runprofile::ActionEnum::INTERPOLATE);
  BOOST_CHECK_EQUAL(prof->getInputFileName(), "input.mpl");
  BOOST_CHECK_EQUAL(prof->getOutputFileName(), "output.yaml");
  BOOST_CHECK_EQUAL(prof->getLogLevel(logging::LogModuleEnum::APPLICATION),
                    logging::LogLevelEnum::DEBUG);
  BOOST_CHECK(prof->getInterpProfile());
  BOOST_CHECK_EQUAL(prof->getInterpProfile()->getVerifyStage(), 3u);
  BOOST_CHECK_EQUAL(prof->getInterpProfile()->getVerifyFinal(), 5u);
  BOOST_CHECK_EQUAL(prof->getInterpProfile()->getNumThreads(), 4u);
  BOOST_CHECK_EQUAL(prof->getInterpProfile()->getVarOrder(),
                    interp::VarOrderEnum::MAX_DEGREE);
  BOOST_CHECK_EQUAL(prof->getInterpProfile()->getPrunningChoice(),
                    interp::PrunningEnum::NONE);
#ifdef FIELD_A32
  BOOST_CHECK_EQUAL(prof->getInterpProfile()->getFieldOption(),
                    runprofile::FieldOptionEnum::A32);
#endif
}

BOOST_AUTO_TEST_SUITE_END()
