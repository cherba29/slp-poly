#ifndef NTRP_MATH_VANDERMONDE_QUAD_SOLVER_H
#error "Do not include this file. This is used internaly by QuadSolver.h"
#endif

/**
 * @file QuadSolver-Impl.h
 * @brief Implementation of quadratic vandermonde solver
 */

#include "math/util/modular-x86.h"

#include <boost/scoped_array.hpp>
#include <sstream>
#include <stdexcept>

namespace math::vandermonde {

template <class F>
QuadSolver<F>::QuadSolver(unsigned int size, const F* entries) {
  size_ = size;
  entries_ = new F[size_];
  rootPoly_ = new F[size_];

  // Lagrange polynomial rootPoly_(x) ==
  //   (x - entries[0])*...*(x - entries[size-1])
#ifdef __LP64__
  // Specialized Goldilocks path: 1-multiply GoldilocksMod::mul in standard form.
  if constexpr (math::is_goldilocks_field<F>::value) {
    F* __restrict__ ent = entries_;
    F* __restrict__ rp = rootPoly_;
    for (unsigned int i = 0; i < size; ++i) {
      const uint64_t ei = entries[i].rawVal();
      ent[i].setRawVal(ei);
      const uint64_t negE = ei ? (math::GoldilocksMod::P - ei) : UINT64_C(0);
      rp[i].setRawVal(negE);
      for (unsigned int j = i; j > 0; --j) {
        const uint64_t prev = rp[j - 1].rawVal();
        rp[j].setRawVal(math::GoldilocksMod::add(rp[j].rawVal(), prev));
        rp[j - 1].setRawVal(math::GoldilocksMod::mul(prev, negE));
      }
    }
    return;
  }
#endif

  // Fast Montgomery path (with 8-wide AVX2 inner sweep for 31/30-bit primes):
  // pre-scales coeff = -entries[i] by R once per outer iteration so the O(n^2)
  // inner loop keeps rootPoly_ in standard form while using hoisted constants.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;
      F* __restrict__ ent = entries_;
      F* __restrict__ rp = rootPoly_;
#if NTRP_HAS_AVX2_DISPATCH
      const bool useAvx2 =
          std::is_same_v<U, uint32_t> && sizeof(F) == sizeof(uint32_t) &&
          size >= 9 && math::avx2::isOddMod31(m) &&
          math::avx2::avx2Supported();
#endif
      for (unsigned int i = 0; i < size; ++i) {
        const U ei = entries[i].rawVal();
        ent[i].setRawVal(ei);
        const U negE = ei ? (m - ei) : U(0);  // -entries[i] mod m
        // Convert coeff = -entries[i] into Montgomery form once for the j loop.
        const U coeffMont = math::MontMod<U>::mul(negE, r2, m, m_inv);
#if NTRP_HAS_AVX2_DISPATCH
        if constexpr (std::is_same_v<U, uint32_t> &&
                      sizeof(F) == sizeof(uint32_t)) {
          if (useAvx2 && i >= 9) {
            math::avx2::quadSetupStepAvx2(reinterpret_cast<uint32_t*>(rp), i,
                                          negE, coeffMont, m, m_inv);
            continue;
          }
        }
#endif
        rp[i].setRawVal(negE);
        for (unsigned int j = i; j > 0; --j) {
          const U prev = rp[j - 1].rawVal();  // Load rootPoly_[j - 1] once
          rp[j].setRawVal(math::addNorm(rp[j].rawVal(), prev, m));
          // montMul(prev_std, coeff * R) == prev * coeff mod m (standard form).
          rp[j - 1].setRawVal(math::MontMod<U>::mul(prev, coeffMont, m, m_inv));
        }
      }
      return;
    }
  }

  F coeff;
  for (unsigned int i = 0; i < size; i++) {
    entries_[i] = entries[i];
    rootPoly_[i] = coeff = -entries[i];
    for (unsigned int j = i; j > 0; j--) {
      rootPoly_[j] += rootPoly_[j - 1];
      rootPoly_[j - 1] *= coeff;
    }
  }
}

template <class F>
QuadSolver<F>::~QuadSolver() {
  delete[] rootPoly_;
  delete[] entries_;
}

template <class F>
void QuadSolver<F>::solveTranspose(const F* values, F* result) const {
  if (size_ == 0) {
    return;
  }
  if (size_ == 1) {
    result[0] = values[0];
    return;
  }

#ifdef __LP64__
  // Specialized Goldilocks path: 1-multiply synthetic division + Goldilocks
  // batch inversion via branchless addition-chain GoldilocksMod::inv.
  if constexpr (math::is_goldilocks_field<F>::value) {
    constexpr unsigned int kStackCap = 256;
    uint64_t stackBuf[kStackCap * 3];
    boost::scoped_array<uint64_t> heapBuf;
    uint64_t* buf = stackBuf;
    if (size_ > kStackCap) {
      heapBuf.reset(new uint64_t[size_ * 3]);
      buf = heapBuf.get();
    }
    uint64_t* __restrict__ valCopy = buf;
    uint64_t* __restrict__ divs = buf + size_;
    uint64_t* __restrict__ pref = buf + (size_ << 1);

    for (unsigned int j = 0; j < size_; ++j) {
      valCopy[j] = values[j].rawVal();
    }
    const uint64_t lastVal = valCopy[size_ - 1];
    const F* __restrict__ ent = entries_;
    const F* __restrict__ rp = rootPoly_;
    F* __restrict__ res = result;

    for (unsigned int i = 0; i < size_; ++i) {
      uint64_t coeff = 1u;
      uint64_t div = 1u;
      uint64_t acc = lastVal;
      const uint64_t e = ent[i].rawVal();
      for (unsigned int j = size_ - 1; j > 0; --j) {
        coeff = math::GoldilocksMod::add(math::GoldilocksMod::mul(coeff, e),
                                         rp[j].rawVal());
        div = math::GoldilocksMod::add(math::GoldilocksMod::mul(div, e), coeff);
        acc = math::GoldilocksMod::add(
            acc, math::GoldilocksMod::mul(valCopy[j - 1], coeff));
      }
      if (div == 0) {
        F zeroDiv;
        zeroDiv.setRawVal(0);
        std::ostringstream errs;
        errs << "QuadVandermonde.solveTranspose: divisor " << zeroDiv
             << " has no inverse";
        throw std::runtime_error(errs.str());
      }
      res[i].setRawVal(acc);
      divs[i] = div;
      pref[i] = (i == 0) ? div : math::GoldilocksMod::mul(pref[i - 1], div);
    }

    uint64_t invProd =
        math::ModOp<uint64_t>::inv_unsigned(pref[size_ - 1],
                                            math::GoldilocksMod::P);
    for (unsigned int i = size_ - 1; i > 0; --i) {
      const uint64_t invI = math::GoldilocksMod::mul(invProd, pref[i - 1]);
      res[i].setRawVal(math::GoldilocksMod::mul(res[i].rawVal(), invI));
      invProd = math::GoldilocksMod::mul(invProd, divs[i]);
    }
    res[0].setRawVal(math::GoldilocksMod::mul(res[0].rawVal(), invProd));
    return;
  }
#endif

  // Fast Montgomery path (with 8-row AVX2 lockstep solver for 31/30-bit primes):
  // converts values[] once (O(n)) and entries_[i] once per row so all 3
  // inner-loop multiplies use Montgomery REDC while accumulators stay in
  // standard form, then replaces size_ divisions with a single batch inversion.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      // Single scratch buffer split into 3 arrays of length size_:
      // valuesMont, divMont, and Montgomery prefix products pref.
      constexpr unsigned int kStackCap = 256;
      U stackBuf[kStackCap * 3];
      boost::scoped_array<U> heapBuf;
      U* buf = stackBuf;
      if (size_ > kStackCap) {
        heapBuf.reset(new U[size_ * 3]);
        buf = heapBuf.get();
      }
      U* __restrict__ valuesMont = buf;
      U* __restrict__ divMont = buf + size_;
      U* __restrict__ pref = buf + (size_ << 1);

      // Copy & pre-scale values[] before writing result[], which also makes
      // in-place calls (values == result) aliasing-safe.
      const U lastVal = values[size_ - 1].rawVal();
      for (unsigned int j = 0; j < size_; ++j) {
        valuesMont[j] = math::MontMod<U>::mul(values[j].rawVal(), r2, m, m_inv);
      }

      const F* __restrict__ ent = entries_;
      const F* __restrict__ rp = rootPoly_;
      F* __restrict__ res = result;

      unsigned int i = 0;
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (size_ >= 8 && math::avx2::isOddMod31(m) &&
            math::avx2::avx2Supported()) {
          // Process 8 rows at a time in YMM registers, broadcasting shared
          // rp[j] and valuesMont[j-1] across all 8 lanes.
          for (; i + 8 <= size_; i += 8) {
            uint32_t eMont8[8];
            uint32_t acc8[8];
            uint32_t div8[8];
            for (unsigned int k = 0; k < 8; ++k) {
              eMont8[k] =
                  math::MontMod<uint32_t>::mul(ent[i + k].rawVal(), r2, m, m_inv);
            }
            math::avx2::quadSolveTranspose8RowsAvx2(
                size_, eMont8, reinterpret_cast<const uint32_t*>(rp),
                valuesMont, lastVal, acc8, div8, m, m_inv);
            for (unsigned int k = 0; k < 8; ++k) {
              const uint32_t div = div8[k];
              if (div == 0) {
                F zeroDiv;
                zeroDiv.setRawVal(0);
                std::ostringstream errs;
                errs << "QuadVandermonde.solveTranspose: divisor " << zeroDiv
                     << " has no inverse";
                throw std::runtime_error(errs.str());
              }
              res[i + k].setRawVal(acc8[k]);
              const uint32_t dMont =
                  math::MontMod<uint32_t>::mul(div, r2, m, m_inv);
              divMont[i + k] = dMont;
              pref[i + k] =
                  (i + k == 0)
                      ? dMont
                      : math::MontMod<uint32_t>::mul(pref[i + k - 1], dMont, m,
                                                     m_inv);
            }
          }
        }
      }
#endif

      for (; i < size_; ++i) {
        U coeff = 1u;      // Leading coefficient of Q_i(x) = rootPoly(x)/(x - e_i)
        U div = 1u;        // Accumulates Q_i(e_i) = rootPoly'(e_i)
        U acc = lastVal;   // Accumulates dot(values, coeffs of Q_i)
        const U eMont = math::MontMod<U>::mul(ent[i].rawVal(), r2, m, m_inv);
        for (unsigned int j = size_ - 1; j > 0; --j) {
          // Synthetic division step: coeff = coeff * e_i + rootPoly_[j]
          coeff = math::addNorm(math::MontMod<U>::mul(coeff, eMont, m, m_inv),
                                rp[j].rawVal(), m);
          // Horner evaluation of Q_i(e_i): div = div * e_i + coeff
          div = math::addNorm(math::MontMod<U>::mul(div, eMont, m, m_inv),
                              coeff, m);
          // Accumulate inner product: acc += values[j - 1] * coeff
          const U term =
              math::MontMod<U>::mul(valuesMont[j - 1], coeff, m, m_inv);
          acc = math::addNorm(acc, term, m);
        }
        if (div == 0) {
          F zeroDiv;
          zeroDiv.setRawVal(0);
          std::ostringstream errs;
          errs << "QuadVandermonde.solveTranspose: divisor " << zeroDiv
               << " has no inverse";
          throw std::runtime_error(errs.str());
        }
        res[i].setRawVal(acc);
        // Lift div into Montgomery form and extend prefix product pref[i].
        const U dMont = math::MontMod<U>::mul(div, r2, m, m_inv);
        divMont[i] = dMont;
        pref[i] =
            (i == 0) ? dMont : math::MontMod<U>::mul(pref[i - 1], dMont, m, m_inv);
      }

      // Batch inversion via Montgomery's trick: 1 inversion for all size_ rows.
      // invProdMont stays in Montgomery form so invIMont * res[i] yields
      // standard-form res[i] / div_i directly.
      const U totalStd = math::MontMod<U>::fromMont(pref[size_ - 1], m, m_inv);
      U invProdMont = math::MontMod<U>::mul(
          math::ModOp<U>::inv_unsigned(totalStd, m), r2, m, m_inv);
      for (unsigned int i = size_ - 1; i > 0; --i) {
        const U invIMont =
            math::MontMod<U>::mul(invProdMont, pref[i - 1], m, m_inv);
        res[i].setRawVal(
            math::MontMod<U>::mul(res[i].rawVal(), invIMont, m, m_inv));
        invProdMont = math::MontMod<U>::mul(invProdMont, divMont[i], m, m_inv);
      }
      res[0].setRawVal(
          math::MontMod<U>::mul(res[0].rawVal(), invProdMont, m, m_inv));
      return;
    }
  }

  // Generic path (Field_uint2x, CRT, CRT2) with batch inversion.
  // Snapshot values if result overlaps values so in-place calls stay safe.
  const F* valSrc = values;
  boost::scoped_array<F> valCopy;
  if (!math::detail::rangesDisjoint(result, values, size_)) {
    valCopy.reset(new F[size_]);
    for (unsigned int i = 0; i < size_; ++i) valCopy[i] = values[i];
    valSrc = valCopy.get();
  }
  boost::scoped_array<F> divs(new F[size_]);
  F coeff;
  F div;
  for (unsigned int i = 0; i < size_; ++i) {
    coeff.template setTo<1>();
    div.template setTo<1>();
    result[i] = valSrc[size_ - 1];
    for (unsigned int j = size_ - 1; j > 0; j--) {
      // coeff == coefficient of x^j of rootPoly_[i](x)
      //       == rootPoly_(x)/(x - entries_[i])
      coeff *= entries_[i];
      coeff += rootPoly_[j];
      div *= entries_[i];
      div += coeff;
      result[i] += valSrc[j - 1] * coeff;
    }
    // div = _rootPoly[i](_entries[i])
    if (!div.hasInverse()) {
      std::ostringstream errs;
      errs << "QuadVandermonde.solveTranspose: divisor " << div
           << " has no inverse";
      throw std::runtime_error(errs.str());
    }
    divs[i] = div;
  }
  // Divide all size_ rows using 1 field inversion instead of size_ inversions.
  math::batchDivideInPlace<F>(result, divs.get(), size_);
}

template <class F>
void QuadSolver<F>::evaluate(const F* coeffs, F* result) const {
  if (size_ == 0) {
    return;
  }

#ifdef __LP64__
  // Specialized Goldilocks Horner evaluation: 1-multiply GoldilocksMod::mul.
  if constexpr (math::is_goldilocks_field<F>::value) {
    const F* coeffSrc = coeffs;
    boost::scoped_array<F> coeffCopy;
    if (!math::detail::rangesDisjoint(result, coeffs, size_)) {
      coeffCopy.reset(new F[size_]);
      for (unsigned int j = 0; j < size_; ++j) coeffCopy[j] = coeffs[j];
      coeffSrc = coeffCopy.get();
    }
    F* __restrict__ res = result;
    const F* __restrict__ ent = entries_;
    const uint64_t lastCoeff = coeffSrc[size_ - 1].rawVal();
    for (unsigned int j = 0; j < size_; ++j) {
      res[j].setRawVal(lastCoeff);
    }
    for (unsigned int i = size_ - 1; i > 0; --i) {
      const uint64_t c = coeffSrc[i - 1].rawVal();
      for (unsigned int j = 0; j < size_; ++j) {
        const uint64_t prod =
            math::GoldilocksMod::mul(res[j].rawVal(), ent[j].rawVal());
        res[j].setRawVal(math::GoldilocksMod::add(prod, c));
      }
    }
    return;
  }
#endif

  // Fast Montgomery Horner evaluation (8-wide AVX2 for 31/30-bit primes):
  // converts entries_[] once (O(n)) so the O(n^2) inner loop uses Montgomery
  // REDC with hoisted modulus constants.
  if constexpr (math::has_mont_kernel<F>::value) {
    using U = typename F::ubase_type;
    const auto mont = F::getMontMod();
    if (mont.isValid()) {
      const U m = mont.m;
      const U m_inv = mont.m_inv;
      const U r2 = mont.r2;

      // Pre-scale evaluation points entries_[j] into Montgomery form once.
      constexpr unsigned int kStackCap = 256;
      U stackEnt[kStackCap];
      boost::scoped_array<U> heapEnt;
      U* __restrict__ entriesMont = stackEnt;
      if (size_ > kStackCap) {
        heapEnt.reset(new U[size_]);
        entriesMont = heapEnt.get();
      }
      for (unsigned int j = 0; j < size_; ++j) {
        entriesMont[j] =
            math::MontMod<U>::mul(entries_[j].rawVal(), r2, m, m_inv);
      }

      // Copy coeffs if result overlaps coeffs so res can be __restrict__.
      const F* coeffSrc = coeffs;
      boost::scoped_array<F> coeffCopy;
      if (!math::detail::rangesDisjoint(result, coeffs, size_)) {
        coeffCopy.reset(new F[size_]);
        for (unsigned int j = 0; j < size_; ++j) coeffCopy[j] = coeffs[j];
        coeffSrc = coeffCopy.get();
      }

      F* __restrict__ res = result;
#if NTRP_HAS_AVX2_DISPATCH
      if constexpr (std::is_same_v<U, uint32_t> &&
                    sizeof(F) == sizeof(uint32_t)) {
        if (size_ >= 8 && math::avx2::isOddMod31(m) &&
            math::avx2::avx2Supported()) {
          math::avx2::quadEvaluateAvx2(
              size_, reinterpret_cast<const uint32_t*>(coeffSrc), entriesMont,
              reinterpret_cast<uint32_t*>(res), m, m_inv);
          return;
        }
      }
#endif
      const U lastCoeff = coeffSrc[size_ - 1].rawVal();
      for (unsigned int j = 0; j < size_; ++j) {
        res[j].setRawVal(lastCoeff);
      }
      // Horner's rule across all size_ points simultaneously (unit-stride in j).
      for (unsigned int i = size_ - 1; i > 0; --i) {
        const U c = coeffSrc[i - 1].rawVal();
        for (unsigned int j = 0; j < size_; ++j) {
          const U prod =
              math::MontMod<U>::mul(res[j].rawVal(), entriesMont[j], m, m_inv);
          res[j].setRawVal(math::addNorm(prod, c, m));
        }
      }
      return;
    }
  }

  unsigned int i, j;
  for (j = 0; j < size_; ++j) result[j] = coeffs[size_ - 1];
  for (i = size_ - 1; i > 0; i--) {
    for (j = 0; j < size_; ++j) {
      result[j] *= entries_[j];
      result[j] += coeffs[i - 1];
    }
  }
}

}  // namespace math::vandermonde
