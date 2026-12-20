#include "runprofile/InterpProfile.h"

#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(interp_profile)

using namespace ::runprofile;

BOOST_AUTO_TEST_CASE(setFieldOption_basic) {
  InterpProfile profile;

  profile.setFieldOption("A64");
#ifdef FIELD_A64
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::A64);
#endif

  profile.setFieldOption("A32");
#ifdef FIELD_A32
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::A32);
#endif

  profile.setFieldOption("GOLDILOCKS64");
#ifdef FIELD_GOLDILOCKS64
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::GOLDILOCKS64);
#endif

  profile.setFieldOption("P31");
#ifdef FIELD_P31
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::P31);
#endif

  profile.setFieldOption("P30");
#ifdef FIELD_P30
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::P30);
#endif
}

BOOST_AUTO_TEST_CASE(setFieldOption_custom_primes) {
  InterpProfile profile;

  // Single 32-bit prime -> DYNAMIC32
  profile.setFieldOption("10007");
#ifdef FIELD_DYNAMIC32
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::DYNAMIC32);
#endif
  BOOST_CHECK_EQUAL(profile.getFieldPrimes().size(), 1u);
  BOOST_CHECK_EQUAL(profile.getFieldPrimes()[0], 10007u);

  // Multiple 32-bit primes -> CRT32
  profile.setFieldOption("10007,10009;10037");
#ifdef FIELD_CRT32
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::CRT32);
#endif
  BOOST_CHECK_EQUAL(profile.getFieldPrimes().size(), 3u);

  // Single 64-bit prime (>= 2^32) -> DYNAMIC64
  profile.setFieldOption("4294967311");
#ifdef FIELD_DYNAMIC64
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::DYNAMIC64);
#endif
  BOOST_CHECK_EQUAL(profile.getFieldPrimes().size(), 1u);

  // Multiple 64-bit primes -> CRT64
  profile.setFieldOption("4294967311,4294967357");
#ifdef FIELD_CRT64
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::CRT64);
#endif
  BOOST_CHECK_EQUAL(profile.getFieldPrimes().size(), 2u);

  // Invalid string
  profile.setFieldOption("not_a_number");
  BOOST_CHECK_EQUAL(profile.getFieldOption(), FieldOptionEnum::UNKNOWN);
}

BOOST_AUTO_TEST_CASE(interp_profile_getters_setters) {
  InterpProfile profile;

  profile.setVerifyStage(5);
  BOOST_CHECK_EQUAL(profile.getVerifyStage(), 5u);

  profile.setVerifyFinal(10);
  BOOST_CHECK_EQUAL(profile.getVerifyFinal(), 10u);

  profile.setNumThreads(6);
  BOOST_CHECK_EQUAL(profile.getNumThreads(), 6u);

  profile.setVarOrder(interp::VarOrderEnum::MAX_DEGREE);
  BOOST_CHECK_EQUAL(profile.getVarOrder(), interp::VarOrderEnum::MAX_DEGREE);

  profile.setUnivInterpAlg(interp::UnivInterpEnum::NEWTON);
  BOOST_CHECK_EQUAL(profile.getUnivInterpAlg(), interp::UnivInterpEnum::NEWTON);

  profile.setVandermondeSolver(interp::VandSolveTypeEnum::QUAD);
  BOOST_CHECK_EQUAL(profile.getVandermondeSolver(),
                    interp::VandSolveTypeEnum::QUAD);

  profile.setPrunningChoice(interp::PrunningEnum::MAX_LAST);
  BOOST_CHECK_EQUAL(profile.getPrunningChoice(),
                    interp::PrunningEnum::MAX_LAST);
}

BOOST_AUTO_TEST_SUITE_END()
