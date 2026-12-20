#include "PartialPolynomial.h"
#include "operation/field/setup.h"

#include <boost/test/unit_test.hpp>
#include <sstream>
#include <vector>

BOOST_AUTO_TEST_SUITE(algebra)

using namespace algebra;

typedef math::field::Field<uint32_t> F;

BOOST_AUTO_TEST_CASE(polynomial_basic_operations) {
  math::FieldFixture<F> fix;

  std::vector<std::string> varNames;
  varNames.push_back("x");
  varNames.push_back("y");

  // Construct polynomial with 2 variables and 2 terms:
  // p(x, y) = 3 * x^2 * y^1 + 5 * x^1 * y^3
  Polynomial<F> p(varNames, 2);
  BOOST_CHECK_EQUAL(p.getNumberOfVariables(), 2u);
  BOOST_CHECK_EQUAL(p.getNumberOfTerms(), 2u);
  BOOST_CHECK_EQUAL(p.getVarName(0), "x");
  BOOST_CHECK_EQUAL(p.getVarName(1), "y");
  BOOST_CHECK_EQUAL(p.getShortName(), "[x,y]");

  p.setCoeff(0, F(3));
  p.setDegree(0, 0, 2);
  p.setDegree(0, 1, 1);

  p.setCoeff(1, F(5));
  p.setDegree(1, 0, 1);
  p.setDegree(1, 1, 3);

  BOOST_CHECK(p.getCoeff(0).is(3));
  BOOST_CHECK(p.getCoeff(1).is(5));
  BOOST_CHECK_EQUAL(p.getDegree(0, 0), 2);
  BOOST_CHECK_EQUAL(p.getDegree(0, 1), 1);
  BOOST_CHECK_EQUAL(p.getDegree(1, 0), 1);
  BOOST_CHECK_EQUAL(p.getDegree(1, 1), 3);

  BOOST_CHECK_EQUAL(p.getMaxDegree(0), 2);
  BOOST_CHECK_EQUAL(p.getMaxDegree(1), 3);
  BOOST_CHECK_EQUAL(p.getMinDegree(0), 1);
  BOOST_CHECK_EQUAL(p.getMinDegree(1), 1);
  BOOST_CHECK_EQUAL(p.getTotDegree(), 4);

  // Evaluate at vals = {2, 3}
  // Monomial 0: x^2 * y^1 = 4 * 3 = 12 (Term 0 value: 3 * 12 = 36)
  // Monomial 1: x^1 * y^3 = 2 * 27 = 54 (Term 1 value: 5 * 54 = 270)
  // Total: 36 + 270 = 306
  F vals[2] = {F(2), F(3)};
  F mon0 = p.monValue(0, vals);
  BOOST_CHECK(mon0.is(12));
  F mon1 = p.monValue(1, vals);
  BOOST_CHECK(mon1.is(54));

  F total = p(vals);
  BOOST_CHECK(total.is(306));

  // Stream output check
  std::ostringstream ss;
  ss << p;
  BOOST_CHECK(!ss.str().empty());
}

BOOST_AUTO_TEST_CASE(polynomial_remove_zero_terms_and_empty) {
  math::FieldFixture<F> fix;

  std::vector<std::string> varNames;
  varNames.push_back("x");

  // Empty polynomial
  Polynomial<F> emptyP(varNames, 0);
  BOOST_CHECK_EQUAL(emptyP.getNumberOfTerms(), 0u);
  BOOST_CHECK_EQUAL(emptyP.getMaxDegree(0), -1);
  BOOST_CHECK_EQUAL(emptyP.getMinDegree(0), -1);
  std::ostringstream ssEmpty;
  ssEmpty << emptyP;
  BOOST_CHECK_EQUAL(ssEmpty.str(), "0");

  // Polynomial with a zero term
  Polynomial<F> p(varNames, 3);
  p.setCoeff(0, F(7));
  p.setDegree(0, 0, 1);
  p.setCoeff(1, F(0));
  p.setDegree(1, 0, 2);
  p.setCoeff(2, F(4));
  p.setDegree(2, 0, 3);

  p.removeZeroTerms();
  BOOST_CHECK_EQUAL(p.getNumberOfTerms(), 2u);
  BOOST_CHECK(p.getCoeff(0).is(7));
  BOOST_CHECK(p.getCoeff(1).is(4));
  BOOST_CHECK_EQUAL(p.getDegree(0, 0), 1);
  BOOST_CHECK_EQUAL(p.getDegree(1, 0), 3);
}

BOOST_AUTO_TEST_CASE(polynomial_printing_formatting) {
  math::FieldFixture<F> fix;

  std::vector<std::string> varNames;
  varNames.push_back("x");
  varNames.push_back("y");

  Polynomial<F> p(varNames, 3);
  p.setCoeff(0, F(1));
  p.setDegree(0, 0, 1);
  p.setDegree(0, 1, 0);  // 1 * x

  p.setCoeff(1, F(-1));
  p.setDegree(1, 0, 0);
  p.setDegree(1, 1, 2);  // -1 * y^2

  p.setCoeff(2, F(2));
  p.setDegree(2, 0, 0);
  p.setDegree(2, 1, 0);  // constant 2

  std::ostringstream ss;
  ss << p;
  BOOST_CHECK(!ss.str().empty());
}

BOOST_AUTO_TEST_CASE(partial_polynomial_operations) {
  math::FieldFixture<F> fix;

  // 3 total variables: 0: x, 1: y, 2: z
  // Fixed: x = 2
  // Free: y (idx 1), z (idx 2)
  std::vector<std::string> freeVarNames;
  freeVarNames.push_back("y");
  freeVarNames.push_back("z");

  boost::shared_ptr<Polynomial<F> > pol(new Polynomial<F>(freeVarNames, 1));
  pol->setCoeff(0, F(3));
  pol->setDegree(0, 0, 1);  // y^1
  pol->setDegree(0, 1, 2);  // z^2

  F fixedVals[3] = {F(2), F(0), F(0)};
  std::vector<int> varIdxs;
  varIdxs.push_back(1);
  varIdxs.push_back(2);

  PartialPolynomial<F> ppol(3, fixedVals, varIdxs, pol);
  BOOST_CHECK_EQUAL(ppol.getTotalNumberOfVariables(), 3);
  BOOST_CHECK(ppol.getFixedVal(0).is(2));
  BOOST_CHECK_EQUAL(ppol.getVarIdx(0), 1);
  BOOST_CHECK_EQUAL(ppol.getVarIdx(1), 2);
  BOOST_CHECK(ppol.getPolynomial() == pol);

  // Evaluate: x=2, y=3, z=4
  // Polynomial is 3 * y^1 * z^2 = 3 * 3 * 16 = 144
  F evalVals[3] = {F(2), F(3), F(4)};
  F res = ppol(evalVals);
  BOOST_CHECK(res.is(144));

  // Test setPolynomial
  std::vector<F> newFixed(3, F(5));
  ppol.setPolynomial(varIdxs, newFixed, pol);
  BOOST_CHECK(ppol.getFixedVal(0).is(5));
}

BOOST_AUTO_TEST_CASE(partial_polynomial_orders) {
  math::FieldFixture<F> fix;

  std::vector<std::string> free1;
  free1.push_back("x");
  boost::shared_ptr<Polynomial<F> > pol1(new Polynomial<F>(free1, 1));
  pol1->setCoeff(0, F(1));
  pol1->setDegree(0, 0, 1);  // tot deg 1, 1 term

  std::vector<std::string> free2;
  free2.push_back("y");
  boost::shared_ptr<Polynomial<F> > pol2(new Polynomial<F>(free2, 2));
  pol2->setCoeff(0, F(1));
  pol2->setDegree(0, 0, 3);
  pol2->setCoeff(1, F(1));
  pol2->setDegree(1, 0, 1);  // tot deg 3, 2 terms

  F fixed[2] = {F(0), F(0)};
  std::vector<int> idx1;
  idx1.push_back(0);
  std::vector<int> idx2;
  idx2.push_back(1);

  boost::shared_ptr<PartialPolynomial<F> > pp1(
      new PartialPolynomial<F>(2, fixed, idx1, pol1));
  boost::shared_ptr<PartialPolynomial<F> > pp2(
      new PartialPolynomial<F>(2, fixed, idx2, pol2));

  typename PartialPolynomial<F>::MinDegOrder minDeg;
  BOOST_CHECK(minDeg(*pp1, *pp2));
  BOOST_CHECK(!minDeg(*pp2, *pp1));

  typename PartialPolynomial<F>::MaxDegOrder maxDeg;
  BOOST_CHECK(maxDeg(*pp2, *pp1));
  BOOST_CHECK(!maxDeg(*pp1, *pp2));

  typename PartialPolynomial<F>::OriginalOrder origOrder;
  BOOST_CHECK(origOrder(*pp1, *pp2));

  typename PartialPolynomial<F>::MaxTermsOrder maxTerms;
  BOOST_CHECK(maxTerms(*pp2, *pp1));

  typename PartialPolynomial<F>::MinTermsOrder minTerms;
  BOOST_CHECK(minTerms(*pp1, *pp2));

  typename PartialPolynomial<F>::PtrOrder ptrOrderDefault;
  BOOST_CHECK(ptrOrderDefault(pp2, pp1));

  typename PartialPolynomial<F>::PtrOrder ptrOrderMin(minDeg);
  BOOST_CHECK(ptrOrderMin(pp1, pp2));
}

BOOST_AUTO_TEST_CASE(polynomial_copy_and_move_semantics) {
  math::FieldFixture<F> fix;

  std::vector<std::string> varNames = {"x", "y"};
  Polynomial<F> orig(varNames, 3);
  orig.setCoeff(0, F(3));
  orig.setDegree(0, 0, 2);
  orig.setDegree(0, 1, 1);
  orig.setCoeff(1, F(5));
  orig.setDegree(1, 0, 0);
  orig.setDegree(1, 1, 4);
  orig.setCoeff(2, F(7));
  orig.setDegree(2, 0, 1);
  orig.setDegree(2, 1, 2);

  F vals[2] = {F(2), F(3)};
  const F expected = orig(vals);

  // Copy constructor creates an independent copy without aliasing buffers.
  Polynomial<F> copyCtor(orig);
  BOOST_CHECK_EQUAL(copyCtor(vals), expected);
  copyCtor.setCoeff(0, F(99));
  BOOST_CHECK_EQUAL(orig(vals), expected);
  BOOST_CHECK(copyCtor(vals) != expected);

  // Copy assignment replaces contents independently.
  Polynomial<F> copyAssign(std::vector<std::string>{"z"}, 1);
  copyAssign.setCoeff(0, F(1));
  copyAssign = orig;
  BOOST_CHECK_EQUAL(copyAssign.getNumberOfVariables(), 2u);
  BOOST_CHECK_EQUAL(copyAssign.getNumberOfTerms(), 3u);
  BOOST_CHECK_EQUAL(copyAssign(vals), expected);
  copyAssign.setDegree(1, 0, 3);
  BOOST_CHECK_EQUAL(orig.getDegree(1, 0), 0);

  // Move constructor and move assignment preserve values.
  Polynomial<F> movedCtor(std::move(copyAssign));
  BOOST_CHECK_EQUAL(movedCtor.getNumberOfTerms(), 3u);
  BOOST_CHECK_EQUAL(movedCtor.getDegree(1, 0), 3);

  Polynomial<F> movedAssign(varNames, 0);
  movedAssign = std::move(copyCtor);
  BOOST_CHECK_EQUAL(movedAssign.getNumberOfTerms(), 3u);
  BOOST_CHECK(movedAssign.getCoeff(0).is(99));
}

BOOST_AUTO_TEST_CASE(polynomial_power_table_evaluation) {
  math::FieldFixture<F> fix;

  // 1. Empty and constant polynomials.
  Polynomial<F> emptyPol(std::vector<std::string>{"x", "y"}, 0);
  F pt2[2] = {F(5), F(7)};
  BOOST_CHECK(emptyPol(pt2).is(0));

  Polynomial<F> constPol(std::vector<std::string>{}, 1);
  constPol.setCoeff(0, F(42));
  BOOST_CHECK(constPol(nullptr).is(42));

  // 2. Dense 3-variable polynomial exercising the power-table fast path
  //    (nTerms > 2, degrees 0..25), including zero evaluation coordinates.
  std::vector<std::string> varNames = {"x", "y", "z"};
  const int nTerms = 250;
  Polynomial<F> dense(varNames, nTerms);
  for (int t = 0; t < nTerms; ++t) {
    dense.setCoeff(t, F((t * 17 + 3) % 97 + 1));
    dense.setDegree(t, 0, t % 26);
    dense.setDegree(t, 1, (t * 7) % 19);
    dense.setDegree(t, 2, (t * 11) % 13);
  }

  F testPts[3][3] = {
      {F(2), F(3), F(5)},
      {F(0), F(11), F(13)},
      {F(12345), F(67890), F(0)},
  };
  for (int p = 0; p < 3; ++p) {
    F ref;
    ref.setTo<0>();
    for (int t = 0; t < nTerms; ++t) {
      ref += dense.getCoeff(t) * dense.monValue(t, testPts[p]);
    }
    BOOST_CHECK_EQUAL(dense(testPts[p]), ref);
  }

  // 3. Mixed high-degree (> 4096 fallback) and table-eligible variables.
  Polynomial<F> highDeg(std::vector<std::string>{"a", "b"}, 5);
  const int degA[5] = {0, 1, 4096, 5000, 10000};
  const int degB[5] = {0, 3, 2, 5, 1};
  for (int t = 0; t < 5; ++t) {
    highDeg.setCoeff(t, F(t + 2));
    highDeg.setDegree(t, 0, degA[t]);
    highDeg.setDegree(t, 1, degB[t]);
  }
  F highPt[2] = {F(7), F(11)};
  F highRef;
  highRef.setTo<0>();
  for (int t = 0; t < 5; ++t) {
    highRef += highDeg.getCoeff(t) * highDeg.monValue(t, highPt);
  }
  BOOST_CHECK_EQUAL(highDeg(highPt), highRef);

  // 4. Evaluation after removeZeroTerms() shrinks backing vectors.
  highDeg.setCoeff(1, F(0));
  highDeg.setCoeff(3, F(0));
  highDeg.removeZeroTerms();
  BOOST_CHECK_EQUAL(highDeg.getNumberOfTerms(), 3u);
  F shrunkRef;
  shrunkRef.setTo<0>();
  for (unsigned int t = 0; t < highDeg.getNumberOfTerms(); ++t) {
    shrunkRef += highDeg.getCoeff(t) * highDeg.monValue(t, highPt);
  }
  BOOST_CHECK_EQUAL(highDeg(highPt), shrunkRef);
}

BOOST_AUTO_TEST_SUITE_END()
